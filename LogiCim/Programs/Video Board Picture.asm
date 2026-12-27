; Shows a picture on the Video Board, in device socket 16 (Device.inc): 8 pixels by 4 lines, in a frame of 64 pixel clocks
; by 40 lines, so a frame is 64us of VGA's 25.175MHz.  The test puts the picture in the board's memories (Programs.py's
; Video Picture files) and the program only sets the board up.
;
; What the picture is for is LogiCim's checks of the board's times as it's shown.  The program itself finds only that the
; frames come round, and that the row table can be written and read as they do.


SLOT				= 0x0000
BANK				= 0x18
RESET_REGISTER		= 0x0005
RESET_ENABLE		= 0x01

FLAGS				= SLOT + 0x400
CLEAR_INTERRUPT		= SLOT + 0x401
CLOCK_SELECT		= SLOT + 0x405
H_FRONT_PORCH		= SLOT + 0x406	; In 8 pixels.
H_SYNC				= SLOT + 0x407
H_BACK_PORCH		= SLOT + 0x408
H_END				= SLOT + 0x409
PATTERN_LOW			= SLOT + 0x40A
PATTERN_HIGH		= SLOT + 0x40B
V_FRONT_PORCH		= SLOT + 0x40C	; In lines less one, low then high.
V_SYNC				= SLOT + 0x40E
V_BACK_PORCH		= SLOT + 0x410
V_END				= SLOT + 0x412
SIGNAL_DELAY		= SLOT + 0x417
ROW_TABLE			= SLOT + 0x4000

SYNC_NEGATIVE		= 0x03			; Flags, both syncs.
ENABLE				= 0x40
INTERRUPT			= 0x80			; Written, its enable.  Read, that it's interrupting.
CLOCK_OFF			= 0x02
CLOCK_25MHZ			= 0x0A			; 25.175MHz, enabled.


		.include "Registers.inc"
		.include "Device.inc"

		.word CLOCK_SELECT, WRITE, CLOCK_OFF, 0
		.word FLAGS, WRITE, SYNC_NEGATIVE, 0
		.word H_FRONT_PORCH, WRITE, 1, 0
		.word H_SYNC, WRITE, 2, 0
		.word H_BACK_PORCH, WRITE, 3, 0
		.word H_END, WRITE, 8, 0
		.word V_FRONT_PORCH, WRITE, 3, 0
		.word V_FRONT_PORCH + 1, WRITE, 0, 0
		.word V_SYNC, WRITE, 4, 0
		.word V_SYNC + 1, WRITE, 0, 0
		.word V_BACK_PORCH, WRITE, 5, 0
		.word V_BACK_PORCH + 1, WRITE, 0, 0
		.word V_END, WRITE, 39, 0
		.word V_END + 1, WRITE, 0, 0
		.word PATTERN_LOW, WRITE, 0x0F, 0			; Every pixel once.
		.word PATTERN_HIGH, WRITE, 0xFF, 0
		.word SIGNAL_DELAY, WRITE, 2, 0
		.word CLOCK_SELECT, WRITE, CLOCK_25MHZ, 0
		.word FLAGS, WRITE, SYNC_NEGATIVE | ENABLE | INTERRUPT, 0

		.word FLAGS, READ, 0x43, 0x43				; 1
		.word ROW_TABLE + 0x40, WRITE, 0x5A, 0		; A row that isn't shown, as those that are are read.
		.word ROW_TABLE + 0x44, WRITE, 0xA5, 0
		.word ROW_TABLE + 0x40, READ, 0xFF, 0x5A	; 2
		.word ROW_TABLE + 0x44, READ, 0xFF, 0xA5	; 3
		.word FLAGS, READ, 0x00, 0x00				; 4: time for a vertical blank.
		.word FLAGS, READ, 0x00, 0x00				; 5
		.word FLAGS, READ, 0x00, 0x00				; 6
		.word FLAGS, READ, INTERRUPT, INTERRUPT		; 7: it came.
		.word CLEAR_INTERRUPT, WRITE, 0, 0
		.word FLAGS, READ, INTERRUPT, 0				; 8: cleared, it stays so
		.word FLAGS, READ, 0x00, 0x00				; 9
		.word FLAGS, READ, 0x00, 0x00				; 10
		.word FLAGS, READ, 0x00, 0x00				; 11
		.word FLAGS, READ, 0x00, 0x00				; 12
		.word FLAGS, READ, INTERRUPT, INTERRUPT		; 13: until the next blank.
		.word 0, LAST, 0, 0
