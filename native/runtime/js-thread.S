.machine ppc64

.text
.p2align 2
.globl rnx_js_thread_entry
.type rnx_js_thread_entry,@function
rnx_js_thread_entry:
  mflr %r0
  stw %r0, -8(%r1)
  stwu %r1, -0x80(%r1)
  bl rnx_js_thread_main
  addi %r1, %r1, 0x80
  lwz %r0, -8(%r1)
  mtlr %r0
  blr
