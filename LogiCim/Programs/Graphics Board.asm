; Tests the Graphics Board's registers, offset tables and two copies, in device socket 19 (Device.inc).


SLOT				= 0x0000
BANK				= 0x1E
RESET_REGISTER		= 0x0005
RESET_ENABLE		= 0x08

FLAGS				= SLOT + 0x400
COLOUR				= SLOT + 0x402	; The transparent colour.
DEST				= SLOT + 0x404
START				= SLOT + 0x407
SOURCE				= SLOT + 0x408
COUNT				= SLOT + 0x40C	; Where the count starts.  Read: the count.
STOP				= SLOT + 0x40E


		.include "Registers.inc"
		.include "Device.inc"
		.include "Device ROM.inc"

		.word FLAGS, WRITE, 0x01, 0					; Disabled.
		.word FLAGS, READ, 0x7F, 0x01				; 12
		.word FLAGS, WRITE, 0x40, 0
		.word FLAGS, READ, 0x7F, 0x40				; 13
		.word COLOUR, WRITE, 0x5A, 0
		.word COLOUR, READ, 0xFF, 0x5A				; 14
		.word SOURCE, WRITE, 0x35, 0
		.word SOURCE + 1, WRITE, 0x5A, 0
		.word SOURCE + 2, WRITE, 0xC3, 0
		.word SOURCE, READ, 0xFF, 0x35				; 15
		.word SOURCE + 1, READ, 0xFF, 0x5A			; 16
		.word SOURCE + 2, READ, 0xFF, 0xC3			; 17

		; The offset tables, a byte's offset for each count: their low bytes from $8000 in the slot and high bytes from $10000.
		.word 0x8000, WRITE, 0, 0
		.word 0x8001, WRITE, 1, 0
		.word 0x8002, WRITE, 2, 0
		.word 0x8003, WRITE, 3, 0
		.word 0x0000, WRITE + 1, 0, 0
		.word 0x0001, WRITE + 1, 0, 0
		.word 0x0002, WRITE + 1, 0, 0
		.word 0x0003, WRITE + 1, 0, 0
		.word 0x8003, READ, 0xFF, 0x03				; 18
		.word 0x0003, READ + 1, 0xFF, 0x00			; 19

		; Four bytes copied from $400010 to $400120.
		.word 0x0010, WRITE_MAIN, 0x12, 0
		.word 0x0011, WRITE_MAIN, 0x34, 0
		.word 0x0012, WRITE_MAIN, 0x56, 0
		.word 0x0013, WRITE_MAIN, 0x78, 0
		.word 0x0123, WRITE_MAIN, 0x00, 0
		.word SOURCE, WRITE, 0x10, 0
		.word SOURCE + 1, WRITE, 0x00, 0
		.word SOURCE + 2, WRITE, 0x40, 0
		.word DEST, WRITE, 0x20, 0
		.word DEST + 1, WRITE, 0x01, 0
		.word DEST + 2, WRITE, 0x40, 0
		.word COUNT, WRITE, 0, 0
		.word COUNT + 1, WRITE, 0, 0
		.word STOP, WRITE, 4, 0
		.word STOP + 1, WRITE, 0, 0
		.word START, WRITE, 1, 0
		.word COUNT, READ, 0xFF, 0x04				; 20: the copy is over.
		.word 0x0120, READ_MAIN, 0xFF, 0x12			; 21
		.word 0x0121, READ_MAIN, 0xFF, 0x34			; 22
		.word 0x0122, READ_MAIN, 0xFF, 0x56			; 23
		.word 0x0123, READ_MAIN, 0xFF, 0x78			; 24

		; The same bytes to $400130, but for those that are the transparent colour; the byte after them stays.
		.word 0x0130, WRITE_MAIN, 0xEE, 0
		.word 0x0131, WRITE_MAIN, 0xEE, 0
		.word 0x0132, WRITE_MAIN, 0xEE, 0
		.word 0x0133, WRITE_MAIN, 0xEE, 0
		.word 0x0134, WRITE_MAIN, 0xEE, 0
		.word COLOUR, WRITE, 0x34, 0
		.word FLAGS, WRITE, 0x41, 0
		.word SOURCE, WRITE, 0x10, 0
		.word DEST, WRITE, 0x30, 0
		.word START, WRITE, 1, 0
		.word COUNT, READ, 0xFF, 0x04				; 25
		.word 0x0130, READ_MAIN, 0xFF, 0x12			; 26
		.word 0x0131, READ_MAIN, 0xFF, 0xEE			; 27: transparent.
		.word 0x0132, READ_MAIN, 0xFF, 0x56			; 28
		.word 0x0133, READ_MAIN, 0xFF, 0x78			; 29
		.word 0x0134, READ_MAIN, 0xFF, 0xEE			; 30: past the end.
		.word 0, LAST, 0, 0
