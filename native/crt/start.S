.machine ppc64

.section .text.start,"ax"
.globl _start
.type _start,@function
_start:
  mflr %r0
  stw %r0, 4(%r1)
  stwu %r1, -0x100(%r1)
  bl rnx_start
  addi %r1, %r1, 0x100
  lwz %r0, 4(%r1)
  mtlr %r0
  blr

.text
