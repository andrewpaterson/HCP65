; Takes a card in the SD Card Board's second socket through its commands on the GPIO register, a clock at a time, for a
; program that then has the board read or write it.  The program goes on from LastClock, still in what is copied to MPU
; RAM, and ends that with Clocked, where it is in ROM again.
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
