; Arithmetic modulo p = 2^256 - 2^224 + 2^192 + 2^96 - 1, the prime of the curve P-256, for p256.c.
;
; Numbers have 32 bytes, lowest first, and may be anything below 2^256: only p256.c's reduce() brings them below p. The
; two that are worked on, and what a multiplication leaves out of its result, lie at the top of the internal memory. That
; is the free end of the stack: no interrupts are on, and p256.c calls these with the stack far below 0xA0.
; This is in common code because it runs from RAM there; the flash may be slower.
	.module field
	.globl _field_a, _field_b, _field_multiply, _field_add, _field_subtract, _field_out
	.area CSEG (CODE)

A = 0xA0
B = 0xC0
M = 0xE0

; void field_a(const __xdata uint8_t *number), and the same for the second operand
_field_b:
	mov	r0,#B
	sjmp	load
_field_a:
	mov	r0,#A
load:	mov	r3,#32
1$:	movx	a,@dptr
	mov	@r0,a
	inc	dptr
	inc	r0
	djnz	r3,1$
	ret

; void field_out(__xdata uint8_t *number): the result
_field_out:
	mov	r0,#A
	mov	r3,#32
1$:	mov	a,@r0
	movx	@dptr,a
	inc	dptr
	inc	r0
	djnz	r3,1$
	ret

; void field_add(void): A + B
_field_add:
	mov	r0,#A
	mov	r1,#B
	mov	r3,#32
	clr	c
1$:	mov	a,@r0
	addc	a,@r1
	mov	@r0,a
	inc	r0
	inc	r1
	djnz	r3,1$
; A has lost 2^256 when the carry is set, so 2^256 - p goes back in, until nothing is lost
wrap:	jnc	2$
	mov	dptr,#beyond
	mov	r0,#A
	mov	r3,#32
	clr	c
1$:	clr	a
	movc	a,@a+dptr
	addc	a,@r0
	mov	@r0,a
	inc	dptr
	inc	r0
	djnz	r3,1$
	ljmp	wrap
2$:	ret

; void field_subtract(void): A - B
_field_subtract:
	mov	r0,#A
	mov	r1,#B
	mov	r3,#32
	clr	c
1$:	mov	a,@r0
	subb	a,@r1
	mov	@r0,a
	inc	r0
	inc	r1
	djnz	r3,1$
2$:	jnc	4$
	mov	dptr,#beyond
	mov	r0,#A
	mov	r3,#32
	clr	c
3$:	clr	a
	movc	a,@a+dptr
	mov	b,a
	mov	a,@r0
	subb	a,b
	mov	@r0,a
	inc	dptr
	inc	r0
	djnz	r3,3$
	sjmp	2$
4$:	ret

beyond:	.db	1,0,0,0, 0,0,0,0, 0,0,0,0, 255,255,255,255, 255,255,255,255, 255,255,255,255, 254,255,255,255, 0,0,0,0

; void field_multiply(void): A * B / 2^256, after Montgomery. The product is summed up column by column in r7:r6:r5. What
; is left in the lowest byte of columns 0 to 31 is made zero by adding that many times p. As p ends in 0xFF, that byte is
; itself how many times, and of p's few powers of two the lowest one takes it away; the others go into later columns.
_field_multiply:
	clr	a
	mov	r2,a			; the column
	mov	r5,a
	mov	r6,a
	mov	r7,a
column:	mov	a,r2
	jb	acc.5,1$
	mov	r0,#A
	add	a,#B
	mov	r1,a
	mov	a,r2
	inc	a
	sjmp	2$
1$:	add	a,#A - 31
	mov	r0,a
	mov	r1,#B + 31
	mov	a,#63
	clr	c
	subb	a,r2
	jz	5$
2$:	mov	r3,a
3$:	mov	a,@r1
	mov	b,@r0
	mul	ab
	add	a,r5
	mov	r5,a
	mov	a,b
	addc	a,r6
	mov	r6,a
	jnc	4$
	inc	r7
4$:	inc	r0
	dec	r1
	djnz	r3,3$
5$:	mov	a,r2
	add	a,#-12
	lcall	plus
	mov	a,r2
	add	a,#-24
	lcall	plus
	mov	a,r2
	add	a,#-32
	lcall	plus
	mov	a,r2
	add	a,#-28
	mov	r0,a
	anl	a,#0xE0
	jnz	6$
	mov	a,r0
	add	a,#M
	mov	r0,a
	clr	c
	mov	a,r5
	subb	a,@r0
	mov	r5,a
	mov	a,r6
	subb	a,#0
	mov	r6,a
	mov	a,r7
	subb	a,#0
	mov	r7,a
6$:	mov	a,r2
	anl	a,#31
	add	a,#M
	mov	r0,a
	mov	a,r5
	mov	@r0,a
	mov	a,r6
	mov	r5,a
	mov	a,r7
	mov	r6,a
	rlc	a			; it can be negative for a while
	clr	a
	subb	a,#0
	mov	r7,a
	inc	r2
	cjne	r2,#64,column
	mov	r0,#M
	mov	r1,#A
	mov	r3,#32
7$:	mov	a,@r0
	mov	@r1,a
	inc	r0
	inc	r1
	djnz	r3,7$
	mov	a,r5
	rrc	a
	ljmp	wrap

plus:	mov	r0,a			; is it one of the 32?
	anl	a,#0xE0
	jnz	1$
	mov	a,r0
	add	a,#M
	mov	r0,a
	mov	a,r5
	add	a,@r0
	mov	r5,a
	clr	a
	addc	a,r6
	mov	r6,a
	clr	a
	addc	a,r7
	mov	r7,a
1$:	ret
