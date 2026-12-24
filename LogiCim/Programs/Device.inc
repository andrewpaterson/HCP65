; A machine's test of one device board, from MPU ROM.  The board's program gives where its socket is, includes this and
; follows it with the board's accesses.  It gives:
;
;   SLOT			Where the socket's slot is in its bank, BANK.
;   RESET_REGISTER	The Device Reset register its socket is in, and RESET_ENABLE what takes only it out of reset.
;
; Each access is a line of four words: where in its bank, what is done and in which bank (WRITE to READ_MAIN), then the
; value written, or the bits that are compared and what they should be.  The last line is LAST.
;
; Every access is made, so that one that goes wrong doesn't hide the rest.  The Process ID register has the number of
; the read under way, from 1, and at the end is PASSED, or FAILED plus the number of the first read that went wrong.
;
; It stays in emulation mode in MPU ROM as Processor Board.asm does, with no stack to write.  The direct page register
; goes down the accesses.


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


		.section rodata.EmulationVectors, at 0xFFF4, keep
		.word Stopped				; $FFF4 COP
		.word 0						; $FFF6
		.word Stopped				; $FFF8 ABORT
		.word Stopped				; $FFFA NMI
		.word Start					; $FFFC RESET
		.word Stopped				; $FFFE IRQ and BRK


		.section text.Start, at 0x8000, keep
Start:
		.width (A, X), 8
		sei
		cld
		lda NMI_DISABLE | NMI_CLEAR		; The timer's come from reset on.
		sta [NMI_STATE]:24
		lda ACCESSES >> 8
		xba
		lda ACCESSES & 0xFF
		tcd
		ldx 0							; Reads made.
		ldy 0							; The first that went wrong.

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


		.section rodata.Accesses, at ACCESSES, keep
		; Main memory's windows come up as anything: the Memory Board's (socket 18) is made the second and sockets 16, 17
		; and 19 are given the third, so no two answer the same address.
		.word 0x8000, WRITE_REGISTER, 0x60, 0
		.word 0x8001, WRITE_REGISTER, 0xAF, 0
		.word RESET_REGISTER, WRITE_REGISTER, RESET_ENABLE, 0

		; The device ROM: a byte with none of its address lines high, and one for each of them (Device ROM.bin).
		.word SLOT + 0x000, READ, 0xFF, 0x01	; 1
		.word SLOT + 0x001, READ, 0xFF, 0x02
		.word SLOT + 0x002, READ, 0xFF, 0x04
		.word SLOT + 0x004, READ, 0xFF, 0x08
		.word SLOT + 0x008, READ, 0xFF, 0x10
		.word SLOT + 0x010, READ, 0xFF, 0x20
		.word SLOT + 0x020, READ, 0xFF, 0x40
		.word SLOT + 0x040, READ, 0xFF, 0x80
		.word SLOT + 0x080, READ, 0xFF, 0xFE
		.word SLOT + 0x100, READ, 0xFF, 0xFD
		.word SLOT + 0x200, READ, 0xFF, 0xFB	; 11
