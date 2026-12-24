; Tests the Audio Board's registers and sound RAMs, in device socket 17 (Device.inc).


SLOT				= 0x0000
BANK				= 0x1A
RESET_REGISTER		= 0x0005
RESET_ENABLE		= 0x02

FLAGS				= SLOT + 0x400
START_LOW			= SLOT + 0x402	; Read: the counter's, which keeps its high byte for START_HIGH.
START_HIGH			= SLOT + 0x403


		.include "Registers.inc"
		.include "Device.inc"
		.include "Device ROM.inc"

		.word FLAGS, WRITE, 0x03, 0					; Disabled, at the slowest rate: 244us a sample.
		.word FLAGS, READ, 0x7F, 0x03				; 12
		.word FLAGS, WRITE, 0x3C, 0
		.word FLAGS, READ, 0x7F, 0x3C				; 13
		.word FLAGS, WRITE, 0x03, 0

		; The sound RAMs, in the slot's second bank: the left's, then the right's.
		.word 0x0000, WRITE + 1, 0x11, 0
		.word 0x1000, WRITE + 1, 0x22, 0
		.word 0x2000, WRITE + 1, 0x33, 0
		.word 0x4000, WRITE + 1, 0x44, 0
		.word 0x8000, WRITE + 1, 0x55, 0
		.word 0xC000, WRITE + 1, 0x66, 0
		.word 0x0000, READ + 1, 0xFF, 0x11			; 14
		.word 0x1000, READ + 1, 0xFF, 0x22			; 15
		.word 0x2000, READ + 1, 0xFF, 0x33			; 16
		.word 0x4000, READ + 1, 0xFF, 0x44			; 17
		.word 0x8000, READ + 1, 0xFF, 0x55			; 18
		.word 0xC000, READ + 1, 0xFF, 0x66			; 19

		.word START_LOW, WRITE, 0x34, 0
		.word START_HIGH, WRITE, 0x12, 0
		.word FLAGS, WRITE, 0x43, 0					; Enabled, which loads the counter from the start.
		.word FLAGS, READ, 0x7F, 0x43				; 20
		.word START_LOW, READ, 0xFF, 0x34			; 21
		.word START_HIGH, READ, 0x7F, 0x12			; 22
		.word 0, LAST, 0, 0
