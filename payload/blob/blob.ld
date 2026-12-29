SECTIONS {
  . = 0;
  .head  : { KEEP(*(.head)) }
  .text  : { KEEP(*(.text.stub)) *(.text*) }
  .rodata : { *(.rodata*) }
  .rela.dyn : { __rela_start = .; *(.rela*) __rela_end = .; }
  .relr.dyn : { __relr_start = .; *(.relr*) __relr_end = .; }
  .dynsym : { *(.dynsym) }
  .hash : { *(.hash) }
  .gnu.hash : { *(.gnu.hash) }
  .dynstr : { *(.dynstr) }
  .dynamic : { *(.dynamic) }
  .got : { *(.got*) }
  .data  : { *(.data*) }
  .init_array : { __init_array_start = .; KEEP(*(SORT(.init_array*))) KEEP(*(SORT(.ctors*))) __init_array_end = .; }
  .bss : { __bss_start = .; *(.bss*) *(COMMON) *(.lastbss) }
  _end = .;
  . = 0x100000000;
  .far : { *(.lrodata*) *(.ldata*) }
  .farbss : { *(.lbss*) }
  .symtab : { *(.symtab) }
  .shstrtab : { *(.shstrtab) }
  .strtab : { *(.strtab) }
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
