; Libc65's atomic operations for the W65C816, which <atomic> calls (CommonLibraries Cpp14CompliancePlan.txt D1 n): load,
; store, exchange, compare and exchange, and fetch and add, subtract, and, or and xor of 32 and 64 bit objects, and
; all but load and store of 8 and 16 bit ones (<atomic> loads and stores those as they are); and a 32 bit load and store of
; their own, __AtomicLoad32Word and __AtomicStore32Word, which <atomic> uses for a 32 bit object (below).  An interrupt handler sees each done or not started: each holds the interrupts off (php, sei) only while
; it reads and writes the object, and plp puts I back as it was.  They are reentrant: a handler may call them.
;
; Each takes a pointer to its arguments (<atomic>'s __SAtomicArguments), in A (low) and X (high) at its register
; entry (name.ax) and on the stack at its plain one:
;	+0	the object
;	+4	the expected value: compare and exchange stores the value only if the object holds it, else writes the
;		object's value here
;	+8	the value to store, exchange or apply
;	+12	where the object's value before goes (load, exchange and the fetch operations)
; Compare and exchange returns 1 in A if it stored, else 0.  A, X, Y and the flags change; D, the data bank and S
; are kept, and A and X are 16 bits wide on the way in and out.
;
; Every entry puts its operation in Y (the kind in the high byte, the object's bytes in the low) and goes on to
; AtomicOperation, which works a word at a time from the lowest (an 8 bit object a byte), with D at
; the stack:
;	D + 1		the caller's D
;	D + 3		Object, Expected, Value and Result: the arguments' pointers
;	D + 19		Operation
;	D + 21		Arguments: the pointer to them
;	D + 25		the return address

Object		= 3
Expected	= 7
Value		= 11
Result		= 15
Operation	= 19
Arguments	= 21

KindLoad			= 0
KindStore			= 1
KindExchange		= 2
KindCompareExchange	= 3
KindAdd				= 4
KindSub				= 5
KindAnd				= 6
KindOr				= 7
KindXor				= 8

		.section text.Atomic
		.relax
		.global ___AtomicLoad32, ___AtomicLoad32.ax, ___AtomicStore32, ___AtomicStore32.ax, ___AtomicExchange32, ___AtomicExchange32.ax, ___AtomicCompareExchange32, ___AtomicCompareExchange32.ax
		.global ___AtomicFetchAdd32, ___AtomicFetchAdd32.ax, ___AtomicFetchSub32, ___AtomicFetchSub32.ax, ___AtomicFetchAnd32, ___AtomicFetchAnd32.ax, ___AtomicFetchOr32, ___AtomicFetchOr32.ax
		.global ___AtomicFetchXor32, ___AtomicFetchXor32.ax, ___AtomicLoad64, ___AtomicLoad64.ax, ___AtomicStore64, ___AtomicStore64.ax, ___AtomicExchange64, ___AtomicExchange64.ax
		.global ___AtomicCompareExchange64, ___AtomicCompareExchange64.ax, ___AtomicFetchAdd64, ___AtomicFetchAdd64.ax, ___AtomicFetchSub64, ___AtomicFetchSub64.ax, ___AtomicFetchAnd64, ___AtomicFetchAnd64.ax
		.global ___AtomicFetchOr64, ___AtomicFetchOr64.ax, ___AtomicFetchXor64, ___AtomicFetchXor64.ax, ___AtomicCompareExchange8, ___AtomicCompareExchange8.ax, ___AtomicCompareExchange16, ___AtomicCompareExchange16.ax
		.global ___AtomicExchange8, ___AtomicExchange8.ax, ___AtomicFetchAdd8, ___AtomicFetchAdd8.ax, ___AtomicFetchSub8, ___AtomicFetchSub8.ax, ___AtomicFetchAnd8, ___AtomicFetchAnd8.ax, ___AtomicFetchOr8, ___AtomicFetchOr8.ax, ___AtomicFetchXor8, ___AtomicFetchXor8.ax
		.global ___AtomicLoad32Word, ___AtomicLoad32Word.ax, ___AtomicStore32Word, ___AtomicStore32Word.ax
		.global ___AtomicExchange16, ___AtomicExchange16.ax, ___AtomicFetchAdd16, ___AtomicFetchAdd16.ax, ___AtomicFetchSub16, ___AtomicFetchSub16.ax, ___AtomicFetchAnd16, ___AtomicFetchAnd16.ax, ___AtomicFetchOr16, ___AtomicFetchOr16.ax, ___AtomicFetchXor16, ___AtomicFetchXor16.ax

___AtomicLoad32:
		.dfunction "__AtomicLoad32"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicLoad32.ax:
		.dfunction "__AtomicLoad32"
		.width (A, X), 16
		ldy (KindLoad << 8) | 4
		brl AtomicOperation

___AtomicStore32:
		.dfunction "__AtomicStore32"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicStore32.ax:
		.dfunction "__AtomicStore32"
		.width (A, X), 16
		ldy (KindStore << 8) | 4
		brl AtomicOperation

___AtomicExchange32:
		.dfunction "__AtomicExchange32"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicExchange32.ax:
		.dfunction "__AtomicExchange32"
		.width (A, X), 16
		ldy (KindExchange << 8) | 4
		brl AtomicOperation

___AtomicCompareExchange32:
		.dfunction "__AtomicCompareExchange32"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicCompareExchange32.ax:
		.dfunction "__AtomicCompareExchange32"
		.width (A, X), 16
		ldy (KindCompareExchange << 8) | 4
		brl AtomicOperation

___AtomicFetchAdd32:
		.dfunction "__AtomicFetchAdd32"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchAdd32.ax:
		.dfunction "__AtomicFetchAdd32"
		.width (A, X), 16
		ldy (KindAdd << 8) | 4
		brl AtomicOperation

___AtomicFetchSub32:
		.dfunction "__AtomicFetchSub32"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchSub32.ax:
		.dfunction "__AtomicFetchSub32"
		.width (A, X), 16
		ldy (KindSub << 8) | 4
		brl AtomicOperation

___AtomicFetchAnd32:
		.dfunction "__AtomicFetchAnd32"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchAnd32.ax:
		.dfunction "__AtomicFetchAnd32"
		.width (A, X), 16
		ldy (KindAnd << 8) | 4
		brl AtomicOperation

___AtomicFetchOr32:
		.dfunction "__AtomicFetchOr32"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchOr32.ax:
		.dfunction "__AtomicFetchOr32"
		.width (A, X), 16
		ldy (KindOr << 8) | 4
		brl AtomicOperation

___AtomicFetchXor32:
		.dfunction "__AtomicFetchXor32"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchXor32.ax:
		.dfunction "__AtomicFetchXor32"
		.width (A, X), 16
		ldy (KindXor << 8) | 4
		brl AtomicOperation

___AtomicLoad64:
		.dfunction "__AtomicLoad64"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicLoad64.ax:
		.dfunction "__AtomicLoad64"
		.width (A, X), 16
		ldy (KindLoad << 8) | 8
		brl AtomicOperation

___AtomicStore64:
		.dfunction "__AtomicStore64"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicStore64.ax:
		.dfunction "__AtomicStore64"
		.width (A, X), 16
		ldy (KindStore << 8) | 8
		brl AtomicOperation

___AtomicExchange64:
		.dfunction "__AtomicExchange64"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicExchange64.ax:
		.dfunction "__AtomicExchange64"
		.width (A, X), 16
		ldy (KindExchange << 8) | 8
		brl AtomicOperation

___AtomicCompareExchange64:
		.dfunction "__AtomicCompareExchange64"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicCompareExchange64.ax:
		.dfunction "__AtomicCompareExchange64"
		.width (A, X), 16
		ldy (KindCompareExchange << 8) | 8
		brl AtomicOperation

___AtomicFetchAdd64:
		.dfunction "__AtomicFetchAdd64"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchAdd64.ax:
		.dfunction "__AtomicFetchAdd64"
		.width (A, X), 16
		ldy (KindAdd << 8) | 8
		brl AtomicOperation

___AtomicFetchSub64:
		.dfunction "__AtomicFetchSub64"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchSub64.ax:
		.dfunction "__AtomicFetchSub64"
		.width (A, X), 16
		ldy (KindSub << 8) | 8
		brl AtomicOperation

___AtomicFetchAnd64:
		.dfunction "__AtomicFetchAnd64"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchAnd64.ax:
		.dfunction "__AtomicFetchAnd64"
		.width (A, X), 16
		ldy (KindAnd << 8) | 8
		brl AtomicOperation

___AtomicFetchOr64:
		.dfunction "__AtomicFetchOr64"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchOr64.ax:
		.dfunction "__AtomicFetchOr64"
		.width (A, X), 16
		ldy (KindOr << 8) | 8
		brl AtomicOperation

___AtomicFetchXor64:
		.dfunction "__AtomicFetchXor64"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchXor64.ax:
		.dfunction "__AtomicFetchXor64"
		.width (A, X), 16
		ldy (KindXor << 8) | 8
		brl AtomicOperation

___AtomicCompareExchange8:
		.dfunction "__AtomicCompareExchange8"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicCompareExchange8.ax:
		.dfunction "__AtomicCompareExchange8"
		.width (A, X), 16
		ldy (KindCompareExchange << 8) | 1
		brl AtomicOperation

___AtomicCompareExchange16:
		.dfunction "__AtomicCompareExchange16"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicCompareExchange16.ax:
		.dfunction "__AtomicCompareExchange16"
		.width (A, X), 16
		ldy (KindCompareExchange << 8) | 2
		brl AtomicOperation

___AtomicExchange8:
		.dfunction "__AtomicExchange8"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicExchange8.ax:
		.dfunction "__AtomicExchange8"
		.width (A, X), 16
		ldy (KindExchange << 8) | 1
		brl AtomicOperation

___AtomicFetchAdd8:
		.dfunction "__AtomicFetchAdd8"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchAdd8.ax:
		.dfunction "__AtomicFetchAdd8"
		.width (A, X), 16
		ldy (KindAdd << 8) | 1
		brl AtomicOperation

___AtomicFetchSub8:
		.dfunction "__AtomicFetchSub8"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchSub8.ax:
		.dfunction "__AtomicFetchSub8"
		.width (A, X), 16
		ldy (KindSub << 8) | 1
		brl AtomicOperation

___AtomicFetchAnd8:
		.dfunction "__AtomicFetchAnd8"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchAnd8.ax:
		.dfunction "__AtomicFetchAnd8"
		.width (A, X), 16
		ldy (KindAnd << 8) | 1
		brl AtomicOperation

___AtomicFetchOr8:
		.dfunction "__AtomicFetchOr8"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchOr8.ax:
		.dfunction "__AtomicFetchOr8"
		.width (A, X), 16
		ldy (KindOr << 8) | 1
		brl AtomicOperation

___AtomicFetchXor8:
		.dfunction "__AtomicFetchXor8"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchXor8.ax:
		.dfunction "__AtomicFetchXor8"
		.width (A, X), 16
		ldy (KindXor << 8) | 1
		brl AtomicOperation

___AtomicExchange16:
		.dfunction "__AtomicExchange16"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicExchange16.ax:
		.dfunction "__AtomicExchange16"
		.width (A, X), 16
		ldy (KindExchange << 8) | 2
		brl AtomicOperation

___AtomicFetchAdd16:
		.dfunction "__AtomicFetchAdd16"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchAdd16.ax:
		.dfunction "__AtomicFetchAdd16"
		.width (A, X), 16
		ldy (KindAdd << 8) | 2
		brl AtomicOperation

___AtomicFetchSub16:
		.dfunction "__AtomicFetchSub16"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchSub16.ax:
		.dfunction "__AtomicFetchSub16"
		.width (A, X), 16
		ldy (KindSub << 8) | 2
		brl AtomicOperation

___AtomicFetchAnd16:
		.dfunction "__AtomicFetchAnd16"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchAnd16.ax:
		.dfunction "__AtomicFetchAnd16"
		.width (A, X), 16
		ldy (KindAnd << 8) | 2
		brl AtomicOperation

___AtomicFetchOr16:
		.dfunction "__AtomicFetchOr16"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchOr16.ax:
		.dfunction "__AtomicFetchOr16"
		.width (A, X), 16
		ldy (KindOr << 8) | 2
		brl AtomicOperation

___AtomicFetchXor16:
		.dfunction "__AtomicFetchXor16"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicFetchXor16.ax:
		.dfunction "__AtomicFetchXor16"
		.width (A, X), 16
		ldy (KindXor << 8) | 2
		brl AtomicOperation

; uint32_t __AtomicLoad32Word(const volatile void* pv) and void __AtomicStore32Word(volatile void* pv, uint32_t ui):
; a 32 bit object read or written whole, its two words with the interrupts held off between them (php, sei) and put
; back as they were (plp) (Kernal/ThreadsPlan.txt Q18).  A pointer's and an int32's load and store, which a program
; with threads does at every Ptr it follows: without the arguments' block and its copy, a few tens of cycles, not
; hundreds.  The object is in A (low) and X (high) at the register entries, the value stored on the stack, and the
; value loaded comes back in A and X; the plain entries take them all on the stack.  Y and the flags change; D, the data
; bank and S are kept.  With D at the stack:
;	D + 1		the caller's D
;	D + 3		the object
;	D + 7		the return address
;	D + 10		the value stored (D + 14 at the plain entry)
___AtomicLoad32Word:
		.dfunction "__AtomicLoad32Word"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
___AtomicLoad32Word.ax:
		.dfunction "__AtomicLoad32Word"
		.width (A, X), 16
		phx
		pha
		phd
		tsc
		tcd
		ldy 2
		php
		sei
		lda [[D + 3]:24 + Y]
		tax
		lda [[D + 3]:24]
		plp
		.width (A, X), 16
		pld
		ply
		ply
		rtl

___AtomicStore32Word:
		.dfunction "__AtomicStore32Word"
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
		phx
		pha
		ldx 4
		bra AtomicStoreWord
___AtomicStore32Word.ax:
		.dfunction "__AtomicStore32Word"
		.width (A, X), 16
		phx
		pha
		ldx 0
AtomicStoreWord:
		phd
		tsc
		tcd
		ldy 2
		php
		sei
		lda [D + 12 + X]
		sta [[D + 3]:24 + Y]
		lda [D + 10 + X]
		sta [[D + 3]:24]
		plp
		.width (A, X), 16
		pld
		ply
		ply
		rtl

; The operation Y names, on the arguments A and X point to.  The arguments' pointers are copied to the frame, then
; X counts the object's words.
AtomicOperation:
		.width (A, X), 16
		phx
		pha
		phy
		tsc
		sec
		sbc 16
		tcs
		phd
		tsc
		tcd
		ldy 0
AtomicCopyArguments:
		lda [[D + Arguments]:24 + Y]
		tyx
		sta [D + Object + X]
		iny
		iny
		cpy 16
		bne AtomicCopyArguments
		lda [D + Operation]
		and 0xFF
		lsr A
		tax
		lda [D + Operation + 1]
		and 0xFF
		ldy 0
		php
		sei
		cpx 0
		beq AtomicByte
		cmp KindLoad
		beq AtomicLoad
		cmp KindStore
		beq AtomicStore
		cmp KindExchange
		beq AtomicExchange
		cmp KindCompareExchange
		beq AtomicCompareExchange
		cmp KindAdd
		beq AtomicAdd
		cmp KindSub
		beq AtomicSub
		cmp KindAnd
		beq AtomicAnd
		cmp KindOr
		beq AtomicOr
		bra AtomicXor

; The interrupts as they were, the frame and the arguments off the stack, and the result (A) back.
AtomicDone:
		plp
		.width (A, X), 16
		tay
		pld
		tsc
		clc
		adc 22
		tcs
		tya
		rtl

AtomicLoad:
		lda [[D + Object]:24 + Y]
		sta [[D + Result]:24 + Y]
		iny
		iny
		dex
		bne AtomicLoad
		bra AtomicDone

AtomicStore:
		lda [[D + Value]:24 + Y]
		sta [[D + Object]:24 + Y]
		iny
		iny
		dex
		bne AtomicStore
		bra AtomicDone

AtomicExchange:
		lda [[D + Object]:24 + Y]
		sta [[D + Result]:24 + Y]
		lda [[D + Value]:24 + Y]
		sta [[D + Object]:24 + Y]
		iny
		iny
		dex
		bne AtomicExchange
		bra AtomicDone

; The fetch operations: iny and dex leave the carry from one word to the next.
AtomicAdd:
		clc
AtomicAddWord:
		lda [[D + Object]:24 + Y]
		sta [[D + Result]:24 + Y]
		adc [[D + Value]:24 + Y]
		sta [[D + Object]:24 + Y]
		iny
		iny
		dex
		bne AtomicAddWord
		bra AtomicDone

AtomicSub:
		sec
AtomicSubWord:
		lda [[D + Object]:24 + Y]
		sta [[D + Result]:24 + Y]
		sbc [[D + Value]:24 + Y]
		sta [[D + Object]:24 + Y]
		iny
		iny
		dex
		bne AtomicSubWord
		bra AtomicDone

AtomicAnd:
		lda [[D + Object]:24 + Y]
		sta [[D + Result]:24 + Y]
		and [[D + Value]:24 + Y]
		sta [[D + Object]:24 + Y]
		iny
		iny
		dex
		bne AtomicAnd
		bra AtomicDone

AtomicOr:
		lda [[D + Object]:24 + Y]
		sta [[D + Result]:24 + Y]
		ora [[D + Value]:24 + Y]
		sta [[D + Object]:24 + Y]
		iny
		iny
		dex
		bne AtomicOr
		bra AtomicDone

AtomicXor:
		lda [[D + Object]:24 + Y]
		sta [[D + Result]:24 + Y]
		eor [[D + Value]:24 + Y]
		sta [[D + Object]:24 + Y]
		iny
		iny
		dex
		bne AtomicXor
		bra AtomicDone

; Compare and exchange: the object's words against the expected ones, then the value's to the object (1), or at the
; first that differs the object's to the expected (0).
AtomicCompareExchange:
AtomicCompareWord:
		lda [[D + Object]:24 + Y]
		cmp [[D + Expected]:24 + Y]
		bne AtomicCompareDiffers
		iny
		iny
		dex
		bne AtomicCompareWord
		jsr AtomicWords
AtomicCompareStore:
		lda [[D + Value]:24 + Y]
		sta [[D + Object]:24 + Y]
		iny
		iny
		dex
		bne AtomicCompareStore
		lda 1
		bra AtomicDone
AtomicCompareDiffers:
		jsr AtomicWords
AtomicCompareCopy:
		lda [[D + Object]:24 + Y]
		sta [[D + Expected]:24 + Y]
		iny
		iny
		dex
		bne AtomicCompareCopy
		lda 0
		bra AtomicDone
AtomicCompareExchangeByte:
		sep m
		lda [[D + Object]:24]
		cmp [[D + Expected]:24]
		bne AtomicCompareByteDiffers
		lda [[D + Value]:24]
		sta [[D + Object]:24]
		rep m
		lda 1
		bra AtomicDone
AtomicCompareByteDiffers:
		.width A, 8
		sta [[D + Expected]:24]
		rep m
		lda 0
		bra AtomicDone

; An 8 bit object's operation (A its kind), a byte: the object's value to the result, then the value, or the object
; with the value, to the object.  Compare and exchange has its own.
AtomicByte:
		.width (A, X), 16
		cmp KindCompareExchange
		beq AtomicCompareExchangeByte
		tax
		sep m
		.width A, 8
		lda [[D + Object]:24]
		sta [[D + Result]:24]
		cpx KindExchange
		beq AtomicByteExchange
		cpx KindAdd
		beq AtomicByteAdd
		cpx KindSub
		beq AtomicByteSub
		cpx KindAnd
		beq AtomicByteAnd
		cpx KindOr
		beq AtomicByteOr
		eor [[D + Value]:24]
		bra AtomicByteStore
AtomicByteExchange:
		.width A, 8
		lda [[D + Value]:24]
		bra AtomicByteStore
AtomicByteAdd:
		.width A, 8
		clc
		adc [[D + Value]:24]
		bra AtomicByteStore
AtomicByteSub:
		.width A, 8
		sec
		sbc [[D + Value]:24]
		bra AtomicByteStore
AtomicByteAnd:
		.width A, 8
		and [[D + Value]:24]
		bra AtomicByteStore
AtomicByteOr:
		.width A, 8
		ora [[D + Value]:24]
AtomicByteStore:
		.width A, 8
		sta [[D + Object]:24]
		rep m
		.width A, 16
		bra AtomicDone

; X the object's words and Y 0 again.
AtomicWords:
		.width (A, X), 16
		lda [D + Operation]
		and 0xFF
		lsr A
		tax
		ldy 0
		rts
