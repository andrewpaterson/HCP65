; Tests the PS2 Board's registers, with nothing plugged into its sockets, in device socket 19 (Device.inc).


SLOT				= 0x0000
BANK				= 0x1E
RESET_REGISTER		= 0x0005
RESET_ENABLE		= 0x08

FLAGS				= SLOT + 0x400
CLEAR_1				= SLOT + 0x401
CLEAR_2				= SLOT + 0x402
DIRECT				= SLOT + 0x403	; The lines' levels, D0-D3, and in D4-D7 which are driven.
STATE				= SLOT + 0x404


		.include "Registers.inc"
		.include "Device.inc"
		.include "Device ROM.inc"

		.word FLAGS, WRITE, 0x2A, 0
		.word FLAGS, READ, 0x7F, 0x2A				; 12
		.word FLAGS, WRITE, 0x55, 0
		.word FLAGS, READ, 0x7F, 0x55				; 13
		.word DIRECT, WRITE, 0x00, 0				; The lines are let go.
		.word CLEAR_1, WRITE, 0, 0
		.word CLEAR_2, WRITE, 0, 0
		.word STATE, READ, 0x11, 0x11				; 14: neither port has a packet waiting.
		.word DIRECT, WRITE, 0xF5, 0
		.word DIRECT, READ, 0x0F, 0x05				; 15
		.word DIRECT, WRITE, 0xFA, 0
		.word DIRECT, READ, 0x0F, 0x0A				; 16
		.word 0, LAST, 0, 0
