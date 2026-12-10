.section .rodata
.globl js_prelude_source
js_prelude_source:
.incbin "js-prelude.js"
.globl js_prelude_source_end
js_prelude_source_end:
.byte 0
