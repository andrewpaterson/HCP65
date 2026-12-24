; Tests the Coprocessor Board's registers, in device socket 19 (Device.inc).


SLOT				= 0x0000
BANK				= 0x1E
RESET_REGISTER		= 0x0005
RESET_ENABLE		= 0x08

FLAGS				= SLOT + 0x402
CONTROL				= SLOT + 0x403	; Whose memory the main processor has, D0-D3, and which coprocessors run, D4-D7.
STATE_HIGH			= SLOT + 0x405


		.include "Registers.inc"
		.include "Device.inc"
		.include "Device ROM.inc"

		.word FLAGS, WRITE, 0x40, 0					; Enabled, every coprocessor in reset.
		.word FLAGS, READ, 0x7F, 0x40				; 12
		.word FLAGS, WRITE, 0x00, 0
		.word FLAGS, READ, 0x7F, 0x00				; 13
		.word CONTROL, WRITE, 0x55, 0
		.word CONTROL, READ, 0xFF, 0x55				; 14
		.word CONTROL, WRITE, 0xAA, 0
		.word CONTROL, READ, 0xFF, 0xAA				; 15
		.word CONTROL, WRITE, 0xFF, 0
		.word CONTROL, READ, 0xFF, 0xFF				; 16
		.word STATE_HIGH, READ, 0x0F, 0x0F			; 17: all four coprocessors are fitted.
		.word 0, LAST, 0, 0
