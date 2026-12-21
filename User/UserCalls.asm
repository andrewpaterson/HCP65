; Kernal calls for programs (see HCP65User.h): COP n with A the address of the call's arguments on the stack (in bank 0,
; where the caller pushed them: the first at S + 4 after the jsl).  The kernal reads them through the process's remap
; page and returns a result in A, or A (low) and X (high).  COP 0 is exit (UserStart.asm).
;
; The compiler passes extern "C" arguments in registers too (CppCompilerLib/W65C816.txt): a call with arguments goes to
; the label with its register suffix.  Those entries push the register words again, and copy the caller's pushed
; words below them, so the stack holds every argument in order; then they call the stack entry and pop what they
; pushed (ply keeps the result in A and X).  The caller removes its own pushed words.  Each entry is described for a
; debugger (.dfunction), so a stack walked from the kernal's call goes on into the program.

		.section text.KernalPutValue
		.global _KernalPutValue.a
_KernalPutValue.a:
		.dfunction "KernalPutValue"
		.width (A, X), 16
		pha
		jsl _KernalPutValue
		ply
		rtl

		.global _KernalPutValue
_KernalPutValue:
		.dfunction "KernalPutValue"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 1
		rtl

		.section text.KernalExecute
		.global _KernalExecute.ax
_KernalExecute.ax:
		.dfunction "KernalExecute"
		.width (A, X), 16
		pha
		lda [S + 12]
		pha
		lda [S + 12]
		pha
		lda [S + 12]
		pha
		lda [S + 12]
		pha
		phx
		lda [S + 11]
		pha
		jsl _KernalExecute
		ply
		ply
		ply
		ply
		ply
		ply
		ply
		rtl

		.global _KernalExecute
_KernalExecute:
		.dfunction "KernalExecute"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 2
		rtl

		.section text.KernalFileSize
		.global _KernalFileSize.ax
_KernalFileSize.ax:
		.dfunction "KernalFileSize"
		.width (A, X), 16
		phx
		pha
		jsl _KernalFileSize
		ply
		ply
		rtl

		.global _KernalFileSize
_KernalFileSize:
		.dfunction "KernalFileSize"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 4
		rtl

		.section text.KernalFileLoad
		.global _KernalFileLoad.ax
_KernalFileLoad.ax:
		.dfunction "KernalFileLoad"
		.width (A, X), 16
		pha
		lda [S + 12]
		pha
		lda [S + 12]
		pha
		lda [S + 12]
		pha
		lda [S + 12]
		pha
		phx
		lda [S + 11]
		pha
		jsl _KernalFileLoad
		ply
		ply
		ply
		ply
		ply
		ply
		ply
		rtl

		.global _KernalFileLoad
_KernalFileLoad:
		.dfunction "KernalFileLoad"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 5
		rtl

		.section text.KernalFileRead
		.global _KernalFileRead.ax
_KernalFileRead.ax:
		.dfunction "KernalFileRead"
		.width (A, X), 16
		pha
		lda [S + 16]
		pha
		lda [S + 16]
		pha
		lda [S + 16]
		pha
		lda [S + 16]
		pha
		lda [S + 16]
		pha
		lda [S + 16]
		pha
		phx
		lda [S + 15]
		pha
		jsl _KernalFileRead
		ply
		ply
		ply
		ply
		ply
		ply
		ply
		ply
		ply
		rtl

		.global _KernalFileRead
_KernalFileRead:
		.dfunction "KernalFileRead"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 11
		rtl

		.section text.KernalDeviceCall
		.global _KernalDeviceCall.ax
_KernalDeviceCall.ax:
		.dfunction "KernalDeviceCall"
		.width (A, X), 16
		phx
		pha
		jsl _KernalDeviceCall
		ply
		ply
		rtl

		.global _KernalDeviceCall
_KernalDeviceCall:
		.dfunction "KernalDeviceCall"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 12
		rtl

		.section text.KernalSystemCall
		.global _KernalSystemCall.ax
_KernalSystemCall.ax:
		.dfunction "KernalSystemCall"
		.width (A, X), 16
		phx
		pha
		jsl _KernalSystemCall
		ply
		ply
		rtl

		.global _KernalSystemCall
_KernalSystemCall:
		.dfunction "KernalSystemCall"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 13
		rtl

		.section text.KernalProgramCall
		.global _KernalProgramCall.ax
_KernalProgramCall.ax:
		.dfunction "KernalProgramCall"
		.width (A, X), 16
		phx
		pha
		jsl _KernalProgramCall
		ply
		ply
		rtl

		.global _KernalProgramCall
_KernalProgramCall:
		.dfunction "KernalProgramCall"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 18
		rtl

		.section text.KernalThreadCall
		.global _KernalThreadCall.ax
_KernalThreadCall.ax:
		.dfunction "KernalThreadCall"
		.width (A, X), 16
		phx
		pha
		jsl _KernalThreadCall
		ply
		ply
		rtl

		.global _KernalThreadCall
_KernalThreadCall:
		.dfunction "KernalThreadCall"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 19
		rtl

		.section text.KernalYield
		.global _KernalYield
_KernalYield:
		.dfunction "KernalYield"
		.width (A, X), 16
		cop 20
		rtl

		.section text.KernalWaitOnAddress
		.global _KernalWaitOnAddress.axy
_KernalWaitOnAddress.axy:
		.dfunction "KernalWaitOnAddress"
		.width (A, X), 16
		pha
		lda [S + 8]
		pha
		lda [S + 8]
		pha
		phy
		phx
		lda [S + 9]
		pha
		jsl _KernalWaitOnAddress
		ply
		ply
		ply
		ply
		ply
		ply
		rtl

		.global _KernalWaitOnAddress
_KernalWaitOnAddress:
		.dfunction "KernalWaitOnAddress"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 21
		rtl

		.section text.KernalWakeAddress
		.global _KernalWakeAddress.axy
_KernalWakeAddress.axy:
		.dfunction "KernalWakeAddress"
		.width (A, X), 16
		phy
		phx
		pha
		jsl _KernalWakeAddress
		ply
		ply
		ply
		rtl

		.global _KernalWakeAddress
_KernalWakeAddress:
		.dfunction "KernalWakeAddress"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 22
		rtl

		; Where a thread starts (HCP65User.h's KernalStartThread), from the kernal's RTI (Kernal/KernalProcess.cpp's
		; KernalThreadState) in user mode, with 8 bit registers and S just below the thread's entry and its argument at
		; the top of its stack.  D goes there (each function keeps its caller's D), then the entry is called with the
		; argument pushed, as a function pointer takes it, and the thread ends with the entry's result (A low, X high).
		; First its thread_local objects are made (UserThreadBegin: the tinit table); the thread's exit list destroys them
		; as it ends (UserThreads.cpp's KernalEndThread).
		.section text.UserThreadStart
		.global _UserThreadStart
_UserThreadStart:
		.dfunction "UserThreadStart"
		.width (A, X), 8
		rep (m, x)
		.width (A, X), 16
		tsc
		tcd
		phk
		plb
		jsl _UserThreadBegin
		.width (A, X), 16
		lda [D + 7]
		pha
		lda [D + 5]
		pha
		phk
		per UserThreadReturn - 1
		sep m
		.width A, 8
		lda [D + 3]
		pha
		rep m
		.width A, 16
		lda [D + 1]
		dec A
		pha
		rtl
		.dend
		; The entry returns here, past the records: a debugger's walk of the thread's stack ends with the entry, as
		; main's does with UserStart's code ("[External Code]"), not in the entry and argument below it.
UserThreadReturn:
		.width (A, X), 16
		ply
		ply
		jsl _KernalEndThread.ax
UserThreadEnded:
		bra UserThreadEnded

		.section text.KernalFileCall
		.global _KernalFileCall.ax
_KernalFileCall.ax:
		.dfunction "KernalFileCall"
		.width (A, X), 16
		phx
		pha
		jsl _KernalFileCall
		ply
		ply
		rtl

		.global _KernalFileCall
_KernalFileCall:
		.dfunction "KernalFileCall"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 16
		rtl

		.section text.KernalScreenCall
		.global _KernalScreenCall.ax
_KernalScreenCall.ax:
		.dfunction "KernalScreenCall"
		.width (A, X), 16
		phx
		pha
		jsl _KernalScreenCall
		ply
		ply
		rtl

		.global _KernalScreenCall
_KernalScreenCall:
		.dfunction "KernalScreenCall"
		.width (A, X), 16
		tsc
		clc
		adc 4
		cop 14
		rtl
