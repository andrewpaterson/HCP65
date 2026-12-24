; A machine's test of one device board, from MPU ROM.  The board's program gives where its socket is, includes this and
; follows it with the board's accesses, beginning with Device ROM.inc if it has a ROM.  It gives:
;
;   SLOT			Where the socket's slot is in its bank, BANK.
;   RESET_REGISTER	The Device Reset register its socket is in, and RESET_ENABLE what takes only it out of reset.
;
; Its accesses are lines of Device Accesses.inc's.  It stays in emulation mode in MPU ROM as Processor Board.asm does,
; with no stack to write.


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

		.include "Device Accesses.inc"
