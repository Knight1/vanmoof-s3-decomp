/* hybrid/vectors_hybrid.c — VTOR-relocation ISR override (flash-resident table).
 *
 * SRAM is full on this target: OEM static globals end at _ebss=0x20009DB0, the
 * heap/stack runs to _estack=0x20037000, and 0x2003700C..0x2004FC00 is the OEM
 * in-SRAM circular log buffer. So the relocated vector table lives in FLASH (our
 * appended .hvectors, 512-aligned) — VTOR accepts a flash pointer — and the only
 * SRAM we touch is a 4-byte proof marker at the top word of SRAM (0x2004FFFC),
 * above the OEM log's write reach (log_putc writes through 0x2004FC00).
 *
 * The table is a byte copy of the OEM vectors @0x08020200 with the EXTI9_5 slot
 * (idx 39) redirected to our handler, which bumps the marker then chains to the
 * OEM original (0x0803CA79, bound as oem_exti9_5_isr). Install: point VTOR at our
 * table (bootstrap via one `bl hybrid_install_vectors` patched into OEM boot). */

#include <stdint.h>

#define SCB_VTOR  (*(volatile uint32_t *)0xE000ED08u)
/* top word of the 320 KB SRAM (ends 0x2004FFFF). The OEM log's write path
 * (log_putc) actually writes up to and INCLUDING 0x2004FC00 before wrapping, so
 * the marker sits well above that, at the very top of SRAM. */
#define MARKER    (*(volatile uint32_t *)0x2004FFFCu)

/* Full reconstruction of the OEM EXTI9_5 ISR (0x0803CA78) with OUR sourced
 * functions: our reconstructed wheel-speed capture hook, then the HAL EXTI demux
 * (lines 5 and 8). exti9_5_app_hook is ours (sensor.c); HAL_GPIO_EXTI_IRQHandler
 * is bound to the OEM's. This runs our wheel-speed logic on real hardware. */
extern void exti9_5_app_hook(void);                    /* sensor.c — reconstructed */
extern void HAL_GPIO_EXTI_IRQHandler(unsigned short);  /* OEM 0x08026AD4 (bound)   */

void hybrid_exti9_5_handler(void)
{
    MARKER++;                          /* <-- our appended code ran */
    exti9_5_app_hook();                /* OUR reconstructed wheel-speed capture */
    HAL_GPIO_EXTI_IRQHandler(0x20);    /* EXTI line 5 */
    HAL_GPIO_EXTI_IRQHandler(0x100);   /* EXTI line 8 */
}

/* relocated table in flash; word 39 (EXTI9_5) -> our handler */
__attribute__((aligned(512), section(".hvectors"), used))
const uint32_t g_hybrid_vectors[114] = {
    0x20037000,
    0x08043e55,
    0x0803c975,
    0x0803c989,
    0x0803c99d,
    0x0803c9b1,
    0x0803c9c5,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x0803c9d9,
    0x0803c9ed,
    0x00000000,
    0x0803ca01,
    0x0803ca15,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x0803ca21,
    0x08043eb9,
    0x08043eb9,
    0x0803ca31,
    0x0803ca3b,
    0x0803ca45,
    0x0803ca4f,
    0x0803ca59,
    0x08043eb9,
    0x0803ca69,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    (uint32_t)&hybrid_exti9_5_handler,
    0x08043eb9,
    0x0803ca91,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x0803caa9,
    0x0803cab9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x0803cac9,
    0x0803cad1,
    0x0803cad9,
    0x0803cae1,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x0803caed,
    0x0803caf5,
    0x0803cafd,
    0x0803cb11,
    0x0803cb25,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x0803cb35,
    0x0803cb3d,
    0x0803cb4d,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x00000000,
    0x00000000,
    0x08043eb9,
    0x08043eb9,
    0x0803cb5d,
    0x0803cb65,
    0x08043eb9,
    0x08043eb9,
    0x00000000,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
    0x00000000,
    0x00000000,
    0x08043eb9,
    0x00000000,
    0x00000000,
    0x08043eb9,
    0x08043eb9,
    0x08043eb9,
};

void hybrid_install_vectors(void)
{
    __asm volatile ("dsb 0xf" ::: "memory");
    SCB_VTOR = (uint32_t)&g_hybrid_vectors[0];
    __asm volatile ("dsb 0xf; isb 0xf" ::: "memory");
}
