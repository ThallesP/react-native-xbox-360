.machine ppc64

.text
.p2align 2
.globl libc_timebase
.type libc_timebase,@function
libc_timebase:
  mftb %r4
  srdi %r3, %r4, 32
  clrldi %r4, %r4, 32
  blr
