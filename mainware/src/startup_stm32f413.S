/* mainware startup — VanMoof container envelope, STM32F413 vector table, and
 * Reset_Handler. Reproduces the OEM boot path (Reset_Handler 0x08043E54):
 * set SP, copy .data, zero .bss, paint free RAM with 0x0000000E, then
 * SystemInit -> __libc_init_array -> main.
 *
 * This roots the call graph so the build links to a real (non-empty) image.
 * The image is NOT byte-identical to the OEM: our decoded functions land at
 * linker-assigned addresses, not their OEM addresses, so the vector table and
 * the .text bodies differ. Byte-for-byte comparison would require pinning every
 * function to its OEM address (a matching-decomp setup) — see docs/progress.md.
 */

    .syntax unified
    .cpu cortex-m4
    .fpu softvfp
    .thumb

    .global g_pfnVectors
    .global Default_Handler

/* ---------------------------------------------------------------------------
 * VanMoof container envelope (512 B at the slot base, before the vector table).
 * Magic + version + build-date are reproduced exactly; the CRC32 and total
 * length are post-build patches (zeroed here) — see docs/hardware.md.
 * ------------------------------------------------------------------------- */
    .section .envelope,"a",%progbits
    .byte   0x55, 0xAA, 0x55, 0xAA  /* +0x000 magic (file byte order) */
    .byte   0xF4                    /* +0x004 flag (constant across versions) */
    .byte   0x06                    /* +0x005 patch (1.07.06) */
    .byte   0x07                    /* +0x006 minor */
    .byte   0x01                    /* +0x007 major */
    .word   0x00000000              /* +0x008 CRC32 (VanMoof poly) — patched post-build */
    .word   0x00000000              /* +0x00C total image length — patched post-build */
    .asciz  "Nov  1 2021"           /* +0x010 __DATE__ (12 B incl NUL) */
    .asciz  "10:25:04"              /* +0x01C __TIME__ (9 B incl NUL) */
    .space  0x200 - 0x025, 0xFF     /* +0x025..+0x1FF: 0xFF padding to VTOR */

/* ---------------------------------------------------------------------------
 * Vector table (flash 0x08020200). System slots reference our decoded handlers;
 * the 112 IRQ slots route to Default_Handler until decoded.
 * ------------------------------------------------------------------------- */
    .section .isr_vector,"a",%progbits
    .type   g_pfnVectors, %object
g_pfnVectors:
    .word   _estack                 /* 0  initial SP */
    .word   Reset_Handler           /* 1  */
    .word   NMI_Handler             /* 2  */
    .word   HardFault_Handler       /* 3  */
    .word   MemManage_Handler       /* 4  */
    .word   BusFault_Handler        /* 5  */
    .word   UsageFault_Handler      /* 6  */
    .word   0                       /* 7  reserved */
    .word   0                       /* 8  reserved */
    .word   0                       /* 9  reserved */
    .word   0                       /* 10 reserved */
    .word   SVC_Handler             /* 11 */
    .word   DebugMon_Handler        /* 12 */
    .word   0                       /* 13 reserved */
    .word   PendSV_Handler          /* 14 */
    .word   SysTick_Handler         /* 15 */
#ifdef MAINWARE_STANDALONE
    /* STANDALONE: the 25 OEM-occupied external-IRQ slots route to the
     * vectors.c trampolines; the rest stay on Default_Handler. Slot index
     * == 16 + IRQ number (verified against the OEM table at 0x08020200). */
    .rept   3                       /* 16..18 IRQ 0..2   */
    .word   Default_Handler
    .endr
    .word   RTC_WKUP_IRQHandler     /* 19  IRQ 3  RTC wake-up timer */
    .rept   2                       /* 20..21 IRQ 4..5   */
    .word   Default_Handler
    .endr
    .word   EXTI0_IRQHandler         /* 22  IRQ 6  */
    .word   EXTI1_IRQHandler         /* 23  IRQ 7  */
    .word   EXTI2_IRQHandler         /* 24  IRQ 8  */
    .word   EXTI3_IRQHandler         /* 25  IRQ 9  */
    .word   EXTI4_IRQHandler         /* 26  IRQ 10 announce RX (PC4) */
    .rept   1                       /* 27  IRQ 11  */
    .word   Default_Handler
    .endr
    .word   DMA1_Stream1_IRQHandler /* 28  IRQ 12 display I2C1 TX DMA */
    .rept   10                      /* 29..38 IRQ 13..22 */
    .word   Default_Handler
    .endr
    .word   EXTI9_5_IRQHandler       /* 39  IRQ 23 wheel pulse (EXTI5/8) */
    .rept   1                       /* 40  IRQ 24 */
    .word   Default_Handler
    .endr
    .word   TIM1_UP_TIM10_IRQHandler /* 41  IRQ 25 TIM1 update + TIM10 */
    .rept   5                       /* 42..46 IRQ 26..30 */
    .word   Default_Handler
    .endr
    .word   I2C1_EV_IRQHandler      /* 47  IRQ 31 display bus events */
    .word   I2C1_ER_IRQHandler      /* 48  IRQ 32 display bus errors */
    .rept   4                       /* 49..52 IRQ 33..36 */
    .word   Default_Handler
    .endr
    .word   USART1_IRQHandler        /* 53  IRQ 37 console port 2 */
    .word   USART2_IRQHandler        /* 54  IRQ 38 GSM modem */
    .word   USART3_IRQHandler        /* 55  IRQ 39 eShifter Modbus */
    .word   EXTI15_10_IRQHandler     /* 56  IRQ 40 matrix vsync (EXTI10) */
    .rept   11                      /* 57..67 IRQ 41..51 */
    .word   Default_Handler
    .endr
    .word   UART4_IRQHandler         /* 68  IRQ 52 BMS Modbus bus */
    .word   UART5_IRQHandler         /* 69  IRQ 53 BLE data link */
    .word   TIM6_DAC_IRQHandler      /* 70  IRQ 54 scheduler/sampling */
    .word   TIM7_IRQHandler          /* 71  IRQ 55 wheel timeout */
    .word   DMA2_Stream0_IRQHandler  /* 72  IRQ 56 ADC DMA (I2C3 side) */
    .rept   14                      /* 73..86 IRQ 57..70 */
    .word   Default_Handler
    .endr
    .word   USART6_IRQHandler        /* 87  IRQ 71 inter-module SSPM bus */
    .word   I2C3_EV_IRQHandler      /* 88  IRQ 72 EEPROM/LIS3DH bus */
    .word   I2C3_ER_IRQHandler      /* 89  IRQ 73 */
    .rept   8                       /* 90..97 IRQ 74..81 */
    .word   Default_Handler
    .endr
    .word   UART7_IRQHandler         /* 98  IRQ 82 ES3 console */
    .word   UART8_IRQHandler         /* 99  IRQ 83 BLE-debug link */
    .rept   28                      /* 100..127 IRQ 84..111 unused */
    .word   Default_Handler
    .endr
#else
    .rept   112                     /* 16..127 external IRQs (undecoded) */
    .word   Default_Handler
    .endr
#endif
    .size   g_pfnVectors, .-g_pfnVectors

/* ---------------------------------------------------------------------------
 * Reset_Handler (OEM 0x08043E54).
 * ------------------------------------------------------------------------- */
    .section .text.Reset_Handler,"ax",%progbits
    .weak   Reset_Handler
    .type   Reset_Handler, %function
Reset_Handler:
    ldr     sp, =_estack

    movs    r1, #0
    b       LoopCopyData
CopyData:
    ldr     r3, =_sidata
    ldr     r3, [r3, r1]
    str     r3, [r0, r1]
    adds    r1, r1, #4
LoopCopyData:
    ldr     r0, =_sdata
    ldr     r3, =_edata
    adds    r2, r0, r1
    cmp     r2, r3
    bcc     CopyData

    ldr     r2, =_sbss
    b       LoopZeroBss
ZeroBss:
    movs    r3, #0
    str     r3, [r2], #4
LoopZeroBss:
    ldr     r3, =_ebss
    cmp     r2, r3
    bcc     ZeroBss

#ifdef MAINWARE_STANDALONE
    /* STANDALONE: the .newstate window (leftover/new runtime state, above the
     * SRAM log at 0x2004FC04) sits OUTSIDE the OEM windows — copy its .data
     * image and zero its .bss here, before the OEM paint loop. */
    ldr     r0, =_sd2
    ldr     r3, =_ed2
    cmp     r0, r3
    beq     NoNewData
    ldr     r1, =_sid2
    movs    r2, #0
LoopCopyNewData:
    ldr     r4, [r1, r2]
    str     r4, [r0, r2]
    adds    r2, r2, #4
    adds    r4, r0, r2
    cmp     r4, r3
    bcc     LoopCopyNewData
NoNewData:
    ldr     r2, =_sb2
    b       LoopZeroNewBss
ZeroNewBss:
    movs    r3, #0
    str     r3, [r2], #4
LoopZeroNewBss:
    ldr     r3, =_eb2
    cmp     r2, r3
    bcc     ZeroNewBss
#endif

    /* Paint the free RAM with 0x0000000E — the OEM's free-RAM/stack fill.
     * OEM paints from _ebss; STANDALONE paints from _paint_start (above the
     * new-state window: newlib statics + malloc arena + new globals). */
#ifdef MAINWARE_STANDALONE
    ldr     r2, =_paint_start
#else
    ldr     r2, =_ebss
#endif
    ldr     r4, =_estack
    movs    r3, #0x0E
    b       LoopFill
Fill:
    str     r3, [r2], #4
LoopFill:
    cmp     r2, r4
    bcc     Fill

    bl      SystemInit
    bl      __libc_init_array
    bl      main
    bx      lr
    .size   Reset_Handler, .-Reset_Handler

/* ---------------------------------------------------------------------------
 * Default_Handler — spin (the OEM's undecoded IRQ slots; also the link target
 * for system slots not yet given a real body).
 * ------------------------------------------------------------------------- */
    .section .text.Default_Handler,"ax",%progbits
    .type   Default_Handler, %function
Default_Handler:
    b       .
    .size   Default_Handler, .-Default_Handler

/* ---------------------------------------------------------------------------
 * reset_region_empty_stub (OEM 0x08043EC8) — an unreferenced no-op that sits in
 * the reset region just past Default_Handler: no callers, not a vector target.
 * Full frame + nop + return; behaviourally a no-op. Reconstructed (exact
 * instruction sequence) for coverage of the reset/startup flash region.
 * ------------------------------------------------------------------------- */
    .section .text.reset_region_empty_stub,"ax",%progbits
    .type   reset_region_empty_stub, %function
reset_region_empty_stub:
    push    {r3, r4, r5, r6, r7, lr}
    nop
    pop     {r3, r4, r5, r6, r7}
    pop     {r3}
    mov     lr, r3
    bx      lr
    .size   reset_region_empty_stub, .-reset_region_empty_stub

/* ---------------------------------------------------------------------------
 * Link entry + placeholders so the default (faithful-check) build links:
 *   main             — the real super-loop is sourced in src/main.c (OEM
 *                      0x0803DEA8) but defined __attribute__((weak)) there, so
 *                      this STRONG spin-stub remains the link target while main's
 *                      callee closure still has extern gaps. The STANDALONE
 *                      build (-DMAINWARE_STANDALONE, `make standalone`) drops
 *                      this stub and compiles src/main.c's main strong, rooting
 *                      the whole application graph.
 *   __libc_init_array— newlib CRT (vendor-stock); empty until libc is linked,
 *                      which the standalone build does.
 * ------------------------------------------------------------------------- */
#ifndef MAINWARE_STANDALONE
    .section .text.main_stub,"ax",%progbits
    .global main
    .type   main, %function
main:
    b       .
    .size   main, .-main

    .section .text.libc_init_stub,"ax",%progbits
    .weak   __libc_init_array
    .type   __libc_init_array, %function
__libc_init_array:
    bx      lr
    .size   __libc_init_array, .-__libc_init_array
#endif /* !MAINWARE_STANDALONE */
