; A coprocessor program's vectors, their stubs and its header (UserLib/HCP65CoprocessorBoard.h's SCoprocessorHeader), in
; bank 0 of the coprocessor's own 1MB, where its W65C816 reads them.
;
; Reset starts the program at CoprocStart (CoprocStart.asm).  A coprocessor has nothing to interrupt it and no kernal,
; so any other vector is a trap: CoprocTrap records which in the header, tells the main processor and stops.  The
; header is at COPROCESSOR_HEADER_ADDRESS, $00:FFC0, where the host reads it: the magic number, the program's job block
; (CoprocJob, which the program defines: 0 if it doesn't), its flags (COPROCESSOR_FLAG_MATH_TABLES when the program
; links CoprocMathTables.asm, whose CoprocMathTablesFlag is 1; 0 without it, a weak name nothing defines), and its state
; and code, which the program writes.

COPROC_TRAP_COP		= 1
COPROC_TRAP_BRK		= 2
COPROC_TRAP_ABORT	= 3
COPROC_TRAP_NMI		= 4
COPROC_TRAP_IRQ		= 5


		.section data.CoprocHeader, at 0xFFC0, keep
		.global CoprocHeader
		.weak _CoprocJob
		.weak CoprocMathTablesFlag
CoprocHeader:
		.long 0x31506F43			; +0  "CoP1"
		.long _CoprocJob			; +4  The job block.
		.word CoprocMathTablesFlag	; +8  Flags.
		.word 0						; +10 State: loaded.
		.word 0						; +12 Code.
		.word 0						; +14

		.section rodata.CoprocNativeVectors, at 0xFFE4, keep
		.word CoprocCopStub			; $FFE4 COP
		.word CoprocBrkStub			; $FFE6 BRK
		.word CoprocAbortStub		; $FFE8 ABORT
		.word CoprocNmiStub			; $FFEA NMI
		.word 0						; $FFEC
		.word CoprocIrqStub			; $FFEE IRQ

		.section rodata.CoprocEmulationVectors, at 0xFFF4, keep
		.word CoprocCopStub			; $FFF4 COP
		.word 0						; $FFF6
		.word CoprocAbortStub		; $FFF8 ABORT
		.word CoprocNmiStub			; $FFFA NMI
		.word CoprocResetStub		; $FFFC RESET
		.word CoprocIrqStub			; $FFFE IRQ and BRK

		; In emulation mode or native, any width: each pushes which vector it was and goes on to CoprocTrap.
		.section text.CoprocStubs, at 0xFF00, keep
CoprocResetStub:
		jml CoprocStart
CoprocCopStub:
		pea COPROC_TRAP_COP
		jml CoprocTrap
CoprocBrkStub:
		pea COPROC_TRAP_BRK
		jml CoprocTrap
CoprocAbortStub:
		pea COPROC_TRAP_ABORT
		jml CoprocTrap
CoprocNmiStub:
		pea COPROC_TRAP_NMI
		jml CoprocTrap
CoprocIrqStub:
		pea COPROC_TRAP_IRQ
		jml CoprocTrap
