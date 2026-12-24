	.section .rodata
	.balign 128
	.globl SHADERS, BLIT_V, BLIT_F
SHADERS:
	.incbin "ps3/shaders/shaders.bin"
	.balign 128
BLIT_V:
	.incbin "ps3/build/blit.vpo"
	.balign 128
BLIT_F:
	.incbin "ps3/build/blit.fpo"
	.balign 128
