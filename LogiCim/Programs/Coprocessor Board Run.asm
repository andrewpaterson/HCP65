; Tests a coprocessor running on the Coprocessor Board, in device socket 19 (Device.inc).  The test puts Coprocessor.bin in
; coprocessor 0's memory.  It is started, tells of the memory it has checked, is stopped for its memory to be read and
; written, and is started again to answer.


SLOT				= 0x0000
BANK				= 0x1E
RESET_REGISTER		= 0x0005
RESET_ENABLE		= 0x08

FLAGS				= SLOT + 0x402
CONTROL				= SLOT + 0x403
STATE				= SLOT + 0x404	; Coprocessor 0's interrupt is D0.  Written, it clears it.

ENABLE				= 0x40			; Flags.
RESET_0				= 0x01			; Coprocessor 0 is out of reset.
RUNNING				= 0xEE			; Control: coprocessor 0 runs and has its memory, the others are stopped.
STOPPED				= 0xFE
STOPPED_READ		= 0xFF			; The main processor has its memory.

WORK				= 0x0300		; In the coprocessor's memory, as Coprocessor.asm has them.
MAILBOX				= 0x0310
RESULT				= 0x0311


		.include "Registers.inc"
		.include "Device.inc"

		.word CONTROL, WRITE, STOPPED_READ, 0
		.word FLAGS, WRITE, ENABLE, 0
		.word STATE, WRITE, 0x00, 0
		.word STATE, READ, 0x01, 0x00				; 1: no interrupt.
		.word CONTROL, WRITE, RUNNING, 0
		.word FLAGS, WRITE, ENABLE | RESET_0, 0
		.word STATE, READ, 0x00, 0x00				; 2: time for it to run.
		.word STATE, READ, 0x00, 0x00				; 3
		.word STATE, READ, 0x01, 0x01				; 4: it runs, and both of its memory's chips are right.
		.word STATE, WRITE, 0x00, 0
		.word STATE, READ, 0x01, 0x00				; 5: cleared.
		.word CONTROL, WRITE, STOPPED, 0
		.word CONTROL, WRITE, STOPPED_READ, 0
		.word RESULT, READ_WINDOW, 0xFF, 0x12		; 6
		.word 0x0010, READ_WINDOW + 0x05, 0xFF, 0x3C	; 7
		.word 0x0010, READ_WINDOW + 0x0A, 0xFF, 0xC3	; 8
		.word WORK, READ_WINDOW, 0xFF, 0x77			; 9
		.word WORK + 3, READ_WINDOW, 0xFF, 0xFF		; 10: nothing writes here, so nor has its being stopped.
		.word MAILBOX, WRITE_WINDOW, 0x34, 0
		.word CONTROL, WRITE, STOPPED, 0
		.word CONTROL, WRITE, RUNNING, 0
		.word STATE, READ, 0x00, 0x00				; 11: time for it to answer.
		.word STATE, READ, 0x01, 0x01				; 12: it went on from where it was stopped.
		.word CONTROL, WRITE, STOPPED, 0
		.word CONTROL, WRITE, STOPPED_READ, 0
		.word RESULT, READ_WINDOW, 0xFF, 0x56		; 13
		.word 0, LAST, 0, 0
