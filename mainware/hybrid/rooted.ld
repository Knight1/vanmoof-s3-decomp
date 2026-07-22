ENTRY(main)
MEMORY
{
  F (rx)  : ORIGIN = 0x08056000, LENGTH = 0x400000
  R (rwx) : ORIGIN = 0x20009E00, LENGTH = 0x00020000
}
_estack = 0x20037000;
SECTIONS
{
  .t 0x08056000 : { *(.text .text*) *(.rodata .rodata*) *(.glue_7*) *(.eh_frame) . = ALIGN(4); } > F
  .d : { _sdata = .; *(.data .data*) _edata = .; } > R AT > F
  .b (NOLOAD) : { _sbss = .; *(.bss .bss* COMMON) _ebss = .; PROVIDE(end = .); PROVIDE(_end = .); } > R
  /DISCARD/ : { *(.isr_vector) *(.envelope) }
  .ARM.attributes 0 : { *(.ARM.attributes) }
}
