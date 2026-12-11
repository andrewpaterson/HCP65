; The HCP65 kernal's system call for stdlib.cpp's heap (W65C816 only): COP 13 with A the address of the call's block
; pointer on the stack, as UserLib's UserCalls.asm has it (Libc65 doesn't use UserLib).  The heap calls it only when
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


; host.cpp's files under the kernal: COP 16, the kernal's file call (UserLib's KernalFileCall).  Its system calls (delete,
; make and list a directory) go through __HeapSystemCall.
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


; time.cpp's time and zone under the kernal: COP 18, the kernal's program call (UserLib's KernalProgramCall).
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
