; Tests writing a card's sector by the SD Card Board, in device socket 3 (Device Accesses.inc).  It starts a card in the
; board's second socket (Start Card.inc) with a write of its sector 1, and sends the block through Write Data as the
; kernal's driver does, two bytes 8 cycles apart and then a longer time.  The card says whether each data line's CRC was
; right, so a clock too many, or a nybble that is wrong, fails.


WRITE_DATA			= 0x8000 + 0x40E
CLOCK_LET_GO		= 0x22			; The GPIO register: CMD driven high, and CLK let go.
IDLE_LOW			= 0x32			; And CLK driven, low and high.
IDLE_HIGH			= 0x33
DAT0				= 0x04

BLOCK				= 0xB0F6		; Programs.py puts it here, with its end at a page's.
BLOCK_END			= 0xB300


		.include "Start Card.inc"

		; The board drives CLK from here, and nothing drives it between the bytes.
		lda CLOCK_LET_GO
		sta [(BANK << 16) | GPIO]:24
		ldx BLOCK & 0xFF
		ldy (BLOCK_END >> 8) - (BLOCK >> 8)
		lda BLOCK >> 8
		xba
		lda 0
		tcd
NextPair:
		lda [D + X]
		xba
		inx
		lda [D + X]
		xba
		sta [(BANK << 16) | WRITE_DATA]:24
		xba
		sta [(BANK << 16) | WRITE_DATA]:24
		inx
		bne NextPair
		tdc
		xba
		inc A
		xba
		tcd
		dey
		bne NextPair
		jml Clocked

Clocked:
		lda ACCESSES >> 8
		xba
		lda ACCESSES & 0xFF
		tcd
		ldx 0
		ldy 0

		.include "Device Accesses.inc"

		; Clocks with CMD driven high, and what the card has on DAT0 at each.
		.word GPIO, WRITE, IDLE_LOW, 0
		.word GPIO, WRITE, IDLE_HIGH, 0
		.word GPIO, READ, DAT0, DAT0          	; 1
		.word GPIO, WRITE, IDLE_LOW, 0
		.word GPIO, WRITE, IDLE_HIGH, 0
		.word GPIO, READ, DAT0, DAT0          	; 2
		.word GPIO, WRITE, IDLE_LOW, 0
		.word GPIO, WRITE, IDLE_HIGH, 0
		.word GPIO, READ, DAT0, 0             	; 3: the status starts
		.word GPIO, WRITE, IDLE_LOW, 0
		.word GPIO, WRITE, IDLE_HIGH, 0
		.word GPIO, READ, DAT0, 0             	; 4: 010, the block was taken with its CRCs right
		.word GPIO, WRITE, IDLE_LOW, 0
		.word GPIO, WRITE, IDLE_HIGH, 0
		.word GPIO, READ, DAT0, DAT0          	; 5
		.word GPIO, WRITE, IDLE_LOW, 0
		.word GPIO, WRITE, IDLE_HIGH, 0
		.word GPIO, READ, DAT0, 0             	; 6
		.word GPIO, WRITE, IDLE_LOW, 0
		.word GPIO, WRITE, IDLE_HIGH, 0
		.word GPIO, READ, DAT0, DAT0          	; 7: it ends
		.word GPIO, WRITE, IDLE_LOW, 0
		.word GPIO, WRITE, IDLE_HIGH, 0
		.word GPIO, READ, DAT0, 0             	; 8: the card is busy
		.word GPIO, WRITE, DRIVE_NONE, 0
		.word 0, LAST, 0, 0
