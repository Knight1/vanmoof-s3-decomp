#include <stdint.h>

#include "systick.h"             /* systick_now */
#include "system_stm32f413.h"

/* Minimal register definitions for SystemInit. SCB is a Cortex-M core block;
 * RCC is the STM32F4 reset-and-clock controller (RM0430 §6). */
#define SCB_CPACR    (*(volatile uint32_t *)0xE000ED88u)  /* coprocessor access */
#define SCB_VTOR     (*(volatile uint32_t *)0xE000ED08u)  /* vector table offset */
#define RCC_CR       (*(volatile uint32_t *)0x40023800u)  /* clock control */
#define RCC_PLLCFGR  (*(volatile uint32_t *)0x40023804u)  /* PLL config */
#define RCC_CFGR     (*(volatile uint32_t *)0x40023808u)  /* clock config */
#define RCC_CIR      (*(volatile uint32_t *)0x4002380Cu)  /* clock interrupt */
#define RCC_APB1ENR  (*(volatile uint32_t *)0x40023840u)  /* APB1 clock enables */
#define RCC_PLLI2SCFGR (*(volatile uint32_t *)0x40023884u) /* PLLI2S config */
#define RCC_BDCR     (*(volatile uint32_t *)0x40023870u)  /* backup domain */
#define RCC_CSR      (*(volatile uint32_t *)0x40023874u)  /* cmd/status (LSION…) */
#define RCC_DCKCFGR  (*(volatile uint32_t *)0x4002388Cu)  /* dedicated clocks */
#define RCC_DCKCFGR2 (*(volatile uint32_t *)0x40023894u)  /* dedicated clocks 2 */
#define PWR_CR       (*(volatile uint32_t *)0x40007000u)  /* PWR control */
#define FLASH_ACR    (*(volatile uint32_t *)0x40023C00u)  /* flash access set */
#define FLASH_ACR_BYTE (*(volatile uint8_t *)0x40023C00u) /* latency is written bytewise */

/* Single-bit controls go through the Cortex-M4 peripheral bit-band alias
 * (0x42000000 + (A-0x40000000)*32 + bit*4): a word store of 1/0 sets/clears
 * the bit with no read-modify-write — the OEM never RMWs CR for oscillator
 * on/off (verified against the raw disassembly of 0x0802643C ff.). */
#define BB_HSION     (*(volatile uint32_t *)0x42470000u)  /* RCC_CR bit 0 */
#define BB_LSION     (*(volatile uint32_t *)0x42470E80u)  /* RCC_CSR bit 0 */
#define BB_PLLON     (*(volatile uint32_t *)0x42470060u)  /* RCC_CR bit 24 */
#define BB_PLLI2SON  (*(volatile uint32_t *)0x42470068u)  /* RCC_CR bit 26 */
#define BB_PLLI2SSRC (*(volatile uint32_t *)0x424710D8u)  /* PLLI2SCFGR bit 22 */
#define BB_TIMPRE    (*(volatile uint32_t *)0x424711E0u)  /* DCKCFGR bit 24 */
#define BB_BDRST     (*(volatile uint32_t *)0x42470E40u)  /* RCC_CSR bit 16 */

/* Stock CubeF4 SystemInit (OEM 0x08043AA4). The decompile maps 1:1 onto the
 * ST template; the only board-specific value is VECT_TAB_OFFSET = 0 (so VTOR
 * lands on the flash base, not mainware's slot — main() re-points it). */
void SystemInit(void)
{
    /* CP10/CP11 full access — enables the single-precision FPU. */
    SCB_CPACR |= 0x00F00000u;

    RCC_CR |= 0x00000001u;       /* HSION */
    RCC_CFGR = 0x00000000u;
    RCC_CR &= 0xFEF6FFFFu;       /* clear HSEON, CSSON, PLLON */
    RCC_PLLCFGR = 0x24003010u;   /* PLLCFGR reset value */
    RCC_CR &= 0xFFFBFFFFu;       /* clear HSEBYP */
    RCC_CIR = 0x00000000u;       /* disable all RCC interrupts */

    SCB_VTOR = 0x08000000u;      /* flash base | VECT_TAB_OFFSET(0) */
}

/* ── Cortex-M4 NVIC helpers (CMSIS-equivalent; NVIC base 0xE000E100) ────────── */

/* nvic_enable_irq (OEM 0x080270E0) — NVIC_ISER[irq>>5] = 1<<(irq&31). */
void nvic_enable_irq(int irq_n)
{
    if (irq_n >= 0) {
        *(volatile uint32_t *)(0xE000E100u + ((uint32_t)irq_n >> 5) * 4) =
            1u << (irq_n & 0x1f);
    }
}

/* NVIC_DisableIRQ (OEM 0x080270FC) — NVIC_ICER[irq>>5] = 1<<(irq&31), + DSB/ISB. */
void NVIC_DisableIRQ(int IRQn)
{
    if (IRQn >= 0) {
        *(volatile uint32_t *)(0xE000E100u + (((uint32_t)IRQn >> 5) + 0x20) * 4) =
            1u << (IRQn & 0x1f);
        __asm volatile ("dsb sy" ::: "memory");
        __asm volatile ("isb sy" ::: "memory");
    }
}

/* nvic_clear_pending_irq (OEM 0x0802714C) — NVIC_ICPR[irq>>5] = 1<<(irq&31). */
void nvic_clear_pending_irq(int irq_n)
{
    if (irq_n >= 0) {
        *(volatile uint32_t *)(0xE000E100u + (((uint32_t)irq_n >> 5) + 0x60) * 4) =
            1u << (irq_n & 0x1f);
    }
}

/* nvic_set_priority (OEM 0x08027078) — CMSIS __NVIC_SetPriority: encode preempt +
 * sub priority per SCB_AIRCR.PRIGROUP, then write the 8-bit priority (top 4 bits
 * implemented) into SCB SHP (system exceptions, irq<0) or NVIC IPR (irq>=0). */
void nvic_set_priority(int irq_n, uint32_t preempt_priority, uint32_t sub_priority)
{
    uint32_t prigroup = (*(volatile uint32_t *)0xE000ED0Cu & 0x7ffu) >> 8;   /* AIRCR PRIGROUP */
    uint32_t preempt_bits = 7 - prigroup;
    uint32_t sub_shift;
    uint32_t prio;

    if (preempt_bits > 3) {
        preempt_bits = 4;
    }
    sub_shift = (prigroup + 4 < 7) ? 0 : (prigroup - 3);
    prio = ((preempt_priority & ~(0xFFFFFFFFu << preempt_bits)) << sub_shift) |
           (sub_priority & ~(0xFFFFFFFFu << sub_shift));
    if (irq_n < 0) {
        *(volatile uint8_t *)(0xE000ED14u + (irq_n & 0xf)) = (uint8_t)(prio << 4);
    } else {
        *(volatile uint8_t *)((uint32_t)irq_n + 0xE000E400u) = (uint8_t)(prio << 4);
    }
}

/* enter_low_power_wait (OEM 0x08022DC4) — the core STOP-mode sleep primitive: set
 * PWR_CR.LPDS|PDDS (bits 0-1) to the requested regulator/standby mode, assert
 * SCB->SCR.SLEEPDEEP, then park the CPU with WFI (use_wfi == 1) or a double WFE.
 * On wake, clear SLEEPDEEP so ordinary WFI sleeps stay shallow. Driven by
 * enter_stop_mode after the pre-sleep peripheral de-init cascade. */
void enter_low_power_wait(uint32_t pwr_cr_mode, int use_wfi)
{
    volatile uint32_t *pwr_cr  = (volatile uint32_t *)0x40007000u;   /* PWR_CR   */
    volatile uint32_t *scb_scr = (volatile uint32_t *)0xE000ED10u;   /* SCB->SCR */

    *pwr_cr  = (*pwr_cr & 0xfffffffcu) | pwr_cr_mode;
    *scb_scr |= 4u;                     /* SLEEPDEEP */
    if (use_wfi == 1) {
        __asm volatile ("wfi");
    } else {
        /* SEV+WFE clears any stale event latch (first WFE returns at once), then
         * the second WFE performs the real wait — the OEM sequence exactly. */
        __asm volatile ("sev");
        __asm volatile ("wfe");
        __asm volatile ("wfe");
    }
    *scb_scr &= ~4u;                    /* clear SLEEPDEEP */
}

/* ── HAL_Init (top-of-boot MCU bring-up) ─────────────────────────────────────── */

extern void NVIC_SetPriorityGrouping(uint32_t group);   /* 0x08027054 (SCB AIRCR PRIGROUP) */
extern int  HAL_InitTick(uint32_t tick_priority);        /* 0x08023264 (SysTick_Config + prio) */
extern void HAL_MspInit(void);                           /* 0x0803C270 (PWR+SYSCFG clocks) */

/* hal_mcu_init (OEM 0x080232AC) — the CubeF4 HAL_Init: enable the flash prefetch
 * buffer + instruction/data caches (FLASH_ACR bits PRFTEN/ICEN/DCEN), select the
 * 4-bit NVIC priority grouping (group 3), start the 1 kHz SysTick, then run the
 * board MSP init. Returns 0 (HAL_OK). Called first from the boot sequence. */
int hal_mcu_init(void)
{
    volatile uint32_t *flash_acr = (volatile uint32_t *)0x40023C00u;

    *flash_acr |= 0x200u;              /* ICEN  — instruction cache */
    *flash_acr |= 0x400u;              /* DCEN  — data cache        */
    *flash_acr |= 0x100u;              /* PRFTEN — prefetch buffer   */
    NVIC_SetPriorityGrouping(3);
    HAL_InitTick(0);
    HAL_MspInit();
    return 0;
}

/* ── RCC clock bring-up (boot_init_cold / boot_init_warm chain) ─────────────── */

/* Muco-runtime clock globals the OEM reaches through its flash literal pool:
 * the cached HCLK (populated at the end of rcc_clock_config) and the tick priority
 * fed back into HAL_InitTick. */
#define SYSTEM_CORE_CLOCK (*(volatile uint32_t *)0x20000118u)
#define UW_TICK_PRIO      (*(volatile uint32_t *)0x20000018u)

/* AHB prescaler shift table (OEM flash const at 0x0804F854): index = CFGR.HPRE,
 * entry = log2 of the divider (0-7 → /1, 8-15 → /2../512). */
static const uint8_t s_ahb_presc_shift[16] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 6, 7, 8, 9
};

/* Current SYSCLK in Hz as the Muco runtime computes it: HSI → 16 MHz, HSE →
 * the 12 MHz board crystal, PLL → VCO out divided by PLLP (OEM 0x08027168). */
uint32_t system_sysclk_freq_get(void);

/* rcc_oscillator_config (OEM 0x0802643C) — the CubeF4 HAL_RCC_OscConfig
 * re-encoding. OscillatorType bit meanings are reshuffled vs stock CubeF4:
 * bit0 = HSE, bit1 = HSI, bit2 = LSE, bit3 = LSI (main.c's cold path passes 9
 * = HSE|LSI, warm path 5 = HSE|LSE). While an oscillator still sources
 * SYSCLK (directly or through a PLL fed by it) only a retrim/silence is
 * allowed; asking for off returns 1. The LSE path borrows the PWR clock for
 * the DBP unlock and switches it back off afterwards only if it had to turn
 * it on. PLL reprogram waits for PLLRDY clear, rewrites PLLCFGR in the
 * bespoke bit layout (PLLN<<6, ((PLLP>>1)-1)<<16 — stock's PLLP packing —
 * PLLQ<<24, PLLR<<28), then re-enables and waits for PLLRDY. */
int rcc_oscillator_config(rcc_osc_init_t *osc)
{
    uint32_t tickstart;
    uint32_t sel = osc->OscillatorType;

    if ((sel & 1u) != 0) {                                 /* HSE */
        uint32_t sws = RCC_CFGR & 0xCu;
        if (sws == 4u || (sws == 8u && (RCC_PLLCFGR & 0x400000u) != 0)) {
            /* HSE is the sysclk root — refuse to switch it off while used */
            if ((RCC_CR & 0x20000u) != 0 && osc->HSEState == 0) {
                return 1;
            }
        } else {
            if (osc->HSEState == 0x10000u) {
                RCC_CR |= 0x10000u;                        /* HSEON */
            } else if (osc->HSEState == 0x50000u) {
                RCC_CR |= 0x40000u;                        /* HSEBYP first, */
                RCC_CR |= 0x10000u;                        /* then HSEON    */
            } else {
                RCC_CR &= ~0x10000u;
                RCC_CR &= ~0x40000u;
            }
            tickstart = systick_now();
            if (osc->HSEState == 0) {
                while ((RCC_CR & 0x20000u) != 0) {
                    if (100u < systick_now() - tickstart) {
                        return 3;
                    }
                }
            } else {
                while ((RCC_CR & 0x20000u) == 0) {
                    if (100u < systick_now() - tickstart) {
                        return 3;
                    }
                }
            }
        }
    }

    if ((sel & 2u) != 0) {                                 /* HSI */
        uint32_t sws = RCC_CFGR & 0xCu;
        if (sws == 0u || (sws == 8u && (RCC_PLLCFGR & 0x400000u) == 0)) {
            /* HSI drives the core — retrim is all that is permitted */
            if ((RCC_CR & 0x2u) != 0 && osc->HSIState != 1u) {
                return 1;
            }
        } else if (osc->HSIState == 0) {
            BB_HSION = 0;
            tickstart = systick_now();
            while ((RCC_CR & 0x2u) != 0) {
                if (2u < systick_now() - tickstart) {
                    return 3;
                }
            }
            goto lsi;   /* turning HSI off skips the retrim */
        } else {
            BB_HSION = 1;
            tickstart = systick_now();
            while ((RCC_CR & 0x2u) == 0) {
                if (2u < systick_now() - tickstart) {
                    return 3;
                }
            }
        }
        /* HSITRIM retrim: CR bits [7:3] */
        RCC_CR = (RCC_CR & ~0xF8u) | (osc->HSICalibrationValue << 3);
    }

lsi:
    if ((sel & 8u) != 0) {                                 /* LSI */
        if (osc->LSIState != 0) {
            BB_LSION = 1;
            tickstart = systick_now();
            while ((RCC_CSR & 0x2u) == 0) {
                if (2u < systick_now() - tickstart) {
                    return 3;
                }
            }
        } else {
            BB_LSION = 0;
            tickstart = systick_now();
            while ((RCC_CSR & 0x2u) != 0) {
                if (2u < systick_now() - tickstart) {
                    return 3;
                }
            }
        }
    }

    if ((sel & 4u) != 0) {                                 /* LSE (backup domain) */
        int pwren_turned_on = (RCC_APB1ENR & 0x10000000u) == 0;
        if (pwren_turned_on) {
            RCC_APB1ENR |= 0x10000000u;                     /* PWREN */
        }
        if ((PWR_CR & 0x100u) == 0) {
            PWR_CR |= 0x100u;                              /* DBP */
            tickstart = systick_now();
            while ((PWR_CR & 0x100u) == 0) {
                if (2u < systick_now() - tickstart) {
                    return 3;
                }
            }
        }
        if (osc->LSEState == 1u) {
            RCC_BDCR |= 0x1u;                              /* LSEON */
        } else if (osc->LSEState == 5u) {
            RCC_BDCR |= 0x4u;                              /* LSEBYP, */
            RCC_BDCR |= 0x1u;                              /* then LSEON */
        } else {
            RCC_BDCR &= ~0x1u;
            RCC_BDCR &= ~0x4u;
        }
        tickstart = systick_now();
        if (osc->LSEState == 0) {
            while ((RCC_BDCR & 0x2u) != 0) {
                if (5000u < systick_now() - tickstart) {
                    return 3;
                }
            }
        } else {
            while ((RCC_BDCR & 0x2u) == 0) {
                if (5000u < systick_now() - tickstart) {
                    return 3;
                }
            }
        }
        if (pwren_turned_on) {
            RCC_APB1ENR &= ~0x10000000u;   /* leave the PWR clock as we found it */
        }
    }

    if (osc->PLL.PLLState == 0u) {
        return 0;
    }
    if ((RCC_CFGR & 0xCu) == 8u) {
        return 1;   /* PLL currently drives SYSCLK */
    }
    if (osc->PLL.PLLState == 2u) {
        BB_PLLON = 0;
        tickstart = systick_now();
        while ((RCC_CR & 0x2000000u) != 0) {
            if (2u < systick_now() - tickstart) {
                return 3;
            }
        }
        RCC_PLLCFGR = osc->PLL.PLLSource | osc->PLL.PLLM |
                      (osc->PLL.PLLN << 6) |
                      (((osc->PLL.PLLP >> 1) - 1u) << 16) |
                      (osc->PLL.PLLQ << 24) | (osc->PLL.PLLR << 28);
        BB_PLLON = 1;
        tickstart = systick_now();
        do {
            if ((RCC_CR & 0x2000000u) != 0) {
                return 0;
            }
        } while (systick_now() - tickstart <= 2u);
        return 3;
    }
    /* PLLState == 1: full PLL power-down requested */
    BB_PLLON = 0;
    tickstart = systick_now();
    do {
        if ((RCC_CR & 0x2000000u) == 0) {
            return 0;
        }
    } while (systick_now() - tickstart <= 2u);
    return 3;
}

/* rcc_clock_config (OEM 0x08027208) — re-encoded HAL_RCC_ClockConfig. Raises
 * the flash latency first (byte store to ACR; a mismatched read-back is an
 * error), pre-scales both APB clocks to HCLK/16 before the SYSCLK flip
 * (OEM |= 0x1C00 / 0xE000 — PPRE fields to 0b111), and only applies the real
 * PCLK dividers after SWS settles. Afterwards HCLK is recomputed into the
 * 0x20000118 clock-cache global and SysTick restarted at uwTickPrio. */
int rcc_clock_config(rcc_clk_init_t *clk, uint32_t flash_latency)
{
    uint32_t tickstart;
    uint32_t src;

    if (clk == 0) {
        return 1;
    }

    /* latency increase ahead of a faster SYSCLK */
    if ((FLASH_ACR & 0xFu) < flash_latency) {
        FLASH_ACR_BYTE = (uint8_t)flash_latency;
        if ((FLASH_ACR & 0xFu) != flash_latency) {
            return 1;
        }
    }

    if ((clk->ClockType & 2u) != 0) {                       /* HCLK divider */
        if ((clk->ClockType & 4u) != 0) {
            RCC_CFGR |= 0x1C00u;                           /* PPRE1 = 0b111 */
        }
        if ((clk->ClockType & 8u) != 0) {
            RCC_CFGR |= 0xE000u;                           /* PPRE2 = 0b111 */
        }
        RCC_CFGR = (RCC_CFGR & ~0xF0u) | clk->AHBCLKDivider;
    }

    if ((clk->ClockType & 1u) != 0) {                      /* SYSCLK source */
        src = clk->SYSCLKSource;
        if (src == 1u) {
            if ((RCC_CR & 0x20000u) == 0) {                /* HSERDY */
                return 1;
            }
        } else if (src == 2u || src == 3u) {
            if ((RCC_CR & 0x2000000u) == 0) {             /* PLLRDY */
                return 1;
            }
        } else {
            if ((RCC_CR & 0x2u) == 0) {                    /* HSIRDY */
                return 1;
            }
        }
        RCC_CFGR = (RCC_CFGR & ~0x3u) | src;
        tickstart = systick_now();
        while ((RCC_CFGR & 0xCu) != (src << 2)) {
            if (5000u < systick_now() - tickstart) {
                return 3;
            }
        }
    }

    /* latency decrease after the (possibly slower) clock landed */
    if ((FLASH_ACR & 0xFu) > flash_latency) {
        FLASH_ACR_BYTE = (uint8_t)flash_latency;
        if ((FLASH_ACR & 0xFu) != flash_latency) {
            return 1;
        }
    }

    if ((clk->ClockType & 4u) != 0) {                      /* final PPRE1 */
        RCC_CFGR = (RCC_CFGR & ~0x1C00u) | clk->APB1CLKDivider;
    }
    if ((clk->ClockType & 8u) != 0) {                      /* final PPRE2 */
        RCC_CFGR = (RCC_CFGR & ~0xE000u) | (clk->APB2CLKDivider << 3);
    }

    SYSTEM_CORE_CLOCK = system_sysclk_freq_get() >>
                       s_ahb_presc_shift[(RCC_CFGR >> 4) & 0xFu];
    HAL_InitTick(UW_TICK_PRIO);
    return 0;
}

/* rcc_periph_clock_config (OEM 0x08026064) — re-encoded
 * HAL_RCCEx_PeriphCLKConfig over a flat word array (main.c's periph[22];
 * periph[0] is the selection bitmask, the rest are per-clock config words).
 * Any selection asking for a PLLI2S-fed kernel clock (or the bare PLLI2S
 * re-program selection 0x80) stops PLLI2S, rewrites PLLI2SCFGR
 * (M | N<<6 | Q<<24 | R<<28, PLLI2SSRC via bit-band from periph[0x14]) and
 * restarts it. Changing the RTC source while an RTC clock is already driven
 * pulses BDRST to reset the backup domain first (MHz-order LSERDY wait
 * included) — this path never switches the PWR clock back off afterwards,
 * unlike the LSE branch in rcc_oscillator_config. The HSE-RTC selection
 * (RTCSEL == 0x300) also repoints CFGR.RTCPRE through the bits of periph[9]. */
int rcc_periph_clock_config(const uint32_t *periph)
{
    uint32_t sel = periph[0];
    uint32_t tickstart;
    int need_pll_i2s = 0;

    if ((sel & 1u) != 0) {                                 /* I2S1 kernel clks */
        RCC_DCKCFGR = (RCC_DCKCFGR & ~0x06000000u) | periph[7];
        need_pll_i2s = (periph[7] == 0);
    }
    if ((sel & 2u) != 0) {                                 /* I2S2 kernel clks */
        RCC_DCKCFGR = (RCC_DCKCFGR & ~0x18000000u) | periph[8];
        if (periph[8] == 0) {
            need_pll_i2s = 1;
        }
    }
    if ((sel & 0x2000u) != 0) {                            /* SAI1 block A */
        RCC_DCKCFGR = (RCC_DCKCFGR & ~0x00300000u) | periph[0x12];
        if (periph[0x12] == 0) {
            need_pll_i2s = 1;
        }
        if (periph[0x12] == 0x200000u) {
            RCC_DCKCFGR = (RCC_DCKCFGR & ~0x1F00u) | ((periph[5] - 1u) << 8);
        }
    }
    if ((sel & 0x4000u) != 0) {                             /* SAI1 block B */
        RCC_DCKCFGR = (RCC_DCKCFGR & ~0x00C00000u) | periph[0x13];
        if (periph[0x13] == 0) {
            need_pll_i2s = 1;
        }
        if (periph[0x13] == 0x800000u) {
            RCC_DCKCFGR = (RCC_DCKCFGR & ~0x1F00u) | ((periph[5] - 1u) << 8);
        }
    }
    if ((sel & 8u) != 0) {                                 /* RTC clock */
        RCC_APB1ENR |= 0x10000000u;                       /* PWREN */
        PWR_CR |= 0x100u;                                 /* DBP unlock */
        tickstart = systick_now();
        while ((PWR_CR & 0x100u) == 0) {
            if (2u < systick_now() - tickstart) {
                return 3;
            }
        }
        if (((RCC_BDCR & 0x300u) != 0) &&
            ((periph[9] & 0x300u) != (RCC_BDCR & 0x300u))) {
            /* RTC source change while enabled — reset the backup domain */
            uint32_t bdcr_keep = RCC_BDCR & ~0x300u;
            BB_BDRST = 1u;
            BB_BDRST = 0u;
            RCC_BDCR = bdcr_keep;
            if ((RCC_BDCR & 0x1u) != 0) {                /* LSe stayed on */
                tickstart = systick_now();
                while ((RCC_BDCR & 0x2u) == 0) {
                    if (5000u < systick_now() - tickstart) {
                        return 3;
                    }
                }
            }
        }
        if ((periph[9] & 0x300u) == 0x300u) {
            /* HSE-derived RTC: CFGR.RTCPRE from periph[9], RTCSEL excluded */
            RCC_CFGR = (periph[9] & ~0xF0000300u) | (RCC_CFGR & ~0x1F0000u);
        } else {
            RCC_CFGR &= ~0x1F0000u;
        }
        RCC_BDCR |= periph[9] & 0xFFFu;                   /* RTCSEL (+LSE drive) */
    }
    if ((sel & 4u) != 0) {                                /* TIM clock prescale */
        BB_TIMPRE = periph[0x15] & 0xFFu;
    }
    if ((sel & 0x10u) != 0) {                              /* FMPI2C1 */
        RCC_DCKCFGR2 = (RCC_DCKCFGR2 & ~0x00C00000u) | periph[0xb];
    }
    if ((sel & 0x20u) != 0) {                              /* 48 MHz domain */
        RCC_DCKCFGR2 = (RCC_DCKCFGR2 & ~0x08000000u) | periph[0xc];
        if (periph[0xc] == 0x8000000u) {
            need_pll_i2s = 1;
        }
    }
    if ((sel & 0x40u) != 0) {                              /* SDIO */
        RCC_DCKCFGR2 = (RCC_DCKCFGR2 & ~0x10000000u) | periph[0xa];
    }

    if (need_pll_i2s || sel == 0x80u) {
        BB_PLLI2SON = 0u;
        tickstart = systick_now();
        while ((RCC_CR & 0x8000000u) != 0) {              /* PLLI2SRDY clear */
            if (2u < systick_now() - tickstart) {
                return 3;
            }
        }
        BB_PLLI2SSRC = periph[0x14];

        if (((sel & 1u) != 0 && periph[7] == 0) ||
            ((sel & 2u) != 0 && periph[8] == 0) ||
            ((sel & 0x20u) != 0 && periph[0xc] == 0x8000000u) ||
            ((sel & 0x40u) != 0 && periph[0xa] == 0 &&
             periph[0xc] == 0x8000000u)) {
            RCC_PLLI2SCFGR = periph[1] | (periph[2] << 6) |
                             (periph[3] << 24) | (periph[4] << 28);
        }
        if (((sel & 0x2000u) != 0 && periph[0x12] == 0) ||
            ((sel & 0x4000u) != 0 && periph[0x13] == 0)) {
            /* SAI retune: keep the old PLLI2SQ field, rewrite the rest, and
             * reload PLLI2SDIVR (bits [4:0]) from periph[6]-1 */
            RCC_PLLI2SCFGR = periph[1] | (periph[2] << 6) |
                             (RCC_PLLI2SCFGR & 0x0F000000u) |
                             (periph[4] << 28);
            RCC_DCKCFGR = (RCC_DCKCFGR & ~0x1Fu) | (periph[6] - 1u);
        }
        if ((sel & 0x80u) != 0) {                          /* bare PLLI2S program */
            RCC_PLLI2SCFGR = periph[1] | (periph[2] << 6) |
                             (periph[3] << 24) | (periph[4] << 28);
        }

        BB_PLLI2SON = 1u;
        tickstart = systick_now();
        do {
            if ((RCC_CR & 0x8000000u) != 0) {
                goto tail;
            }
        } while (systick_now() - tickstart <= 2u);
        return 3;
    }

tail:
    if ((sel & 0x100u) != 0) {                             /* DFSDM1 kernel */
        RCC_DCKCFGR = (RCC_DCKCFGR & ~0x80000000u) | periph[0xd];
    }
    if ((sel & 0x200u) != 0) {                             /* DFSDM1 A */
        RCC_DCKCFGR = (RCC_DCKCFGR & ~0x8000u) | periph[0xe];
    }
    if ((sel & 0x400u) != 0) {                             /* DFSDM1 kernel (alt) */
        RCC_DCKCFGR = (RCC_DCKCFGR & ~0x80000000u) | periph[0xf];
    }
    if ((sel & 0x800u) != 0) {                             /* DFSDM2 A */
        RCC_DCKCFGR = (RCC_DCKCFGR & ~0x4000u) | periph[0x10];
    }
    if ((sel & 0x1000u) != 0) {                            /* LPTIM1 */
        RCC_DCKCFGR2 = (RCC_DCKCFGR2 & ~0xC0000000u) | periph[0x11];
    }
    return 0;
}


/* system_sysclk_freq_get (OEM 0x08027168): live SYSCLK from the RCC state.
 * SWS==HSE -> 12 MHz (g_dwHseFreq12MHz, the ES3 crystal); SWS==HSI -> 16 MHz;
 * SWS==PLL -> VCO = (PLL_SRC_HSE ? 12 MHz : HSI/2 = 8 MHz) * PLLN / PLLM,
 * then SYSCLK = VCO / (2*(PLLP+1)). The OEM's HSI-source path computes the
 * same product by a chain of shift/subtract reciprocal multiplies ending in
 * __aeabi_uldivmod (0x08020ae4); the C below simplifies to the same math. */
uint32_t system_sysclk_freq_get(void)
{
    volatile uint32_t *rcc = (volatile uint32_t *)0x40023800u;
    uint32_t sws = rcc[2] & 0xCu;              /* RCC->CFGR SWS */
    if (sws == 0x4u) {
        return 12000000u;                      /* HSE */
    }
    if (sws != 0x8u) {
        return 16000000u;                      /* HSI */
    }

    uint32_t pllcfgr = rcc[1];
    uint32_t pllm = pllcfgr & 0x3Fu;
    uint64_t vco;
    if ((pllcfgr & 0x400000u) != 0) {          /* PLLSRC = HSE */
        vco = (uint64_t)((pllcfgr >> 6) & 0x1FFu) * 12000000u;
    } else {                                   /* PLLSRC = HSI/2 */
        vco = (uint64_t)((pllcfgr >> 6) & 0x1FFu) * 8000000u;
    }
    uint32_t vco_hz = (uint32_t)(vco / pllm);
    return vco_hz / ((((pllcfgr >> 16) & 0x3u) + 1u) * 2u);
}
