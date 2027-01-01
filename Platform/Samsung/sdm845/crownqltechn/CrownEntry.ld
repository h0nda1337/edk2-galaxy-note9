/* SPDX-License-Identifier: BSD-2-Clause-Patent */
ENTRY(CrownEntry)
PHDRS {
  code PT_LOAD FLAGS(5);
  stack PT_LOAD FLAGS(6);
}
SECTIONS {
  . = 0;
  .text : { KEEP(*(.entry)) *(.text .text.*) } :code
  .rodata : { *(.rodata .rodata.*) }
  .data : { *(.data .data.*) *(.bss .bss.*) *(COMMON) }
  ASSERT(SIZEOF(.data) == 0, "entry code must not require writable globals")
  ASSERT(. <= 0x4000, "preflight code overlaps the 16 KiB stack")
  .stack 0x4000 : { FILL(0) . += 0x3fff; BYTE(0) } :stack
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
