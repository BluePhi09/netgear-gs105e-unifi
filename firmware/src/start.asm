; Called by the C startup code before anything else. The bootloader jumps to 0x1000 with its own settings in place.
	.module start
	.globl ___sdcc_external_startup
	.area HOME (CODE)

___sdcc_external_startup::
	mov	0xA8,#0		; no interrupts: their vectors at 0x0003 on belong to the bootloader
	mov	0xE8,#0
	mov	0x96,#3		; code 0x4000-0xffff is flash bank 3
	mov	0x92,#0		; high byte of movx @r0
	mov	0x8E,#0		; no wait states for data memory
	mov	0x97,#0		; data memory 0x4000-0xbfff is RAM, not a view of the flash
	mov	0xB9,#0		; as Netgear's firmware
	mov	0xBA,#0x80
	mov	dpl,#0		; run the rest of the startup code
	ret

; Calls between the flash banks 3 and 4: functions marked __banked. The compiler puts address and bank in r0 to r2.
	.globl __sdcc_banked_call, __sdcc_banked_ret
	.area CSEG (CODE)
__sdcc_banked_call::
	push	0x96
	xch	a,r0
	push	acc
	mov	a,r1
	push	acc
	mov	0x96,r2
	xch	a,r0
	ret				; into the function

__sdcc_banked_ret::
	pop	0x96
	ret
