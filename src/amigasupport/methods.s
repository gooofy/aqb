/*
 * methods.s - ASUP_CallHookA(), ASUP_DoMethod(), ASUP_DoMethodA()
 *
 * From hooks.s and methods.s in src/alib of lxa.
 *
 * Copyright (C) 2027 by G. Bartsch. Licensed under the MIT License.
 *
 * A hook gets itself in A0, the object in A2 and the message in A1.  A class
 * begins with the hook that is its dispatcher.
 */
	.set	h_Entry, 8
	.set	o_Class, -4		/* of a pointer to an object */

	.text
	.even
	.globl	_ASUP_CallHookA
	.globl	_ASUP_DoMethod
	.globl	_ASUP_DoMethodA

/* ULONG ASUP_CallHookA(struct Hook *, Object *, APTR message) */
_ASUP_CallHookA:
	move.l	4(sp),a0
	move.l	8(sp),d0
	move.l	12(sp),a1
	bra.s	call

/* ULONG ASUP_DoMethod(Object *, ULONG method, ...): a message on the stack */
_ASUP_DoMethod:
	lea	8(sp),a1
	bra.s	method
/* ULONG ASUP_DoMethodA(Object *, Msg) */
_ASUP_DoMethodA:
	move.l	8(sp),a1
method:
	move.l	4(sp),d0
	beq.s	nothing			/* no object: the result is 0 */
	move.l	d0,a0
	move.l	o_Class(a0),d1
	beq.s	no_class
	move.l	d1,a0

/* hook A0, object D0, message A1 */
call:
	move.l	a2,-(sp)
	move.l	d0,a2
	bsr.s	enter
	move.l	(sp)+,a2
	rts
enter:
	move.l	h_Entry(a0),-(sp)
nothing:
	rts
no_class:
	moveq	#0,d0
	rts
