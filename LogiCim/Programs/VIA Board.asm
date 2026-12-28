; Tests the VIA Board's eight VIAs' ports and interrupts, and that their timers count while the board is left alone, in
; device socket 4 (Device.inc).


SLOT				= 0x0000
BANK				= 0x12
RESET_REGISTER		= 0x0003
RESET_ENABLE		= 0x10

VIA_AB				= SLOT + 0x400
VIA_CD				= SLOT + 0x410
VIA_EF				= SLOT + 0x420
VIA_GH				= SLOT + 0x430
VIA_XJ				= SLOT + 0x440
VIA_KL				= SLOT + 0x450
VIA_MN				= SLOT + 0x460
VIA_OP				= SLOT + 0x470
INTERRUPTS			= SLOT + 0x480	; A bit for each VIA.


		.include "Registers.inc"
		.include "Device.inc"
		.include "Device ROM.inc"

		; Each VIA's first port an output with a number of its own, and its second with the number's complement.
		.word VIA_AB + 1, WRITE, 0x11, 0
		.word VIA_AB + 0, WRITE, 0xEE, 0
		.word VIA_AB + 3, WRITE, 0xFF, 0
		.word VIA_AB + 2, WRITE, 0xFF, 0
		.word VIA_CD + 1, WRITE, 0x22, 0
		.word VIA_CD + 0, WRITE, 0xDD, 0
		.word VIA_CD + 3, WRITE, 0xFF, 0
		.word VIA_CD + 2, WRITE, 0xFF, 0
		.word VIA_EF + 1, WRITE, 0x33, 0
		.word VIA_EF + 0, WRITE, 0xCC, 0
		.word VIA_EF + 3, WRITE, 0xFF, 0
		.word VIA_EF + 2, WRITE, 0xFF, 0
		.word VIA_GH + 1, WRITE, 0x44, 0
		.word VIA_GH + 0, WRITE, 0xBB, 0
		.word VIA_GH + 3, WRITE, 0xFF, 0
		.word VIA_GH + 2, WRITE, 0xFF, 0
		.word VIA_XJ + 1, WRITE, 0x55, 0
		.word VIA_XJ + 0, WRITE, 0xAA, 0
		.word VIA_XJ + 3, WRITE, 0xFF, 0
		.word VIA_XJ + 2, WRITE, 0xFF, 0
		.word VIA_KL + 1, WRITE, 0x66, 0
		.word VIA_KL + 0, WRITE, 0x99, 0
		.word VIA_KL + 3, WRITE, 0xFF, 0
		.word VIA_KL + 2, WRITE, 0xFF, 0
		.word VIA_MN + 1, WRITE, 0x77, 0
		.word VIA_MN + 0, WRITE, 0x88, 0
		.word VIA_MN + 3, WRITE, 0xFF, 0
		.word VIA_MN + 2, WRITE, 0xFF, 0
		.word VIA_OP + 1, WRITE, 0x88, 0
		.word VIA_OP + 0, WRITE, 0x77, 0
		.word VIA_OP + 3, WRITE, 0xFF, 0
		.word VIA_OP + 2, WRITE, 0xFF, 0
		.word VIA_AB + 1, READ, 0xFF, 0x11		; 12
		.word VIA_AB + 0, READ, 0xFF, 0xEE		; 13
		.word VIA_CD + 1, READ, 0xFF, 0x22		; 14
		.word VIA_CD + 0, READ, 0xFF, 0xDD		; 15
		.word VIA_EF + 1, READ, 0xFF, 0x33		; 16
		.word VIA_EF + 0, READ, 0xFF, 0xCC		; 17
		.word VIA_GH + 1, READ, 0xFF, 0x44		; 18
		.word VIA_GH + 0, READ, 0xFF, 0xBB		; 19
		.word VIA_XJ + 1, READ, 0xFF, 0x55		; 20
		.word VIA_XJ + 0, READ, 0xFF, 0xAA		; 21
		.word VIA_KL + 1, READ, 0xFF, 0x66		; 22
		.word VIA_KL + 0, READ, 0xFF, 0x99		; 23
		.word VIA_MN + 1, READ, 0xFF, 0x77		; 24
		.word VIA_MN + 0, READ, 0xFF, 0x88		; 25
		.word VIA_OP + 1, READ, 0xFF, 0x88		; 26
		.word VIA_OP + 0, READ, 0xFF, 0x77		; 27
		.word INTERRUPTS, READ, 0xFF, 0x00		; 28: none
		.word VIA_KL + 14, WRITE, 0xC0, 0			; A timer's interrupt.
		.word VIA_KL + 4, WRITE, 0x01, 0
		.word VIA_KL + 5, WRITE, 0x00, 0
		.word VIA_KL + 13, READ, 0xFF, 0xC0		; 29
		.word INTERRUPTS, READ, 0xFF, 0x20		; 30
		.word VIA_KL + 4, WRITE, 0x00, 0			; 256 of PHI2, 26us, with the board left alone meanwhile.
		.word VIA_KL + 5, WRITE, 0x01, 0
		.word VIA_KL + 13, READ, 0xFF, 0x00		; 31: not yet.
		.word RESET_REGISTER, WRITE_REGISTER, RESET_ENABLE, 0
		.word RESET_REGISTER, WRITE_REGISTER, RESET_ENABLE, 0
		.word RESET_REGISTER, WRITE_REGISTER, RESET_ENABLE, 0
		.word RESET_REGISTER, WRITE_REGISTER, RESET_ENABLE, 0
		.word RESET_REGISTER, WRITE_REGISTER, RESET_ENABLE, 0
		.word RESET_REGISTER, WRITE_REGISTER, RESET_ENABLE, 0
		.word RESET_REGISTER, WRITE_REGISTER, RESET_ENABLE, 0
		.word RESET_REGISTER, WRITE_REGISTER, RESET_ENABLE, 0
		.word VIA_KL + 13, READ, 0xFF, 0xC0		; 32
		.word VIA_KL + 14, WRITE, 0x7F, 0			; Off again.
		.word INTERRUPTS, READ, 0xFF, 0x00		; 33
		.word 0, LAST, 0, 0
