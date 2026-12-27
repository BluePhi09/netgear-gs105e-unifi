; SHA-256's work on one block, for sha256.c: void sha_block(__xdata hash_t *hash)
;
; The names a to h and the block's 16 words lie at the top of the internal memory, as in field.asm. All words have their
; lowest byte first. The word that is worked on, x, is in r4 to r7. In round r2 the name n is the word (n - round) modulo 8,
; so nothing has to be moved from one to the next.
	.module block
	.globl _sha_block, _restart
	.area BANK4 (CODE)

NAMES = 0xA0
WORDS = 0xC0

; r0 = where the name or the word is whose number is in a
name:	clr	c
	subb	a,r2
	anl	a,#7
	rl	a
	rl	a
	add	a,#NAMES
	mov	r0,a
	ret
word:	add	a,r2
	anl	a,#15
	rl	a
	rl	a
	add	a,#WORDS
	mov	r0,a
	ret

; x = what is at r0
load:	mov	a,@r0
	mov	r4,a
	inc	r0
	mov	a,@r0
	mov	r5,a
	inc	r0
	mov	a,@r0
	mov	r6,a
	inc	r0
	mov	a,@r0
	mov	r7,a
	sjmp	back

exclusive:
	mov	a,@r0
	xrl	a,r4
	mov	r4,a
	inc	r0
	mov	a,@r0
	xrl	a,r5
	mov	r5,a
	inc	r0
	mov	a,@r0
	xrl	a,r6
	mov	r6,a
	inc	r0
	mov	a,@r0
	xrl	a,r7
	mov	r7,a
back:	dec	r0
	dec	r0
	dec	r0
	ret

both:	mov	a,@r0
	anl	a,r4
	mov	r4,a
	inc	r0
	mov	a,@r0
	anl	a,r5
	mov	r5,a
	inc	r0
	mov	a,@r0
	anl	a,r6
	mov	r6,a
	inc	r0
	mov	a,@r0
	anl	a,r7
	mov	r7,a
	sjmp	back

; The name h, or what is at r0, grows by x
add_to_h:
	mov	a,#7
	lcall	name
add_to:	mov	a,@r0
	add	a,r4
	mov	@r0,a
	inc	r0
	mov	a,@r0
	addc	a,r5
	mov	@r0,a
	inc	r0
	mov	a,@r0
	addc	a,r6
	mov	@r0,a
	inc	r0
	mov	a,@r0
	addc	a,r7
	mov	@r0,a
	sjmp	back

; Rotates x to the right, by 8 bits and those in a, or only by those
eight_and:
	xch	a,r4
	xch	a,r7
	xch	a,r6
	xch	a,r5
	xch	a,r4
rotate:	mov	r3,a
1$:	mov	a,r4
	rrc	a
	mov	a,r7
	rrc	a
	mov	r7,a
	mov	a,r6
	rrc	a
	mov	r6,a
	mov	a,r5
	rrc	a
	mov	r5,a
	mov	a,r4
	rrc	a
	mov	r4,a
	djnz	r3,1$
	ret

_sha_block:
	mov	a,sp			; this is the deepest the stack gets. Were it to reach the names, the switch
	add	a,#0x100 - (NAMES - 2)	; would go on anywhere; so it rather starts again, and the tests notice.
	jnc	2$
	ljmp	_restart
2$:	mov	r1,dpl			; not on the stack
	mov	b,dph
	mov	r0,#NAMES
	mov	r3,#32 + 64
1$:	movx	a,@dptr
	mov	@r0,a
	inc	dptr
	inc	r0
	djnz	r3,1$
	mov	dptr,#constants
	mov	r2,#0

round:	mov	a,r2
	add	a,#-16
	jc	1$
	ljmp	2$
1$:	mov	a,#1			; rotated by 7, by 18, and shifted by 3
	lcall	word
	lcall	load
	mov	a,#3
	lcall	eight_and
	lcall	exclusive
	mov	a,#4
	lcall	rotate
	lcall	exclusive		; without the bits that a shift loses
	mov	a,@r0
	anl	a,#7
	xrl	a,r4
	mov	r4,a
	mov	a,#3
	lcall	rotate
	clr	a
	lcall	word
	lcall	add_to
	mov	a,#14			; 17, 19, and shifted by 10
	lcall	word
	lcall	load
	mov	a,#2
	lcall	rotate
	lcall	exclusive
	mov	a,#7
	lcall	rotate
	lcall	exclusive
	mov	a,@r0
	xrl	a,r4
	mov	r4,a
	inc	r0
	mov	a,@r0
	anl	a,#3
	xrl	a,r5
	mov	r5,a
	mov	a,#2
	lcall	eight_and
	clr	a
	lcall	word
	lcall	add_to
	mov	a,#9
	lcall	word
	lcall	load
	clr	a
	lcall	word
	lcall	add_to

2$:	mov	a,#4			; e by 6, 11 and 25
	lcall	name
	lcall	load
	mov	a,#6
	lcall	eight_and
	lcall	exclusive
	mov	a,#5
	lcall	rotate
	lcall	exclusive
	mov	a,#6
	lcall	rotate
	lcall	add_to_h
	mov	a,#5			; f where e has a one, else g
	lcall	name
	lcall	load
	mov	a,#6
	lcall	name
	lcall	exclusive
	mov	a,#4
	lcall	name
	lcall	both
	mov	a,#6
	lcall	name
	lcall	exclusive
	lcall	add_to_h
	clr	a
	lcall	word
	lcall	load
	lcall	add_to_h
	clr	a
	movc	a,@a+dptr
	mov	r4,a
	inc	dptr
	clr	a
	movc	a,@a+dptr
	mov	r5,a
	inc	dptr
	clr	a
	movc	a,@a+dptr
	mov	r6,a
	inc	dptr
	clr	a
	movc	a,@a+dptr
	mov	r7,a
	inc	dptr
	lcall	add_to_h
	lcall	load			; d grows by that
	mov	a,#3
	lcall	name
	lcall	add_to
	clr	a			; a by 2, 13 and 22
	lcall	name
	lcall	load
	mov	a,#1
	lcall	eight_and
	lcall	exclusive
	mov	a,#3
	lcall	eight_and
	lcall	exclusive
	mov	a,#2
	lcall	rotate
	lcall	add_to_h
	clr	a			; what two of a, b and c have: a and b, or one of them and c
	lcall	name
	lcall	load
	mov	a,#1
	lcall	name
	lcall	both
	lcall	add_to_h
	clr	a
	lcall	name
	lcall	load
	mov	a,#1
	lcall	name
	lcall	exclusive
	mov	a,#2
	lcall	name
	lcall	both
	lcall	add_to_h
	inc	r2
	cjne	r2,#64,3$
	sjmp	4$
3$:	ljmp	round

4$:	mov	dpl,r1
	mov	dph,b
	mov	r0,#NAMES
	mov	r2,#8
5$:	mov	r3,#4
	clr	c
6$:	movx	a,@dptr
	addc	a,@r0
	movx	@dptr,a
	inc	dptr
	inc	r0
	djnz	r3,6$
	djnz	r2,5$
	ret

constants:
	.db	0x98, 0x2F, 0x8A, 0x42, 0x91, 0x44, 0x37, 0x71, 0xCF, 0xFB, 0xC0, 0xB5, 0xA5, 0xDB, 0xB5, 0xE9
	.db	0x5B, 0xC2, 0x56, 0x39, 0xF1, 0x11, 0xF1, 0x59, 0xA4, 0x82, 0x3F, 0x92, 0xD5, 0x5E, 0x1C, 0xAB
	.db	0x98, 0xAA, 0x07, 0xD8, 0x01, 0x5B, 0x83, 0x12, 0xBE, 0x85, 0x31, 0x24, 0xC3, 0x7D, 0x0C, 0x55
	.db	0x74, 0x5D, 0xBE, 0x72, 0xFE, 0xB1, 0xDE, 0x80, 0xA7, 0x06, 0xDC, 0x9B, 0x74, 0xF1, 0x9B, 0xC1
	.db	0xC1, 0x69, 0x9B, 0xE4, 0x86, 0x47, 0xBE, 0xEF, 0xC6, 0x9D, 0xC1, 0x0F, 0xCC, 0xA1, 0x0C, 0x24
	.db	0x6F, 0x2C, 0xE9, 0x2D, 0xAA, 0x84, 0x74, 0x4A, 0xDC, 0xA9, 0xB0, 0x5C, 0xDA, 0x88, 0xF9, 0x76
	.db	0x52, 0x51, 0x3E, 0x98, 0x6D, 0xC6, 0x31, 0xA8, 0xC8, 0x27, 0x03, 0xB0, 0xC7, 0x7F, 0x59, 0xBF
	.db	0xF3, 0x0B, 0xE0, 0xC6, 0x47, 0x91, 0xA7, 0xD5, 0x51, 0x63, 0xCA, 0x06, 0x67, 0x29, 0x29, 0x14
	.db	0x85, 0x0A, 0xB7, 0x27, 0x38, 0x21, 0x1B, 0x2E, 0xFC, 0x6D, 0x2C, 0x4D, 0x13, 0x0D, 0x38, 0x53
	.db	0x54, 0x73, 0x0A, 0x65, 0xBB, 0x0A, 0x6A, 0x76, 0x2E, 0xC9, 0xC2, 0x81, 0x85, 0x2C, 0x72, 0x92
	.db	0xA1, 0xE8, 0xBF, 0xA2, 0x4B, 0x66, 0x1A, 0xA8, 0x70, 0x8B, 0x4B, 0xC2, 0xA3, 0x51, 0x6C, 0xC7
	.db	0x19, 0xE8, 0x92, 0xD1, 0x24, 0x06, 0x99, 0xD6, 0x85, 0x35, 0x0E, 0xF4, 0x70, 0xA0, 0x6A, 0x10
	.db	0x16, 0xC1, 0xA4, 0x19, 0x08, 0x6C, 0x37, 0x1E, 0x4C, 0x77, 0x48, 0x27, 0xB5, 0xBC, 0xB0, 0x34
	.db	0xB3, 0x0C, 0x1C, 0x39, 0x4A, 0xAA, 0xD8, 0x4E, 0x4F, 0xCA, 0x9C, 0x5B, 0xF3, 0x6F, 0x2E, 0x68
	.db	0xEE, 0x82, 0x8F, 0x74, 0x6F, 0x63, 0xA5, 0x78, 0x14, 0x78, 0xC8, 0x84, 0x08, 0x02, 0xC7, 0x8C
	.db	0xFA, 0xFF, 0xBE, 0x90, 0xEB, 0x6C, 0x50, 0xA4, 0xF7, 0xA3, 0xF9, 0xBE, 0xF2, 0x78, 0x71, 0xC6
