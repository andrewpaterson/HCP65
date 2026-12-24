; Tests copies on the SDRAM Board, in device socket 4 (Device Accesses.inc): it loads the board's microcode, initialises
; the SDRAMs, copies bytes from main memory to them and back to elsewhere in main memory.  It waits for each to be over
; by reading the flags, and doesn't look at the interrupt.
;
; It loads only the first page of the microcode, IDLE's, as the whole takes about 40ms.  The test puts the rest in the Microcode
; Memory's SRAMs, with that page empty, so the board leaves IDLE only if the page has been loaded.  With MICROCODE_END at
; the microcode's end it loads all of it, and the SRAMs need nothing put in them.


SLOT				= 0x0000
BANK				= 0x12
RESET_REGISTER		= 0x0003
RESET_ENABLE		= 0x10

MAIN_ADDRESS		= SLOT + 0x400
SDRAM_ADDRESS		= SLOT + 0x403
COUNT				= SLOT + 0x407	; Minus the bytes to copy.
COMMAND				= SLOT + 0x409
FLAGS				= SLOT + 0x40C
STATUS				= SLOT + 0x40D
STEP_MICROCODE		= SLOT + 0x40D	; Written.
MICROCODE_DATA		= SLOT + 0x40E

INITIALISE			= 0x01			; Commands.
TO_SDRAM			= 0x00
TO_MAIN				= 0x02
ENABLE				= 0x40			; Flags.
IDLE				= 0x80			; The status in IDLE, state 0.

MICROCODE			= 0xA000		; Programs.py puts it here.
MICROCODE_END		= 0xA100


		.include "Registers.inc"


		.section text.Start, at 0x8000, keep
Start:
		.width (A, X), 8
		sei
		cld
		lda NMI_DISABLE | NMI_CLEAR
		sta [NMI_STATE]:24
		lda RESET_ENABLE
		sta [0x100000 | RESET_REGISTER]:24

		; The load counter is at 0 after the reset.
		lda MICROCODE >> 8
		xba
		lda 0
		tcd
		ldx 0
Load:
		lda [D + X]
		sta [(BANK << 16) | MICROCODE_DATA]:24
		sta [(BANK << 16) | STEP_MICROCODE]:24
		inx
		bne Load
		tdc
		xba
		inc A
		xba
		tcd
		xba
		cmp MICROCODE_END >> 8
		bne Load

		lda ACCESSES >> 8
		xba
		lda ACCESSES & 0xFF
		tcd
		ldx 0
		ldy 0

		.include "Device Accesses.inc"

		.word STATUS, READ, 0xFF, 0x00				; 1: not enabled.
		.word FLAGS, WRITE, ENABLE, 0
		.word FLAGS, READ, 0xFF, ENABLE				; 2
		.word STATUS, READ, 0xFF, IDLE				; 3

		; The mode in the SDRAM address's row: full page, sequential, CAS latency 2.
		.word SDRAM_ADDRESS, WRITE, 0x00, 0
		.word SDRAM_ADDRESS + 1, WRITE, 0x70, 0
		.word SDRAM_ADDRESS + 2, WRITE, 0x02, 0
		.word SDRAM_ADDRESS + 3, WRITE, 0x00, 0
		.word COMMAND, WRITE, INITIALISE, 0
		.word FLAGS, READ, ENABLE, ENABLE			; 4: long enough for it to be over.
		.word STATUS, READ, 0xFF, IDLE				; 5

		; Six bytes from $400010 to $0A5A3FD, over the end of its row and into the next bank.
		.word 0x0010, WRITE_MAIN, 0x12, 0
		.word 0x0011, WRITE_MAIN, 0x34, 0
		.word 0x0012, WRITE_MAIN, 0x56, 0
		.word 0x0013, WRITE_MAIN, 0x78, 0
		.word 0x0014, WRITE_MAIN, 0x9A, 0
		.word 0x0015, WRITE_MAIN, 0xBC, 0
		.word 0x0010, READ_MAIN, 0xFF, 0x12			; 6
		.word MAIN_ADDRESS, WRITE, 0x10, 0
		.word MAIN_ADDRESS + 1, WRITE, 0x00, 0
		.word MAIN_ADDRESS + 2, WRITE, 0x40, 0
		.word SDRAM_ADDRESS, WRITE, 0xFD, 0
		.word SDRAM_ADDRESS + 1, WRITE, 0xA3, 0
		.word SDRAM_ADDRESS + 2, WRITE, 0xA5, 0
		.word SDRAM_ADDRESS + 3, WRITE, 0x00, 0
		.word COUNT, WRITE, 0xFA, 0
		.word COUNT + 1, WRITE, 0xFF, 0
		.word COMMAND, WRITE, TO_SDRAM, 0
		.word FLAGS, READ, ENABLE, ENABLE			; 7
		.word FLAGS, READ, ENABLE, ENABLE			; 8
		.word STATUS, READ, 0xFF, IDLE				; 9

		; Back to $400120.
		.word 0x0120, WRITE_MAIN, 0x00, 0
		.word 0x0125, WRITE_MAIN, 0x00, 0
		.word 0x0126, WRITE_MAIN, 0xEE, 0
		.word MAIN_ADDRESS, WRITE, 0x20, 0
		.word MAIN_ADDRESS + 1, WRITE, 0x01, 0
		.word MAIN_ADDRESS + 2, WRITE, 0x40, 0
		.word SDRAM_ADDRESS, WRITE, 0xFD, 0
		.word SDRAM_ADDRESS + 1, WRITE, 0xA3, 0
		.word SDRAM_ADDRESS + 2, WRITE, 0xA5, 0
		.word SDRAM_ADDRESS + 3, WRITE, 0x00, 0
		.word COUNT, WRITE, 0xFA, 0
		.word COUNT + 1, WRITE, 0xFF, 0
		.word COMMAND, WRITE, TO_MAIN, 0
		.word FLAGS, READ, ENABLE, ENABLE			; 10
		.word FLAGS, READ, ENABLE, ENABLE			; 11
		.word STATUS, READ, 0xFF, IDLE				; 12
		.word 0x0120, READ_MAIN, 0xFF, 0x12			; 13
		.word 0x0121, READ_MAIN, 0xFF, 0x34			; 14
		.word 0x0122, READ_MAIN, 0xFF, 0x56			; 15
		.word 0x0123, READ_MAIN, 0xFF, 0x78			; 16
		.word 0x0124, READ_MAIN, 0xFF, 0x9A			; 17
		.word 0x0125, READ_MAIN, 0xFF, 0xBC			; 18
		.word 0x0126, READ_MAIN, 0xFF, 0xEE			; 19: not copied to.
		.word 0, LAST, 0, 0
