; Tests the Memory Board's main memory, in device socket 18 (Device.inc).


SLOT				= 0x0000
BANK				= 0x1C
RESET_REGISTER		= 0x0005
RESET_ENABLE		= 0x04



		.include "Registers.inc"
		.include "Device.inc"
		.include "Device ROM.inc"

		; Main memory: both of its chips, and an address line in each part of the address.
		.word 0x0000, WRITE_MAIN, 0x11, 0
		.word 0x0001, WRITE_MAIN, 0x22, 0
		.word 0x0100, WRITE_MAIN, 0x33, 0
		.word 0x8000, WRITE_MAIN, 0x44, 0
		.word 0x0000, WRITE_MAIN + 0x01, 0x55, 0
		.word 0x0000, WRITE_MAIN + 0x10, 0x66, 0
		.word 0x0000, WRITE_MAIN + 0x20, 0x77, 0	; The second chip.
		.word 0x0000, READ_MAIN, 0xFF, 0x11			; 12
		.word 0x0001, READ_MAIN, 0xFF, 0x22			; 13
		.word 0x0100, READ_MAIN, 0xFF, 0x33			; 14
		.word 0x8000, READ_MAIN, 0xFF, 0x44			; 15
		.word 0x0000, READ_MAIN + 0x01, 0xFF, 0x55	; 16
		.word 0x0000, READ_MAIN + 0x10, 0xFF, 0x66	; 17
		.word 0x0000, READ_MAIN + 0x20, 0xFF, 0x77	; 18
		.word 0, LAST, 0, 0
