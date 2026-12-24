; Tests the LCD Board's display latch and SNES controller ports, with no controllers plugged in, in device socket 4 (Device.inc).


SLOT				= 0x0000
BANK				= 0x12
RESET_REGISTER		= 0x0003
RESET_ENABLE		= 0x10

DATA				= SLOT + 0x402	; The display's data, E low.
SNES_1				= SLOT + 0x408
SNES_2				= SLOT + 0x40A


		.include "Registers.inc"
		.include "Device.inc"
		.include "Device ROM.inc"

		.word DATA, WRITE, 0x5A, 0
		.word DATA, READ, 0xFF, 0x5A				; 12
		.word SNES_1, READ, 0xFF, 0xFF				; 13: nothing pressed.
		.word SNES_1 + 1, READ, 0xFF, 0xFF			; 14
		.word SNES_2, READ, 0xFF, 0xFF				; 15
		.word SNES_2 + 1, READ, 0xFF, 0xFF			; 16
		.word 0, LAST, 0, 0
