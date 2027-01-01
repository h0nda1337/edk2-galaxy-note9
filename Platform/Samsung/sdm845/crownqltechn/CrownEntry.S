// SPDX-License-Identifier: BSD-2-Clause-Patent
// AArch64 diagnostic handoff. x0 points at the bootloader's live FDT.
// Keep the temporary stack and verdict inside the loaded image.
.section .entry, "ax"
.global CrownEntry
CrownEntry:
  b validate
  .word 0
  .quad 0
  .quad 0x8000 + UEFI_SIZE
  .quad 0
  .space 24
  .ascii "ARM\x64"
  .word 0
  .ascii "CROWN-LB"
target:  .quad UEFI_BASE
length:  .quad UEFI_SIZE
verdict: .word 0
  .word 0

validate:
  msr daifset, #0xf
  mov x19, x0
  adr x20, CrownEntry
  mov x1, #0x80000000
  cmp x20, x1
  b.lo reject
  ldr x2, length
  add x3, x20, #0x8000
  add x3, x3, x2
  mov x1, #0x85600000
  cmp x3, x1
  b.hi reject
  // The FDT and the in-image stack may not alias. Allow up to 2 MiB.
  cmp x19, x3
  b.hs handoff
  cmp x19, x20
  b.hs reject
  sub x1, x20, x19
  cmp x1, #0x200000
  b.lo reject
handoff:
  add x1, x20, #0x8000
  mov sp, x1
  bl CrownPreflight
  mov w1, w0
  cmp w0, #1
  b.ne decline
  mov w1, #1
  adr x2, verdict
  str w1, [x2]
  dsb sy
  add x4, x20, #0x8000
  ldr x5, target
  ldr x6, length
copy:
  ldp x2, x3, [x4], #16
  stp x2, x3, [x5], #16
  subs x6, x6, #16
  b.ne copy
  dsb sy
  ic iallu
  dsb sy
  isb
  mov x0, x19
  ldr x5, target
  br x5
reject:
  mov w1, #2
decline:
  adr x2, verdict
  str w1, [x2]
  dsb sy
1:
  wfe
  b 1b
