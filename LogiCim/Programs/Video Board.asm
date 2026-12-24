; Tests the Video Board's registers and memories, with the picture off, in device socket 16 (Device.inc).


SLOT				= 0x0000
BANK				= 0x18
RESET_REGISTER		= 0x0005
RESET_ENABLE		= 0x01

FLAGS				= SLOT + 0x400
CLOCK_SELECT		= SLOT + 0x405
PALETTE_BYTE		= SLOT + 0x416


		.include "Registers.inc"
		.include "Device.inc"
		.include "Device ROM.inc"

		.word CLOCK_SELECT, WRITE, 0x00, 0			; No pixel clock.
		.word FLAGS, WRITE, 0x01, 0					; Disabled.
		.word FLAGS, READ, 0x7F, 0x01				; 12
		.word FLAGS, WRITE, 0x0A, 0
		.word FLAGS, READ, 0x7F, 0x0A				; 13
		.word FLAGS, WRITE, 0x00, 0

		; The row table, then the red, green and blue palettes.
		.word 0x4001, WRITE, 0x12, 0
		.word 0x7FFE, WRITE, 0x34, 0
		.word 0x8001, WRITE, 0x56, 0
		.word 0xC000, WRITE, 0x78, 0
		.word 0x0001, WRITE + 1, 0x9A, 0
		.word 0x8001, WRITE + 1, 0xBC, 0
		.word 0x4001, READ, 0xFF, 0x12				; 14
		.word 0x7FFE, READ, 0xFF, 0x34				; 15
		.word 0x8001, READ, 0xFF, 0x56				; 16
		.word 0xC000, READ, 0xFF, 0x78				; 17
		.word 0x0001, READ + 1, 0xFF, 0x9A			; 18
		.word 0x8001, READ + 1, 0xFF, 0xBC			; 19

		; The frame's pixels, then their palette numbers.
		.word 0x0000, WRITE_WINDOW, 0x11, 0
		.word 0x8000, WRITE_WINDOW + 0x10, 0x22, 0
		.word 0x0000, WRITE_WINDOW + 0x20, 0x33, 0
		.word 0x0000, READ_WINDOW, 0xFF, 0x11		; 20
		.word 0x8000, READ_WINDOW + 0x10, 0xFF, 0x22	; 21
		.word 0x0000, READ_WINDOW + 0x20, 0xFF, 0x33	; 22
		.word 0, LAST, 0, 0
