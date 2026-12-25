; Tests reading a card's sector by the SD Card Board, in device socket 3 (Device Accesses.inc).  It starts a card in the
; board's second socket (Start Card.inc), has the board copy the card's sector 1 to main memory, and reads some of it
; there.


		.include "Start Card.inc"
		jml Clocked

Clocked:
		lda ACCESSES >> 8
		xba
		lda ACCESSES & 0xFF
		tcd
		ldx 0
		ldy 0

		.include "Device Accesses.inc"

		.word 0x000F, WRITE_MAIN, 0xEE, 0
		.word 0x0210, WRITE_MAIN, 0xEE, 0
		.word 0x000F, READ_MAIN, 0xFF, 0xEE			; 1

		; Sector 1 to $400010.  The board drives CLK itself.
		.word GPIO, WRITE, DRIVE_NONE, 0
		.word MAIN_ADDRESS, WRITE, 0x10, 0
		.word MAIN_ADDRESS + 1, WRITE, 0x00, 0
		.word MAIN_ADDRESS + 2, WRITE, 0x40, 0
		.word DATA_COUNT, WRITE, 0x00, 0
		.word DATA_COUNT + 1, WRITE, 0x02, 0
		.word CRC_COUNT, WRITE, 0x08, 0
		.word CRC_COUNT + 1, WRITE, 0x00, 0
		.word CLEAR_INTERRUPT, WRITE, 0x00, 0
		.word READ_START, WRITE, 0x00, 0

		; Long enough for it to be over: a block is about 1050 clocks.
		.word FLAGS, READ, 0x7F, CARD				; 2
		.word FLAGS, READ, 0x7F, CARD				; 3
		.word FLAGS, READ, 0x7F, CARD				; 4
		.word FLAGS, READ, 0x7F, CARD				; 5
		.word FLAGS, READ, 0x7F, CARD				; 6
		.word FLAGS, READ, 0x7F, CARD				; 7
		.word FLAGS, READ, 0x7F, CARD				; 8
		.word FLAGS, WRITE, INTERRUPT | CARD, 0
		.word FLAGS, READ, 0xFF, INTERRUPT | CARD	; 9
		.word FLAGS, WRITE, CARD, 0

		.word 0x000F, READ_MAIN, 0xFF, 0xEE			; 10: not copied to.
		.word 0x0010, READ_MAIN, 0xFF, 0x00			; 11
		.word 0x0011, READ_MAIN, 0xFF, 0x01			; 12
		.word 0x0012, READ_MAIN, 0xFF, 0x02			; 13
		.word 0x001F, READ_MAIN, 0xFF, 0x0F			; 14: the next byte has another high half.
		.word 0x0024, READ_MAIN, 0xFF, 0x14			; 15
		.word 0x010F, READ_MAIN, 0xFF, 0xFF			; 16
		.word 0x0110, READ_MAIN, 0xFF, 0x03			; 17
		.word 0x020E, READ_MAIN, 0xFF, 0x01			; 18
		.word 0x020F, READ_MAIN, 0xFF, 0x02			; 19
		.word 0x0210, READ_MAIN, 0xFF, 0xEE			; 20: the CRC isn't copied.
		.word 0, LAST, 0, 0
