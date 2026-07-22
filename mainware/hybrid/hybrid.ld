/* hybrid.ld — APPEND-image placement for the hybrid mainware.
 *
 * Our reconstructed functions we choose to OVERRIDE go into the free-flash
 * window above the OEM image; everything else resolves to the OEM's own code
 * via hybrid/oem_symbols.ld (pass it as a second -T script). The OEM image at
 * 0x08020000..~0x080556A0 stays intact — this blob is appended, not overlaid.
 *
 * Flash map (docs/hardware.md): OEM mainware ends ~0x080556A0; 0x08055700..
 * 0x0807FFFF (~170 KB) is free ("room for growth / OTA cache"). We start our
 * .text at the next 128-byte boundary, 0x08056000.  The AT24 EEPROM is external
 * (I2C), so no internal-flash config region is at risk.
 *
 * Root the override set at link time with -Wl,--undefined=<fn> (+ --gc-sections);
 * only those functions and their non-OEM-bound dependencies are placed here. */

ENTRY(Reset_Handler)

MEMORY
{
    FREEFLASH (rx)  : ORIGIN = 0x08056000, LENGTH = 0x29A00   /* -> 0x0807FA00, inside the free window */
    FREESRAM  (rwx) : ORIGIN = 0x2000A000, LENGTH = 0x2A000   /* free SRAM above OEM globals, below stack */
}

_estack = 0x20037000;                 /* OEM initial SP (unused here, kept for refs) */

SECTIONS
{
    /* relocated vector table in flash — must be 512-aligned for VTOR; the
     * append origin 0x08056000 already satisfies that. */
    .hvectors 0x08056000 :
    {
        . = ALIGN(512);
        _hybrid_flash_start = .;
        KEEP (*(.hvectors))
    } > FREEFLASH

    .htext :
    {
        . = ALIGN(4);
        *(.text .text*)
        *(.glue_7) *(.glue_7t) *(.eh_frame)
        KEEP (*(.init))
        KEEP (*(.fini))
        . = ALIGN(4);
    } > FREEFLASH

    .hrodata :
    {
        . = ALIGN(4);
        *(.rodata .rodata*)
        . = ALIGN(4);
    } > FREEFLASH

    .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > FREEFLASH
    .ARM       : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > FREEFLASH

    . = ALIGN(4);
    _hybrid_flash_end = .;
    _sidata = LOADADDR(.hdata);

    .hdata :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data .data*)
        . = ALIGN(4);
        _edata = .;
    } > FREESRAM AT > FREEFLASH

    .hbss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        __bss_start__ = _sbss;
        *(.bss .bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
        __bss_end__ = _ebss;
    } > FREESRAM

    ._heap_stack (NOLOAD) :
    {
        . = ALIGN(8);
        PROVIDE(end = .);
        PROVIDE(_end = .);
        . = . + 0x400;
        . = ALIGN(8);
    } > FREESRAM

    /* The OEM already owns the reset vectors + container envelope; the append
     * blob must not re-emit them. */
    /DISCARD/ : { *(.isr_vector) *(.envelope) }

    .ARM.attributes 0 : { *(.ARM.attributes) }
}
