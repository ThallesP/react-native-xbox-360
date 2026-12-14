.machine ppc64

.macro KERNEL_CALLBACK name, target
.section .text.\name,"ax",@progbits
.p2align 2
.globl \name
.type \name,@function
\name:
  mflr %r0
  stw %r0, -8(%r1)
  stwu %r1, -0x80(%r1)
  bl \target
  addi %r1, %r1, 0x80
  lwz %r0, -8(%r1)
  mtlr %r0
  blr
.endm

KERNEL_CALLBACK rnx_gpu_interrupt_entry, rnx_gpu_interrupt
KERNEL_CALLBACK rnx_gpu_engines_entry, rnx_gpu_engines
KERNEL_CALLBACK xpo_audio_render_entry, xpo_audio_render
KERNEL_CALLBACK xpo_audio_thread_entry, xpo_audio_thread
KERNEL_CALLBACK xpo_storage_thread_entry, xpo_storage_thread
KERNEL_CALLBACK net_tls_thread_entry, net_tls_thread
