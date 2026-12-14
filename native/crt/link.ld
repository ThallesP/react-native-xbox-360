ENTRY(_start)

SECTIONS
{
  __image_base = 0x82000000;
  . = 0x82010000;

  .text : {
    KEEP(*(.text.start))
    KEEP(*(.text.xex_thunks))
    *(.text .text.*)
  }

  . = ALIGN(0x10000);
  .rdata : {
    KEEP(*(.rodata.xex_imports))
    *(.rodata .rodata.* .srodata .srodata.*)
    . = ALIGN(4);
    __init_array_start = .;
    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
    KEEP(*(.init_array .ctors))
    __init_array_end = .;
  }

  . = ALIGN(0x10000);
  .data : {
    *(.data .data.* .sdata .sdata.* .got .got2)
    *(.bss .bss.* .sbss .sbss.* COMMON)
  }

  . = ALIGN(0x10000);
  __image_end = .;

  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.gnu.attributes) }
}
