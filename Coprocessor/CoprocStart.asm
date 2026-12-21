; The start up of a coprocessor program (an HCP65 Coprocessor Board W65C816's: CAsm65Coprocessor), and what it calls
; when it has something for the main processor.  Modelled on HCP65/User's UserStart.asm, with no kernal under it.  Reset
; comes here from CoprocResetStub (CoprocVectors.asm) in emulation mode.  CoprocStart goes native and 16 bit, sets the
; stack below COPROC_STACK_TOP and the direct page at COPROC_DIRECT_PAGE in bank 0, clears bss, gives Libc65's heap (if
; malloc is linked) the memory from the program's end to COPROC_HEAP_END (or the maths tables, CoprocMathTables.asm),
; calls the init table's routines, marks the header started, tells the main processor it is ready (CoprocDone) and
; calls main, which runs the program's job loop.  The host writes the first job after that touch, not before the start:
; start up clears bss and runs initialisers, and this compiler initialises a struct with an initialiser at run time, so
; a job written before would be lost.  If main returns (or exit or _Exit is called) the exit lists and the fini table
; run as a program's do, the header says it exited with main's result, a job the host set busy fails
; (COPROCESSOR_JOB_EXITED), the main processor is told (CoprocDone) and the coprocessor stops.  Code and data are
; linked from bank 1; bank 0 is the stack, the direct page, and the vectors and header at $00:FF00 up; bank $0F is left
; out of the heap, so nothing there touches COPROC_TOUCH ($0F:FFFF) by chance.

COPROC_STACK_TOP	= 0xEFFF
COPROC_DIRECT_PAGE	= 0x0100
COPROC_HEAP_END		= 0x0F0000
COPROC_TOUCH		= 0x0FFFFF
COPROC_HEADER		= 0x00FFC0
COPROC_STATE		= COPROC_HEADER + 10
COPROC_CODE			= COPROC_HEADER + 12

COPROC_JOB			= COPROC_HEADER + 4

COPROC_STARTED		= 1
COPROC_EXITED		= 2
COPROC_TRAPPED		= 3

COPROC_JOB_STATUS	= 14		; SCoprocJobHeader (HCP65CoprocessorBoard.h).
COPROC_JOB_ERROR	= 16
COPROC_JOB_BUSY		= 1
COPROC_JOB_FAILED	= 3
COPROC_JOB_EXITED	= 0xFFFE
COPROC_JOB_TRAPPED	= 0xFFFF


		.section text, keep
		.global CoprocStart
CoprocStart:
		.width (A, X), 8
		sei
		cld
		clc
		xce
		rep (m, x)
		.width (A, X), 16
		lda COPROC_STACK_TOP
		tcs
		lda COPROC_DIRECT_PAGE
		tcd
		phk
		plb
		; bss isn't in the program, nor tdata, which follows it: __bss_start to __tdata_end.  Up to 64KB is cleared a word at
		; a time, more a byte at a time (UserStart.asm's).
		lda __tdata_end & 0xFFFF
		sec
		sbc __bss_start & 0xFFFF
		tay
		lda __tdata_end >> 16
		sbc __bss_start >> 16
		bne CoprocClearLarge
		tya
		inc A
		lsr A
		beq CoprocCleared
		tay
		ldx 0
		lda 0
CoprocClearWord:
		sta [__bss_start + X]:24
		inx
		inx
		dey
		bne CoprocClearWord
		bra CoprocCleared
CoprocClearLarge:
		lda __bss_start & 0xFFFF
		sta [D + 0]
		lda __bss_start >> 16
		sta [D + 2]
CoprocClear:
		lda [D + 0]
		cmp __tdata_end & 0xFFFF
		bne CoprocClearByte
		lda [D + 2]
		cmp __tdata_end >> 16
		beq CoprocCleared
CoprocClearByte:
		sep m
		lda 0
		sta [[D + 0]:24]
		rep m
		inc [D + 0]
		bne CoprocClear
		inc [D + 2]
		bra CoprocClear
CoprocCleared:
		; Libc65's heap, when malloc is linked (stdlib.cpp's __HeapInit(void* pvStart, uint32_t uiBytes), every argument
		; pushed, last first, and removed after): from the program's end, rounded up to 16 bytes, to COPROC_HEAP_END.
		.weak ___HeapInit
		lda ___HeapInit & 0xFFFF
		ora ___HeapInit >> 16
		beq CoprocHeapGiven
		clc
		lda __end & 0xFFFF
		adc 15
		and 0xFFF0
		sta [D + 0]
		lda __end >> 16
		adc 0
		sta [D + 2]
		; The heap ends at COPROC_HEAP_END, or below the maths tables when the program links CoprocMathTables.asm
		; (its CoprocTablesStart, a weak name nothing else defines); both ends are on a bank, so their low words are 0.
		.weak CoprocTablesStart
		sec
		lda 0
		sbc [D + 0]
		tax
		lda CoprocTablesStart >> 16
		bne CoprocHeapEndKnown
		lda COPROC_HEAP_END >> 16
CoprocHeapEndKnown:
		sbc [D + 2]
		pha
		phx
		lda [D + 2]
		pha
		lda [D + 0]
		pha
		jsl ___HeapInit
		.width (A, X), 16
		tsc
		clc
		adc 8
		tcs
CoprocHeapGiven:
		lda __init_start & 0xFFFF
		sta [D + 0]
		lda __init_start >> 16
		sta [D + 2]
CoprocInitialise:
		lda [D + 0]
		cmp __init_end & 0xFFFF
		bne CoprocInitialiseCall
		lda [D + 2]
		cmp __init_end >> 16
		beq CoprocMain
CoprocInitialiseCall:
		jsr CoprocCallEntry
		clc
		lda [D + 0]
		adc 4
		sta [D + 0]
		lda [D + 2]
		adc 0
		sta [D + 2]
		bra CoprocInitialise
CoprocMain:
		lda COPROC_STARTED
		sta [COPROC_STATE]:24
		; Ready: the main processor may now write the first job (it stops the coprocessor to), which start up won't undo.
		jsl _CoprocDone
		jsl _main
		.width (A, X), 16
		; With exceptions, main returns with the carry set when an exception nobody caught left it (UserStart.asm's).
		bcc CoprocReturned
		.weak R_Exceptions
		.weak ___Terminate
		tay
		lda R_Exceptions & 0xFFFF
		ora R_Exceptions >> 16
		beq CoprocNotThrown
		lda ___Terminate & 0xFFFF
		ora ___Terminate >> 16
		beq CoprocNotThrown
		jsl ___Terminate
CoprocNotThrown:
		tya
CoprocReturned:
		pha
		.weak ___RunAtExit
		.weak R_RunExitLists
		lda ___RunAtExit & 0xFFFF
		ora ___RunAtExit >> 16
		beq CoprocExitLists
		jsl ___RunAtExit
		bra CoprocExitListsDone
CoprocExitLists:
		lda R_RunExitLists & 0xFFFF
		ora R_RunExitLists >> 16
		beq CoprocExitListsDone
		jsl R_RunExitLists
CoprocExitListsDone:
		lda __fini_end & 0xFFFF
		sta [D + 0]
		lda __fini_end >> 16
		sta [D + 2]
CoprocFinalise:
		lda [D + 0]
		cmp __fini_start & 0xFFFF
		bne CoprocFinaliseCall
		lda [D + 2]
		cmp __fini_start >> 16
		beq CoprocFinalised
CoprocFinaliseCall:
		sec
		lda [D + 0]
		sbc 4
		sta [D + 0]
		lda [D + 2]
		sbc 0
		sta [D + 2]
		jsr CoprocCallEntry
		bra CoprocFinalise
CoprocFinalised:
		pla
CoprocExit:
		; A is the result.
		.width (A, X), 16
		sta [COPROC_CODE]:24
		lda COPROC_EXITED
		sta [COPROC_STATE]:24
		lda COPROC_JOB_EXITED
		jsr CoprocFailJob
		jsl _CoprocDone
CoprocStopped:
		stp
		bra CoprocStopped

		; Calls the routine the init or fini table entry [D + 0] points at.
CoprocCallEntry:
		.width (A, X), 16
		ldy 0
		lda [[D + 0]:24 + Y]
		sta [D + 4]
		ldy 2
		lda [[D + 0]:24 + Y]
		sta [D + 6]
		phk
		per CoprocCallReturn - 1
		sep m
		lda [D + 6]
		pha
		rep m
		lda [D + 4]
		dec A
		pha
		rtl
CoprocCallReturn:
		rts

		; C's _Exit(int): the program ends with its argument, in A or on the stack (UserStart.asm's two labels).
		.global __Exit.a
__Exit.a:
		.width (A, X), 16
		bra CoprocExit
		.global __Exit
__Exit:
		.width (A, X), 16
		lda [S + 4]
		bra CoprocExit

		; A vector with nothing to handle it (CoprocVectors.asm's stubs, which pushed which it was): the header says so,
		; the main processor is told, and the coprocessor stops.
		.global CoprocTrap
CoprocTrap:
		clc
		xce
		rep (m, x)
		.width (A, X), 16
		pla
		sta [COPROC_CODE]:24
		lda COPROC_TRAPPED
		sta [COPROC_STATE]:24
		lda COPROC_JOB_TRAPPED
		jsr CoprocFailJob
		jsl _CoprocDone
		bra CoprocStopped

		; The job the host set busy, if the program has a job block, fails with the error in A (Q4: an exit, abort,
		; a failed assert or a trap mid job).  Uses [D + 8] to [D + 11].
CoprocFailJob:
		.width (A, X), 16
		tax
		lda [COPROC_JOB]:24
		sta [D + 8]
		lda [COPROC_JOB + 2]:24
		sta [D + 10]
		ora [D + 8]
		beq CoprocFailJobDone
		ldy COPROC_JOB_STATUS
		lda [[D + 8]:24 + Y]
		cmp COPROC_JOB_BUSY
		bne CoprocFailJobDone
		txa
		ldy COPROC_JOB_ERROR
		sta [[D + 8]:24 + Y]
		lda COPROC_JOB_FAILED
		ldy COPROC_JOB_STATUS
		sta [[D + 8]:24 + Y]
CoprocFailJobDone:
		rts

		; extern "C" void CoprocDone(void) (Coproc.h): touches $0F:FFFF, which sets INT n on the board: the main
		; processor's driver wakes whatever waits for the coprocessor.  A byte read, which changes nothing.
		.section text._CoprocDone
		.global _CoprocDone
_CoprocDone:
		.width (A, X), 16
		sep m
		lda [COPROC_TOUCH]:24
		rep m
		rtl

		; The exit lists' heads (UserStart.asm's): empty, the thread's in tdata.  A coprocessor program has one thread, so
		; its thread_local data is the linked copy: __ThreadDelta is 0 (CCPPTargetW65C816::HasThreadBlocks).
		.section data.ExitLists, keep
		.align 4
		.global __ExitList
__ExitList:
		.long 0
		.section tdata.ThreadExitList, keep
		.align 4
		.global __ThreadExitList
__ThreadExitList:
		.space 4
		.section data.ThreadDelta, keep
		.align 4
		.global __ThreadDelta
__ThreadDelta:
		.long 0
