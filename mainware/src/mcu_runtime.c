/* mcu_runtime.c — OEM CubeF4/CMSIS MCU-runtime leaf functions.
 *
 *   HAL_MspInit              OEM 0x0803C270   RCC PWR + SYSCFG clock enables
 *   SysTick_Config           OEM 0x08027120   CMSIS SysTick_Config
 *   HAL_InitTick             OEM 0x08023264   SysTick bring-up at the HAL rate
 *   NVIC_SetPriorityGrouping OEM 0x08027054   SCB AIRCR PRIGROUP field write
 *   NVIC_SystemReset         OEM 0x08038A14   AIRCR SYSRESETREQ, no return
 *   system_reset             OEM 0x08035CE8   identical OEM body (twin 0x080298E8)
 *   system_software_reset    OEM 0x080382AC   identical OEM body
 *
 * Cross-checked instruction-by-instruction against the raw disassembly, not
 * just the decompiler output. One finding this file records: there is no
 * "DataSynchronizationBarrier" helper in the image. The ARM `dsb sy`
 * instruction (bytes BF F3 4F 8F, listing as "dsb #0xf") that surrounds every
 * AIRCR reset write was once mis-read as a call taking 0xF. The genuine
 * helpers there are inline barriers; 0x08023304 — the address that label had
 * landed on — is systick_delay (src/systick.c), reconstructed there.
 */

#include <stdint.h>

#include "mcu_runtime.h"
#include "systick.h"   /* g_systick_step — doubles as the HAL tick-rate divisor */

/* ── Cortex-M4 core register blocks (ARMv7-M ARM B3.2/B3.4) ─────────────────
 * The OEM reaches every one of these through a literal holding the block
 * base; the C below dereferences the same absolute addresses directly. */

#define SCB_BASE      0xE000ED00u
#define SCB_AIRCR     (*(volatile uint32_t *)(SCB_BASE + 0x0Cu))

#define SYSTICK_BASE  0xE000E010u
#define SYSTICK_CSR   (*(volatile uint32_t *)(SYSTICK_BASE + 0x00u))
#define SYSTICK_RVR   (*(volatile uint32_t *)(SYSTICK_BASE + 0x04u))
#define SYSTICK_CVR   (*(volatile uint32_t *)(SYSTICK_BASE + 0x08u))

/* ── RCC (RM0430 §6), same per-TU #defines as the rest of the tree ─────────── */

#define RCC_BASE      0x40023800u
#define RCC_APB1ENR   (*(volatile uint32_t *)(RCC_BASE + 0x40u))
#define RCC_APB2ENR   (*(volatile uint32_t *)(RCC_BASE + 0x44u))

/* ── HAL RAM globals (CMSIS/CubeF4 names), at their OEM absolute addresses ──
 * The clock-setup code that owns them is not reconstructed yet, so they are
 * read here by address rather than as exported C symbols. */

#define SystemCoreClock   (*(volatile uint32_t *)0x20000118u)  /* Hz   */
#define uwTickPrio        (*(volatile uint32_t *)0x20000018u)

/* Reconstructed in system_stm32f413.c — CMSIS __NVIC_SetPriority. */
extern void nvic_set_priority(int irq_n, uint32_t preempt_priority,
                              uint32_t sub_priority);

/* ── HAL_MspInit (OEM 0x0803C270) ─────────────────────────────────────────────
 * The load, modify, then read-back-and-store pattern in the OEM bytes is the
 * CubeF4 __HAL_RCC_*_CLK_ENABLE() macro shape: each enable is followed by a
 * dummy read of the enable bit (held in a volatile local) to pace the
 * peripheral clock before the next access. */
void HAL_MspInit(void)
{
    volatile uint32_t tmpreg = 0;

    RCC_APB2ENR |= 0x4000u;                 /* SYSCFGEN */
    tmpreg = RCC_APB2ENR & 0x4000u;
    (void)tmpreg;

    RCC_APB1ENR |= 0x10000000u;             /* PWREN */
    tmpreg = RCC_APB1ENR & 0x10000000u;
    (void)tmpreg;
}

/* ── SysTick_Config (OEM 0x08027120) ──────────────────────────────────────────
 * Stock CMSIS SysTick_Config, priority write inlined at the CMSIS default:
 * (1 << 4) - 1 = 15, stored into the SysTick system-handler byte at
 * SCB+0x23 as 15 << 4 = 0xF0. */
uint32_t SysTick_Config(uint32_t ticks)
{
    if ((ticks - 1u) > 0x00FFFFFFu) {        /* LOAD is 24 bits */
        return 1u;
    }

    SYSTICK_RVR = ticks - 1u;
    *(volatile uint8_t *)(SCB_BASE + 0x23u) = 0xF0u;
    SYSTICK_CVR = 0u;
    SYSTICK_CSR = 0x7u;                      /* CLKSOURCE | TICKINT | ENABLE */

    return 0u;
}

/* ── HAL_InitTick (OEM 0x08023264) ────────────────────────────────────────────
 * CubeF4 HAL_InitTick. The tick-rate byte the reload is divided by is the
 * same g_systick_step global the SysTick ISR adds to the free-running
 * counter — one byte serving both roles in the OEM runtime. */
uint32_t HAL_InitTick(uint32_t tick_priority)
{
    if (SysTick_Config(SystemCoreClock / (1000u / g_systick_step)) != 0u) {
        return 1u;
    }

    /* __NVIC_PRIO_BITS is 4 on this part: only priorities 0..15 are valid */
    if (tick_priority > 0xFu) {
        return 1u;
    }

    nvic_set_priority(-1, tick_priority, 0);    /* SysTick_IRQn, sub-prio 0 */
    uwTickPrio = tick_priority;

    return 0u;
}

/* ── NVIC_SetPriorityGrouping (OEM 0x08027054) ────────────────────────────────
 * CMSIS __NVIC_SetPriorityGrouping: keep AIRCR bits 7..0, replace VECTKEY and
 * PRIGROUP (bits 10..8) with (priority_group & 7), re-merging the 0x05FA key.
 * The OEM does no ISB after the write; neither do we. */
void NVIC_SetPriorityGrouping(uint32_t priority_group)
{
    uint32_t reg = SCB_AIRCR;

    reg &= ~(0xFFFF0000u | 0x00000700u);        /* VECTKEY | PRIGROUP fields */
    reg |= ((priority_group & 7u) << 8) | 0x05FA0000u;
    SCB_AIRCR = reg;
}

/* ── Reset entry points (OEM 0x08038A14 / 0x08035CE8 / 0x080382AC) ────────────
 * Byte-identical bodies throughout (only the literal pools differ): DSB,
 * AIRCR = 0x05FA0004 | (AIRCR & 0x700)  — VECTKEY + SYSRESETREQ, PRIGROUP
 * preserved — DSB, then spin until the reset takes effect. */

void NVIC_SystemReset(void)
{
    __asm volatile ("dsb sy" ::: "memory");
    SCB_AIRCR = 0x05FA0004u | (SCB_AIRCR & 0x700u);
    __asm volatile ("dsb sy" ::: "memory");

    for (;;) {
    }
}

void system_reset(void)
{
    __asm volatile ("dsb sy" ::: "memory");
    SCB_AIRCR = 0x05FA0004u | (SCB_AIRCR & 0x700u);
    __asm volatile ("dsb sy" ::: "memory");

    for (;;) {
    }
}

void system_software_reset(void)
{
    __asm volatile ("dsb sy" ::: "memory");
    SCB_AIRCR = 0x05FA0004u | (SCB_AIRCR & 0x700u);
    __asm volatile ("dsb sy" ::: "memory");

    for (;;) {
    }
}
