; Tests reading a card's sector by the SD Card Board, in device socket 3 (Device Accesses.inc).  It takes a card in the
; board's second socket through its commands on the GPIO register, a clock at a time, has the board copy the card's
; sector 1 to main memory, and reads some of it there.
;
; The commands' clocks are Programs.py's, for LogiCim's card, whose address and response times it knows.  A real card's
; differ, so on one this wouldn't do.


SLOT				= 0x8000
BANK				= 0x11
RESET_REGISTER		= 0x0003
RESET_ENABLE		= 0x08

MAIN_ADDRESS		= SLOT + 0x400
GPIO				= SLOT + 0x404
DATA_COUNT			= SLOT + 0x406	; The bytes of a block.
CRC_COUNT			= SLOT + 0x408	; And those of its CRC.
CLEAR_INTERRUPT		= SLOT + 0x40A
READ_START			= SLOT + 0x40B
FLAGS				= SLOT + 0x40C

CARD				= 0x41			; Flags: enabled, the second socket.
INTERRUPT			= 0x80			; Enabled, and read as whether there is one.
CLOCK_LOW			= 0x10			; The GPIO register: CLK driven low, CMD let go.
DRIVE_NONE			= 0x01

CARD_CLOCKS			= 0xA000		; Programs.py puts them here.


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
		lda CARD
		sta [(BANK << 16) | FLAGS]:24

		; The commands' loop runs from MPU RAM, as ROM is several times as slow.
		ldx 0
Copy:
		lda [InRAM + X]:24
		sta [MPU_RAM + X]:24
		inx
		cpx Clocked - InRAM
		bne Copy
		ldx 0
		lda CARD_CLOCKS >> 8
		xba
		lda 0
		tcd
		jml MPU_RAM

InRAM:
NextClock:
		lda [D + X]
		beq LastClock
		bmi LetGo
		sta [(BANK << 16) | GPIO]:24
		inc A
		sta [(BANK << 16) | GPIO]:24
Advance:
		inx
		bne NextClock
		tdc
		xba
		inc A
		xba
		tcd
		bra NextClock

LetGo:
		and 0x7F
		tay
LetGoClock:
		lda CLOCK_LOW
		sta [(BANK << 16) | GPIO]:24
		inc A
		sta [(BANK << 16) | GPIO]:24
		dey
		bne LetGoClock
		bra Advance

LastClock:
		jml Clocked

Clocked:
		lda ACCESSES >> 8
		xba
		lda ACCESSES & 0xFF
		tcd
		ldx 0
		ldy 0

		.include "Device Accesses.inc"

		.word 0x000F, WRITE_MAIN, 0xEE, 0
		.word 0x0210, WRITE_MAIN, 0xEE, 0
		.word 0x000F, READ_MAIN, 0xFF, 0xEE			; 1

		; Sector 1 to $400010.  The board drives CLK itself.
		.word GPIO, WRITE, DRIVE_NONE, 0
		.word MAIN_ADDRESS, WRITE, 0x10, 0
		.word MAIN_ADDRESS + 1, WRITE, 0x00, 0
		.word MAIN_ADDRESS + 2, WRITE, 0x40, 0
		.word DATA_COUNT, WRITE, 0x00, 0
		.word DATA_COUNT + 1, WRITE, 0x02, 0
		.word CRC_COUNT, WRITE, 0x08, 0
		.word CRC_COUNT + 1, WRITE, 0x00, 0
		.word CLEAR_INTERRUPT, WRITE, 0x00, 0
		.word READ_START, WRITE, 0x00, 0

		; Long enough for it to be over: a block is about 1050 clocks.
		.word FLAGS, READ, 0x7F, CARD				; 2
		.word FLAGS, READ, 0x7F, CARD				; 3
		.word FLAGS, READ, 0x7F, CARD				; 4
		.word FLAGS, READ, 0x7F, CARD				; 5
		.word FLAGS, READ, 0x7F, CARD				; 6
		.word FLAGS, READ, 0x7F, CARD				; 7
		.word FLAGS, READ, 0x7F, CARD				; 8
		.word FLAGS, WRITE, INTERRUPT | CARD, 0
		.word FLAGS, READ, 0xFF, INTERRUPT | CARD	; 9
		.word FLAGS, WRITE, CARD, 0

		.word 0x000F, READ_MAIN, 0xFF, 0xEE			; 10: not copied to.
		.word 0x0010, READ_MAIN, 0xFF, 0x00			; 11
		.word 0x0011, READ_MAIN, 0xFF, 0x01			; 12
		.word 0x0012, READ_MAIN, 0xFF, 0x02			; 13
		.word 0x001F, READ_MAIN, 0xFF, 0x0F			; 14: the next byte has another high half.
		.word 0x0024, READ_MAIN, 0xFF, 0x14			; 15
		.word 0x010F, READ_MAIN, 0xFF, 0xFF			; 16
		.word 0x0110, READ_MAIN, 0xFF, 0x03			; 17
		.word 0x020E, READ_MAIN, 0xFF, 0x01			; 18
		.word 0x020F, READ_MAIN, 0xFF, 0x02			; 19
		.word 0x0210, READ_MAIN, 0xFF, 0xEE			; 20: the CRC isn't copied.
		.word 0, LAST, 0, 0
