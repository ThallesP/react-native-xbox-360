.machine ppc64

.text
.p2align 2
.globl libc_tests_worker_entry
.type libc_tests_worker_entry,@function
libc_tests_worker_entry:
  mflr %r0
  stw %r0, -8(%r1)
  stwu %r1, -0x80(%r1)
  bl libc_tests_worker
  addi %r1, %r1, 0x80
  lwz %r0, -8(%r1)
  mtlr %r0
  blr
