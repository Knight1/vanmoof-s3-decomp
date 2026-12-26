/*
 * cube_runtime_glue.c — Cube runtime residents the vendored HAL modules
 * reference but that belong to Cube's hal.c/system_stm32f4xx.c (neither of
 * which the standalone build links whole: hal.c's weak MspInit + our strong
 * board Msp callbacks would only collide, and the tree ships its own
 * system_stm32f413.c/SystemInit).
 *
 *  - HAL_GetTick: the OEM's tick global IS the Muco systick counter at
 *    0x20009704 (g_systick_counter, advanced by SysTick_Handler →
 *    systick_tick(), += g_systick_step ms) — the timed-out spots in the
 *    vendored FLASH/I2C code compare deltas, so the counter is the ms tick.
 *  - AHBPrescTable/APBPrescTable: the stock CubeF4 v1.25.2 contents —
 *    byte-verified against the OEM's own table at flash 0x0804F854.
 *  - _init/_fini: newlib's __libc_init_array calls _init; the OEM's is the
 *    2-byte `bx lr` at 0x08043EBC.
 *
 * SystemCoreClock is NOT defined here: the linker binds it to its OEM slot
 * 0x20000118 (see tools/sa_oem_placements.ld), where rcc_clock_config stores
 * the live HCLK and the OEM .data image supplies the boot-time value.
 */

#include <stdint.h>

#include "systick.h"    /* systick_now() — the 0x20009704 tick counter */

uint32_t HAL_GetTick(void)
{
    return systick_now();
}

const uint8_t AHBPrescTable[16] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 6, 7, 8, 9};
const uint8_t APBPrescTable[8]  = {0, 0, 0, 0, 1, 2, 3, 4};

/* newlib CRT hooks (OEM 0x08043EBC `_init` is a bare `bx lr`). */
void _init(void) {}
void _fini(void) {}
