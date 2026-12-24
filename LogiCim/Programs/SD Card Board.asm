; Tests the SD Card Board's registers, with no card in any socket, in device socket 3 (Device.inc).


SLOT				= 0x8000
BANK				= 0x11
RESET_REGISTER		= 0x0003
RESET_ENABLE		= 0x08

GPIO				= SLOT + 0x404	; The card's lines, D0-D3, and in D4-D7 which are driven.
FLAGS				= SLOT + 0x40C


		.include "Registers.inc"
		.include "Device.inc"
		.include "Device ROM.inc"

		.word FLAGS, WRITE, 0x02, 0					; Disabled, the third socket.
		.word FLAGS, READ, 0x7F, 0x02				; 12
		.word FLAGS, WRITE, 0x41, 0
		.word FLAGS, READ, 0x7F, 0x41				; 13
		.word GPIO, WRITE, 0xF5, 0
		.word GPIO, READ, 0x0F, 0x05				; 14
		.word GPIO, WRITE, 0xFA, 0
		.word GPIO, READ, 0x0F, 0x0A				; 15
		.word 0, LAST, 0, 0
