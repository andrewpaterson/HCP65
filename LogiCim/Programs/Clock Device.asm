; Sets the Clock Device's date and time and reads it back, on device 2 (Device.inc).


SLOT				= 0x0000
BANK				= 0x11
RESET_REGISTER		= 0x0003
RESET_ENABLE		= 0x04

CLOCK				= SLOT + 0x010


		.include "Registers.inc"
		.include "Device.inc"

		.word CLOCK + 0xE, WRITE, 0x0E, 0			; Held still, 24 hours.
		.word CLOCK + 0x0, WRITE, 0x45, 0			; Seconds.
		.word CLOCK + 0x2, WRITE, 0x30, 0			; Minutes.
		.word CLOCK + 0x4, WRITE, 0x12, 0			; Hours.
		.word CLOCK + 0x6, WRITE, 0x24, 0			; The day.
		.word CLOCK + 0x9, WRITE, 0x12, 0			; Month.
		.word CLOCK + 0xA, WRITE, 0x26, 0			; Year.
		.word CLOCK + 0xF, WRITE, 0x20, 0			; Century.
		.word CLOCK + 0x0, READ, 0xFF, 0x45		; 1
		.word CLOCK + 0x2, READ, 0xFF, 0x30		; 2
		.word CLOCK + 0x4, READ, 0xFF, 0x12		; 3
		.word CLOCK + 0x6, READ, 0xFF, 0x24		; 4
		.word CLOCK + 0x9, READ, 0xFF, 0x12		; 5
		.word CLOCK + 0xA, READ, 0xFF, 0x26		; 6
		.word CLOCK + 0xF, READ, 0xFF, 0x20		; 7
		.word CLOCK + 0xE, READ, 0xFF, 0x0E		; 8
		.word 0, LAST, 0, 0
