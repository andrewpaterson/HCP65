; Tests the LCD Board's display latch and SNES controller ports, with no controllers plugged in, in device socket 4 (Device.inc's
; registers and accesses, with its own Start).  Out of reset it takes the ports 3848 clocks, 193us, to have read their
; controllers once, and until then they read as anything: Start waits 282us for them.  They need the device clock to run
; all the time, not only while the board is being read.


SLOT				= 0x0000
BANK				= 0x12
RESET_REGISTER		= 0x0003
RESET_ENABLE		= 0x10

DATA				= SLOT + 0x402	; The display's data, E low.
SNES_1				= SLOT + 0x408
SNES_2				= SLOT + 0x40A


		.include "Registers.inc"


		.section text.Start, at 0x8000, keep
Start:
		.width (A, X), 8
		sei
		cld
		lda NMI_DISABLE | NMI_CLEAR		; The timer's come from reset on.
		sta [NMI_STATE]:24
		lda RESET_ENABLE
		sta [DEVICE_RESET_1_7]:24
		ldx 0							; 512 times round, 11 clocks each from MPU ROM with a hold code of 1.  With a code
		ldy 2							; of 0 it would be 8, which is still long enough.
WaitForPorts:
		dex
		bne WaitForPorts
		dey
		bne WaitForPorts
		lda ACCESSES >> 8
		xba
		lda ACCESSES & 0xFF
		tcd
		ldx 0							; Reads made.
		ldy 0							; The first that went wrong.

		.include "Device Accesses.inc"
		.include "Device ROM.inc"

		.word DATA, WRITE, 0x5A, 0
		.word DATA, READ, 0xFF, 0x5A				; 12
		.word SNES_1, READ, 0xFF, 0xFF				; 13: nothing pressed.
		.word SNES_1 + 1, READ, 0xFF, 0xFF			; 14
		.word SNES_2, READ, 0xFF, 0xFF				; 15
		.word SNES_2 + 1, READ, 0xFF, 0xFF			; 16
		.word 0, LAST, 0, 0
