ENTRY(reset)
MEMORY {
  rom (rx) : ORIGIN = DEFINED(PROBE) ? 0x2000 : 0, LENGTH = 8192
  ram (rw) : ORIGIN = 0x20000000, LENGTH = 3072
}
SECTIONS {
  .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) } > rom
  .data : { *(.data*) } > ram
  ASSERT(SIZEOF(.data) == 0, "No initialized RAM in reset handler")
  .bss (NOLOAD) : { *(.bss*) *(COMMON) } > ram
}
