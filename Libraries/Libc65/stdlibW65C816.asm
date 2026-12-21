; The HCP65 kernal's system call for stdlib.cpp's heap (W65C816 only): COP 13 with A the address of the call's block
; pointer on the stack, as HCP65/User's UserCalls.asm has it (Libc65 doesn't use HCP65/User).  The heap calls it only when
; the kernal's heap block says it is there, to map and unmap the heap's banks.  The kernal's device call, COP 12, is
; stdio.cpp's, for the kernal's console, the same way.
;
; The compiler passes extern "C" arguments in registers too (CppCompilerLib/W65C816.txt): the register entry pushes
; the pointer's words and calls the stack entry, then pops them (ply keeps the result in A).  Both are described for a
; debugger (.dfunction), as UserCalls.asm's are.

		.section text.__HeapSystemCall
		.global ___HeapSystemCall.ax
___HeapSystemCall.ax:
		.dfunction "__HeapSystemCall"
		.width (A, X), 16
		phx
		pha
		jsl ___HeapSystemCall
		ply
		ply
		rtl

		.global ___HeapSystemCall
___HeapSystemCall:
		.dfunction "__HeapSystemCall"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 13
		rtl


		.section text.__StdioDeviceCall
		.global ___StdioDeviceCall.ax
___StdioDeviceCall.ax:
		.dfunction "__StdioDeviceCall"
		.width (A, X), 16
		phx
		pha
		jsl ___StdioDeviceCall
		ply
		ply
		rtl

		.global ___StdioDeviceCall
___StdioDeviceCall:
		.dfunction "__StdioDeviceCall"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 12
		rtl


; host.cpp's files under the kernal: COP 16, the kernal's file call (HCP65/User's KernalFileCall).  Its system calls
; (delete, make and list a directory) go through __HeapSystemCall.
		.section text.__HostFileCall
		.global ___HostFileCall.ax
___HostFileCall.ax:
		.dfunction "__HostFileCall"
		.width (A, X), 16
		phx
		pha
		jsl ___HostFileCall
		ply
		ply
		rtl

		.global ___HostFileCall
___HostFileCall:
		.dfunction "__HostFileCall"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 16
		rtl


; BaseLib's BREAK() under the kernal (stdlib.cpp's __Break): COP 15 tells a debugger the COP's address, then ends the
; program with exit code -1, or with its argument 1 and no debugger watching returns and the program goes on.
		.section text.__KernalBreak
		.global ___KernalBreak.a
___KernalBreak.a:
		.dfunction "__KernalBreak"
		.width (A, X), 16
		pha
		jsl ___KernalBreak
		ply
		rtl

		.global ___KernalBreak
___KernalBreak:
		.dfunction "__KernalBreak"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 15
		rtl


; time.cpp's time and zone under the kernal: COP 18, the kernal's program call (HCP65/User's KernalProgramCall).
		.section text.__TimeProgramCall
		.global ___TimeProgramCall.ax
___TimeProgramCall.ax:
		.dfunction "__TimeProgramCall"
		.width (A, X), 16
		phx
		pha
		jsl ___TimeProgramCall
		ply
		ply
		rtl

		.global ___TimeProgramCall
___TimeProgramCall:
		.dfunction "__TimeProgramCall"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 18
		rtl


; __Libc65Lock and __Libc65Unlock: Libc65's locks in a program with threads (libc65lock.h, Kernal/ThreadsPlan.txt T7),
; each given an SLibc65Lock: its word (0 free, 1 held, 2 held and waited for), its depth, then the __ThreadDelta of
; the thread holding it, which is each thread's own.  The lock is read and written with I set, which the kernal
; doesn't switch threads in (T5); plp puts back the caller's widths, 16 bits.  Each returns with the carry clear, as
; compiled code does in a program with exceptions (a set carry is an exception leaving).
;	__Libc65Lock: a free lock is taken (depth 1); one this thread holds is taken again (the depth one more); one
;	another holds is marked 2 and the thread waits on its word (the kernal's wait on an address, COP 21, for 2) until
;	woken, then takes it as 2, as others may still wait.
;	__Libc65Unlock: the depth one less; at 0 the lock is free, and a thread waiting on it is woken (COP 22).
		.section text.__Libc65Lock
		.weak __ThreadDelta
		.global ___Libc65Lock.ax
___Libc65Lock.ax:
		.dfunction "__Libc65Lock"
		.width (A, X), 16
		phx
		pha
		jsl ___Libc65Lock
		ply
		ply
		rtl

		.global ___Libc65Lock
___Libc65Lock:
		.dfunction "__Libc65Lock"
		.width (A, X), 16
		phd
		tsc
		tcd
		php
		sei
		ldy 0
		lda [[D + 6]:24 + Y]
		bne ___Libc65Lock_Held
		lda 1
___Libc65Lock_Take:
		sta [[D + 6]:24 + Y]
		ldy 4
		lda [__ThreadDelta + 0]:24
		sta [[D + 6]:24 + Y]
		ldy 6
		lda [__ThreadDelta + 2]:24
		sta [[D + 6]:24 + Y]
		ldy 2
		lda 1
		sta [[D + 6]:24 + Y]
		plp
		.width (A, X), 16
		pld
		clc
		rtl
___Libc65Lock_Held:
		ldy 4
		lda [__ThreadDelta + 0]:24
		cmp [[D + 6]:24 + Y]
		bne ___Libc65Lock_Wait
		ldy 6
		lda [__ThreadDelta + 2]:24
		cmp [[D + 6]:24 + Y]
		bne ___Libc65Lock_Wait
		ldy 2
		lda [[D + 6]:24 + Y]
		inc A
		sta [[D + 6]:24 + Y]
		plp
		.width (A, X), 16
		pld
		clc
		rtl
___Libc65Lock_Wait:
		ldy 0
		lda 2
		sta [[D + 6]:24 + Y]
		plp
		.width (A, X), 16
		pea 0xFFFF
		pea 0xFFFF
		pea 2
		lda [D + 8]
		pha
		lda [D + 6]
		pha
		tsc
		inc A
		cop 21
		ply
		ply
		ply
		ply
		ply
		php
		sei
		ldy 0
		lda [[D + 6]:24 + Y]
		bne ___Libc65Lock_Wait
		lda 2
		bra ___Libc65Lock_Take

		.section text.__Libc65Unlock
		.global ___Libc65Unlock.ax
___Libc65Unlock.ax:
		.dfunction "__Libc65Unlock"
		.width (A, X), 16
		phx
		pha
		jsl ___Libc65Unlock
		ply
		ply
		rtl

		.global ___Libc65Unlock
___Libc65Unlock:
		.dfunction "__Libc65Unlock"
		.width (A, X), 16
		phd
		tsc
		tcd
		php
		sei
		ldy 2
		lda [[D + 6]:24 + Y]
		dec A
		sta [[D + 6]:24 + Y]
		bne ___Libc65Unlock_Held
		ldy 0
		lda [[D + 6]:24 + Y]
		tax
		lda 0
		sta [[D + 6]:24 + Y]
		plp
		.width (A, X), 16
		cpx 2
		bne ___Libc65Unlock_Done
		pea 1
		lda [D + 8]
		pha
		lda [D + 6]
		pha
		tsc
		inc A
		cop 22
		ply
		ply
		ply
___Libc65Unlock_Done:
		pld
		clc
		rtl
___Libc65Unlock_Held:
		plp
		.width (A, X), 16
		pld
		clc
		rtl


; __PushExitNode: atexit's node pushed on the program's exit list in a program with threads (stdlib.cpp), by the
; runtime's R_PushExitNode, as the compiled code pushes a shared static local's.
		.section text.__PushExitNode
		.global ___PushExitNode.ax
___PushExitNode.ax:
		.dfunction "__PushExitNode"
		.width (A, X), 16
		phx
		pha
		jsl R_PushExitNode
		ply
		ply
		rtl
