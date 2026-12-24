; Tests the SDRAM Board's registers, its sequencer not running, in device socket 4 (Device.inc).


SLOT				= 0x0000
BANK				= 0x12
RESET_REGISTER		= 0x0003
RESET_ENABLE		= 0x10

PRESENCE			= SLOT + 0x40B
FLAGS				= SLOT + 0x40C
STATUS				= SLOT + 0x40D


		.include "Registers.inc"
		.include "Device.inc"
		.include "Device ROM.inc"

		.word PRESENCE, READ, 0xFF, 0x03		; 12: both sockets
		.word FLAGS, WRITE, 0x15, 0
		.word FLAGS, READ, 0x7F, 0x15		; 13
		.word FLAGS, WRITE, 0x2A, 0
		.word FLAGS, READ, 0x7F, 0x2A		; 14
		.word STATUS, READ, 0xFF, 0x00		; 15
		.word 0, LAST, 0, 0
