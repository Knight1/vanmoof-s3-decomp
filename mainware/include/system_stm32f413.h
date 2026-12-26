#ifndef MAINWARE_SYSTEM_STM32F413_H
#define MAINWARE_SYSTEM_STM32F413_H

#include <stdint.h>

/* Low-level system init, called first by Reset_Handler before the C runtime.
 * This is the stock CubeF4 SystemInit (OEM 0x08043AA4): enable the FPU, put
 * the RCC back to its reset state, and set VTOR to the flash base. mainware's
 * own vector table at 0x08020200 is installed later, by main(). */
void SystemInit(void);

/* Core STOP-mode sleep primitive (OEM 0x08022DC4): program PWR_CR mode bits +
 * SCB->SCR.SLEEPDEEP, then WFI (use_wfi == 1) or double-WFE, clearing SLEEPDEEP on
 * wake. Called by enter_stop_mode. */
void enter_low_power_wait(uint32_t pwr_cr_mode, int use_wfi);

/* CubeF4 HAL_Init (OEM 0x080232AC): flash prefetch+caches, NVIC priority grouping,
 * SysTick, HAL_MspInit. Returns 0. First call of the boot sequence. */
int hal_mcu_init(void);

/* ── RCC clock bring-up chain (boot_init_cold / boot_init_warm) ───────────────
 *
 * Bespoke Muco re-flavours of CubeF4's HAL_RCC_OscConfig (0x0802643C),
 * HAL_RCC_ClockConfig (0x08027208) and HAL_RCCEx_PeriphCLKConfig (0x08026064):
 * same register choreography as stock, but every single-bit control write
 * (HSION, LSION, PLLON, PLLI2SON, PLLI2SSRC, TIMPRE, BDRST) goes through a
 * Cortex-M4 peripheral bit-band alias store instead of a read-modify-write,
 * and PeriphCLKConfig takes a flat word array (the caller's periph[22],
 * main.c) instead of the stock PeriphCLKInitTypeDef struct.
 *
 * The two struct layouts duplicate main.c's file-local boot-time definitions
 * word-for-word — main.c owns its own copies and keeps its own extern decls,
 * so no translation unit sees both. Keep them in sync.
 *
 * Return codes: 0 = HAL_OK, 1 = request refused (clock in use), 3 = systick
 * timeout on a readiness wait. */

typedef struct {
    uint32_t OscillatorType, HSEState, LSEState, HSIState,
             HSICalibrationValue, LSIState;
    struct { uint32_t PLLState, PLLSource, PLLM, PLLN, PLLP, PLLQ, PLLR; } PLL;
} rcc_osc_init_t;

typedef struct {
    uint32_t ClockType, SYSCLKSource, AHBCLKDivider, APB1CLKDivider, APB2CLKDivider;
} rcc_clk_init_t;

int rcc_oscillator_config(rcc_osc_init_t *osc);            /* 0x0802643C */
int rcc_clock_config(rcc_clk_init_t *clk, uint32_t flash_latency); /* 0x08027208 */
int rcc_periph_clock_config(const uint32_t *periph);       /* 0x08026064 */

#endif
