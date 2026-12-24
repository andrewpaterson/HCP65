; Goes through a device board's accesses.  Device.inc has it, or a program that has something to do before them, with its
; own Start.  Start comes to here with 8 bit registers, X and Y at 0 and the direct page register at ACCESSES.
;
; Each access is a line of four words: where in its bank, what is done and in which bank (WRITE to READ_MAIN), then the
; value written, or the bits that are compared and what they should be.  The last line is LAST.
;
; Every access is made, so that one that goes wrong doesn't hide the rest.  The Process ID register has the number of
; the read under way, from 1, and at the end is PASSED, or FAILED plus the number of the first read that went wrong.
;
; The direct page register goes down the accesses.


LAST				= 0x8000
WRITE				= 0x4000 | BANK
READ				= 0x0000 | BANK
WRITE_REGISTER		= 0x4010			; The Processor Board's.
WRITE_MAIN			= 0x4040			; The Memory Board's main memory, from $400000.
READ_MAIN			= 0x0040
WRITE_WINDOW		= 0x4080			; The device's own, from $800000, if it has any.
READ_WINDOW			= 0x0080

ACCESSES			= 0x9000
ACCESS_SIZE			= 8


Access:
		lda [D + 3]
		bmi Finished
		beq ReadBack
		lda [D + 4]
		sta [[D + 0]:24]
		bra NextAccess

ReadBack:
		inx
		txa
		sta [PROCESS_ID]:24
		lda [[D + 0]:24]
		and [D + 4]
		cmp [D + 6]
		beq NextAccess
		cpy 0
		bne NextAccess
		txa
		tay

NextAccess:
		tdc
		clc
		adc ACCESS_SIZE
		xba
		adc 0
		xba
		tcd
		bra Access

Finished:
		lda PASSED
		cpy 0
		beq Report
		tya
		ora FAILED
Report:
		sta [PROCESS_ID]:24
Stopped:
		stp
		bra Stopped


		.section rodata.EmulationVectors, at 0xFFF4, keep
		.word Stopped				; $FFF4 COP
		.word 0						; $FFF6
		.word Stopped				; $FFF8 ABORT
		.word Stopped				; $FFFA NMI
		.word Start					; $FFFC RESET
		.word Stopped				; $FFFE IRQ and BRK


		.section rodata.Accesses, at ACCESSES, keep
		; Main memory's windows come up as anything: the Memory Board's (socket 18) is made the second and sockets 16, 17
		; and 19 are given the third, so no two answer the same address.
		.word 0x8000, WRITE_REGISTER, 0x60, 0
		.word 0x8001, WRITE_REGISTER, 0xAF, 0
		.word RESET_REGISTER, WRITE_REGISTER, RESET_ENABLE, 0
