; Tests the Audio Board's registers and sound RAMs, in device socket 17 (Device.inc).


SLOT				= 0x0000
BANK				= 0x1A
RESET_REGISTER		= 0x0005
RESET_ENABLE		= 0x02

FLAGS				= SLOT + 0x400
START_LOW			= SLOT + 0x402	; Read: the counter's, which keeps its high byte for START_HIGH.
START_HIGH			= SLOT + 0x403
END_LOW				= SLOT + 0x404
END_HIGH			= SLOT + 0x405
INTERRUPT_LOW		= SLOT + 0x406
INTERRUPT_HIGH		= SLOT + 0x407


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

		; Playing begins at the start address, which here is the end too, so the counter stays there.
		.word 0x1234, WRITE + 1, 0x5A, 0			; The left's sample
		.word 0x9234, WRITE + 1, 0xC3, 0			; and the right's.
		.word START_LOW, WRITE, 0x34, 0
		.word START_HIGH, WRITE, 0x12, 0
		.word END_LOW, WRITE, 0x34, 0
		.word END_HIGH, WRITE, 0x12, 0
		.word INTERRUPT_LOW, WRITE, 0x34, 0
		.word INTERRUPT_HIGH, WRITE, 0x12, 0
		.word FLAGS, WRITE, 0xC0, 0					; Enabled, with its interrupt, at the fastest rate: 31us a sample.

		; The RAMs can still be read and written, which also gives it the time for its first sample.
		.word 0x0000, READ + 1, 0xFF, 0x11			; 20
		.word 0x1000, READ + 1, 0xFF, 0x22			; 21
		.word 0x2000, READ + 1, 0xFF, 0x33			; 22
		.word 0x4000, READ + 1, 0xFF, 0x44			; 23
		.word 0x8000, READ + 1, 0xFF, 0x55			; 24
		.word 0xC000, READ + 1, 0xFF, 0x66			; 25
		.word 0x7FFF, WRITE + 1, 0x77, 0
		.word 0xFFFF, WRITE + 1, 0x88, 0
		.word 0x7FFF, READ + 1, 0xFF, 0x77			; 26
		.word 0xFFFF, READ + 1, 0xFF, 0x88			; 27
		.word 0x1234, READ + 1, 0xFF, 0x5A			; 28
		.word 0x9234, READ + 1, 0xFF, 0xC3			; 29
		.word START_LOW, READ, 0xFF, 0x34			; 30
		.word START_HIGH, READ, 0x7F, 0x12			; 31
		.word FLAGS, READ, 0xFF, 0xC0				; 32: the interrupt address has been reached.
		.word 0, LAST, 0, 0
