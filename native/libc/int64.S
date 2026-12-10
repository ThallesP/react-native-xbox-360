.machine ppc64

.macro FUNCTION name
.text
.p2align 2
.globl \name
.type \name,@function
\name:
.endm

.macro JOIN_OPERANDS
  rldimi %r4, %r3, 32, 0
  rldimi %r6, %r5, 32, 0
.endm

FUNCTION __udivdi3
  JOIN_OPERANDS
  divdu %r4, %r4, %r6
  srdi %r3, %r4, 32
  clrldi %r4, %r4, 32
  blr

FUNCTION __divdi3
  JOIN_OPERANDS
  divd %r4, %r4, %r6
  srdi %r3, %r4, 32
  clrldi %r4, %r4, 32
  blr

FUNCTION __umoddi3
  JOIN_OPERANDS
  divdu %r7, %r4, %r6
  mulld %r7, %r7, %r6
  subf %r4, %r7, %r4
  srdi %r3, %r4, 32
  clrldi %r4, %r4, 32
  blr

FUNCTION __moddi3
  JOIN_OPERANDS
  divd %r7, %r4, %r6
  mulld %r7, %r7, %r6
  subf %r4, %r7, %r4
  srdi %r3, %r4, 32
  clrldi %r4, %r4, 32
  blr
