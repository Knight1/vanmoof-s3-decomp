#ifndef MAINWARE_MCU_RUNTIME_H
#define MAINWARE_MCU_RUNTIME_H

#include <stdint.h>

/* CubeF4/CMSIS MCU-runtime leaf functions (src/mcu_runtime.c). These are the
 * vendor-runtime helpers every other subsystem calls into — not application
 * logic. The OEM addresses in the comments are the 1.07.06 image layout. */

/* 0x0803C270 — enable the SYSCFG (APB2ENR bit 14) and PWR (APB1ENR bit 28)
 * clocks, with the CubeF4 dummy readback pacing each enable. */
void HAL_MspInit(void);

/* 0x08027120 — stock CMSIS SysTick_Config: 24-bit LOAD check, SysTick
 * priority at the CMSIS default 15, VAL clear, then
 * CLKSOURCE|TICKINT|ENABLE. Returns 0 on success, 1 on a too-large reload. */
uint32_t SysTick_Config(uint32_t ticks);

/* 0x08023264 — CubeF4 HAL_InitTick: arm SysTick at the HAL tick rate
 * (reload = SystemCoreClock / (1000 / tick rate byte)), program the SysTick
 * priority (only 0..15 valid) and record it in uwTickPrio.
 * Returns 0 (HAL_OK) / 1 (HAL_ERROR). */
uint32_t HAL_InitTick(uint32_t tick_priority);

/* 0x08027054 — CMSIS __NVIC_SetPriorityGrouping: rewrite AIRCR.PRIGROUP
 * (bits 10..8) with priority_group & 7, re-merging the 0x05FA VECTKEY. */
void NVIC_SetPriorityGrouping(uint32_t priority_group);

/* Reset entry points: assert AIRCR.SYSRESETREQ (keeping the PRIGROUP field),
 * DSB before and after, spin until the reset takes effect — never return.
 * The image carries three byte-identical copies of this body (plus a fourth
 * twin of system_reset at 0x080298E8); one C definition serves all callers. */
void NVIC_SystemReset(void);      /* 0x08038A14 */
void system_reset(void);          /* 0x08035CE8 (twin at 0x080298E8) */
void system_software_reset(void); /* 0x080382AC */

#endif
