; The start up of a program the HCP65 kernal runs (an executable: see Kernal/KernalProcess.cpp).
;
; The kernal maps the process's banks, puts the program's sections in them and RTIs to UserStart in user mode, with
; S at the top of the process's bank 0, 8 bit registers and interrupts off.  UserStart goes 16 bit, sets the stack and
; the direct page (at USER_DIRECT_PAGE: the bank's first bytes are the kernal's NULL canary, and $000200 its stack
; canary, which the stack must stay above: Kernal/KernalProcess.h), clears bss, has the kernal load the maths tables in a
; program linked with them (UserMathTables.asm's KernalLoadMathTables), calls the init table's routines (each global's R_Initialise, in link order) and main
; with argc and argv (Libc65's __MainArguments, from the command line the kernal wrote: HCP65User.h's
; SKernalCommandLine) (std::terminate if an exception leaves it, in a program built with exceptions), then
; runs the exit lists (Libc65's __RunAtExit when stdlib.cpp is linked, else the compiler's R_RunExitLists: the atexit
; functions and the destructors of what was made at start up and of static locals, last first) and the fini table's
; routines last first, and exits with main's result (COP 0), after Libc65's console has written the line it holds
; (stdio.cpp's __StdioFlush, when it is linked; _Exit does that too).  Code and data are linked from bank 1; bank 0 is
; the stack and direct page.

USER_STACK_TOP		= 0xEFFF
USER_DIRECT_PAGE	= 0x0100

; The running thread's distance from the linked copy of the thread_local data (tdata), which the compiler adds to a
; thread_local's address (CCPPTargetW65C816::HasThreadBlocks): a word in bank 0 above the stack that the kernal writes
; as it switches to a thread, 0 for main (Kernal/ThreadsPlan.txt T6).
__ThreadDelta		= 0x00F000
		.global __ThreadDelta


		.section text, keep
		.global UserStart
UserStart:
		.width (A, X), 8
		rep (m, x)
		lda USER_STACK_TOP
		tcs
		lda USER_DIRECT_PAGE
		tcd
		phk
		plb
		; bss (globals with no initialiser) isn't in the image, nor is tdata (thread_local data, all zeros), which follows
		; it: __bss_start to __tdata_end.  Up to 64KB is cleared a word at a time (a long address plus X crosses banks; an
		; odd size clears the byte after it too, where nothing is yet), more a byte at a time.
		lda __tdata_end & 0xFFFF
		sec
		sbc __bss_start & 0xFFFF
		tay
		lda __tdata_end >> 16
		sbc __bss_start >> 16
		bne UserClearLarge
		tya
		inc A
		lsr A
		beq UserCleared
		tay
		ldx 0
		lda 0
UserClearWord:
		sta [__bss_start + X]:24
		inx
		inx
		dey
		bne UserClearWord
		bra UserCleared
UserClearLarge:
		lda __bss_start & 0xFFFF
		sta [D + 0]
		lda __bss_start >> 16
		sta [D + 2]
UserClear:
		lda [D + 0]
		cmp __tdata_end & 0xFFFF
		bne UserClearByte
		lda [D + 2]
		cmp __tdata_end >> 16
		beq UserCleared
UserClearByte:
		sep m
		lda 0
		sta [[D + 0]:24]
		rep m
		inc [D + 0]
		bne UserClear
		inc [D + 2]
		bra UserClear
UserCleared:
		; A program linked with the maths tables (UserMathTables.asm) has the kernal load them, before anything that may
		; use them runs.  If they can't be, it goes on.
		.weak _KernalLoadMathTables
		lda _KernalLoadMathTables & 0xFFFF
		ora _KernalLoadMathTables >> 16
		beq UserTablesAsked
		jsl _KernalLoadMathTables
		.width (A, X), 16
UserTablesAsked:
		lda __init_start & 0xFFFF
		sta [D + 0]
		lda __init_start >> 16
		sta [D + 2]
UserInitialise:
		lda [D + 0]
		cmp __init_end & 0xFFFF
		bne UserInitialiseCall
		lda [D + 2]
		cmp __init_end >> 16
		beq UserMain
UserInitialiseCall:
		jsr UserCallEntry
		clc
		lda [D + 0]
		adc 4
		sta [D + 0]
		lda [D + 2]
		adc 0
		sta [D + 2]
		bra UserInitialise
UserMain:
		; main(int argc, char** argv) at its stack entry, the arguments pushed in reverse and taken off after it, so a
		; main declared with none is called the same way: Libc65's __MainArguments splits the command line the kernal
		; wrote at KERNAL_COMMAND_LINE_ADDRESS into __MainArgv and returns argc.  ply keeps main's carry and A.
		jsl ___MainArguments
		.width (A, X), 16
		pea ___MainArgv >> 16
		pea ___MainArgv & 0xFFFF
		pha
		jsl _main
		.width (A, X), 16
		ply
		ply
		ply
		; In a program built with exceptions (R_Exceptions: its units define it) main returns with the carry set when an
		; exception nobody caught left it: std::terminate, Libc65's __Terminate, linked when anything throws.  Without
		; exceptions the carry is as it fell.  A is main's result, kept in Y meanwhile.
		bcc UserReturned
		.weak R_Exceptions
		.weak ___Terminate
		tay
		lda R_Exceptions & 0xFFFF
		ora R_Exceptions >> 16
		beq UserNotThrown
		lda ___Terminate & 0xFFFF
		ora ___Terminate >> 16
		beq UserNotThrown
		jsl ___Terminate
UserNotThrown:
		tya
UserReturned:
		pha
		.weak ___RunAtExit
		.weak R_RunExitLists
		lda ___RunAtExit & 0xFFFF
		ora ___RunAtExit >> 16
		beq UserExitLists
		jsl ___RunAtExit
		bra UserExitListsDone
UserExitLists:
		lda R_RunExitLists & 0xFFFF
		ora R_RunExitLists >> 16
		beq UserExitListsDone
		jsl R_RunExitLists
UserExitListsDone:
		lda __fini_end & 0xFFFF
		sta [D + 0]
		lda __fini_end >> 16
		sta [D + 2]
UserFinalise:
		lda [D + 0]
		cmp __fini_start & 0xFFFF
		bne UserFinaliseCall
		lda [D + 2]
		cmp __fini_start >> 16
		beq UserFinalised
UserFinaliseCall:
		sec
		lda [D + 0]
		sbc 4
		sta [D + 0]
		lda [D + 2]
		sbc 0
		sta [D + 2]
		jsr UserCallEntry
		bra UserFinalise
UserFinalised:
		pla
UserExit:
		.weak ___StdioFlush
		tay
		lda ___StdioFlush & 0xFFFF
		ora ___StdioFlush >> 16
		beq UserFlushed
		phy
		jsl ___StdioFlush
		.width (A, X), 16
		ply
UserFlushed:
		tya
UserExitCall:
		cop 0
		bra UserExitCall

		; Calls the routine the init or fini table entry [D + 0] points at.
UserCallEntry:
		.width (A, X), 16
		ldy 0
		lda [[D + 0]:24 + Y]
		sta [D + 4]
		ldy 2
		lda [[D + 0]:24 + Y]
		sta [D + 6]
		phk
		per UserCallReturn - 1
		sep m
		lda [D + 6]
		pha
		rep m
		lda [D + 4]
		dec A
		pha
		rtl
UserCallReturn:
		rts

		; C's _Exit(int): exits the process with its argument, in A as C++ passes it (a function with C linkage takes its
		; first arguments in registers: CCPPTarget's start up has the same two labels), or on the stack.
		.global __Exit.a
__Exit.a:
		.width (A, X), 16
		bra UserExit
		.global __Exit
__Exit:
		.width (A, X), 16
		lda [S + 4]
		bra UserExit

		; The exit lists' heads (the compiler's start up has its own, CCPPTarget::AppendExitLists): empty, the thread's in
		; tdata, each thread's own (zeros, with no bytes: tdata is cleared with bss).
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
