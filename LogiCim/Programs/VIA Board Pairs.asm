; Tests the VIA Board with accesses that follow each other with no cycle between them, in device socket 4: 16 bit writes,
; reads and INCs of two registers, or of the device ROM's last byte and a register.  VIA Board.asm's accesses are all of
; one byte, with the program's own cycles between them.
;
; Each is made twice, from either half of the VIAs' PHI2: an XBA, three clocks from MPU RAM, puts the second off by half
; of it.  A byte that is held for the wrong time is lost or read as something else (VIA Control Faults.txt, fault 2).
;
; It needs 16 bit registers, so it copies itself to MPU RAM and goes on there in native mode, as Kernal Mode.asm does.
; The Process ID is PASSED at the end, or FAILED plus the first check that went wrong.


		.include "Registers.inc"

RAM_COPY			= 0x080000
FAILED_STEP			= 0x020000
KERNAL_STACK		= 0xBFFF
RESET_ENABLE		= 0x10				; DEVICE_RESET_1_7's bit for socket 4.
BANK				= 0x12

VIA_AB				= 0x120400
VIA_CD				= 0x120410
VIA_KL				= 0x120450
DEVICE_ROM			= 0x120000
ORB					= 0					; And ORA after it.
DDRB				= 2					; And DDRA.
T1L					= 6					; Timer 1's latch, two registers.
ORA_ALONE			= 15				; ORA without its handshake, the last of a VIA's registers.


		.section rodata.NativeVectors, at 0xFFE4, keep
		.word Stopped				; $FFE4 COP
		.word Stopped				; $FFE6 BRK
		.word Stopped				; $FFE8 ABORT
		.word Stopped				; $FFEA NMI
		.word 0						; $FFEC
		.word Stopped				; $FFEE IRQ


		.section rodata.EmulationVectors, at 0xFFF4, keep
		.word Stopped				; $FFF4 COP
		.word 0						; $FFF6
		.word Stopped				; $FFF8 ABORT
		.word Stopped				; $FFFA NMI
		.word Start					; $FFFC RESET
		.word Stopped				; $FFFE IRQ and BRK


		.section text.Start, at 0x8000, keep
Start:
		.width (A, X), 8
		sei
		cld
		lda NMI_DISABLE | NMI_CLEAR
		sta [NMI_STATE]:24
		ldx LoaderEnd - Loader - 1
CopyLoader:
		lda [Loader + X]:24
		sta [RAM_COPY + Loader + X]:24
		dex
		bpl CopyLoader
		jml RAM_COPY + Loader
Loader:
		ldx 0
Copy:
		lda [0x008000 + X]:24
		sta [RAM_COPY + 0x8000 + X]:24
		lda [0x008100 + X]:24
		sta [RAM_COPY + 0x8100 + X]:24
		lda [0x008200 + X]:24
		sta [RAM_COPY + 0x8200 + X]:24
		inx
		bne Copy
		ldx 0x1F
CopyVectors:
		lda [0x00FFE0 + X]:24
		sta [RAM_COPY + 0xFFE0 + X]:24
		dex
		bpl CopyVectors
		clc
		xce
		jml Native
LoaderEnd:
Native:
		.width X, 8
		.width A, 8
		rep x
		.width X, 16
		ldx KERNAL_STACK
		txs
		lda RESET_ENABLE
		sta [DEVICE_RESET_1_7]:24
		lda BANK
		pha
		plb
		rep m
		.width A, 16
		ldx 200						; The board comes out of reset.
Wait:
		dex
		bne Wait
		lda 0
		sta [FAILED_STEP]:24

		; 1 to 4: AB's ports, both bytes.
		lda 0xFFFF
		sta [VIA_AB + DDRB]:24
		lda 0x9075
		sta [VIA_AB + ORB]:24
		lda [VIA_AB + ORB]:24
		cmp 0x9075
		beq Checked1
		lda [FAILED_STEP]:24
		bne Checked1
		lda 1
		sta [FAILED_STEP]:24
Checked1:
		lda 0x07BA
		sta [VIA_AB + ORB]:24
		lda [VIA_AB + ORB]:24
		cmp 0x07BA
		beq Checked2
		lda [FAILED_STEP]:24
		bne Checked2
		lda 2
		sta [FAILED_STEP]:24
Checked2:
		xba
		lda 0x5C13
		sta [VIA_AB + ORB]:24
		lda [VIA_AB + ORB]:24
		cmp 0x5C13
		beq Checked3
		lda [FAILED_STEP]:24
		bne Checked3
		lda 3
		sta [FAILED_STEP]:24
Checked3:
		xba
		lda 0x01D0
		sta [VIA_AB + ORB]:24
		xba
		lda [VIA_AB + ORB]:24
		cmp 0x01D0
		beq Checked4
		lda [FAILED_STEP]:24
		bne Checked4
		lda 4
		sta [FAILED_STEP]:24
Checked4:

		; 5 and 6: AB's timer 1 latch.
		lda 0x3E81
		sta [VIA_AB + T1L]:24
		xba
		lda [VIA_AB + T1L]:24
		cmp 0x3E81
		beq Checked5
		lda [FAILED_STEP]:24
		bne Checked5
		lda 5
		sta [FAILED_STEP]:24
Checked5:
		xba
		lda 0x6DF6
		sta [VIA_AB + T1L]:24
		lda [VIA_AB + T1L]:24
		cmp 0x6DF6
		beq Checked6
		lda [FAILED_STEP]:24
		bne Checked6
		lda 6
		sta [FAILED_STEP]:24
Checked6:

		; 7 to 10: KL's ports.
		lda 0xFFFF
		sta [VIA_KL + DDRB]:24
		lda 0x5B3F
		sta [VIA_KL + ORB]:24
		lda [VIA_KL + ORB]:24
		cmp 0x5B3F
		beq Checked7
		lda [FAILED_STEP]:24
		bne Checked7
		lda 7
		sta [FAILED_STEP]:24
Checked7:
		lda 0xFDAC
		sta [VIA_KL + ORB]:24
		lda [VIA_KL + ORB]:24
		cmp 0xFDAC
		beq Checked8
		lda [FAILED_STEP]:24
		bne Checked8
		lda 8
		sta [FAILED_STEP]:24
Checked8:
		xba
		lda 0x29CD
		sta [VIA_KL + ORB]:24
		lda [VIA_KL + ORB]:24
		cmp 0x29CD
		beq Checked9
		lda [FAILED_STEP]:24
		bne Checked9
		lda 9
		sta [FAILED_STEP]:24
Checked9:
		xba
		lda 0x0672
		sta [VIA_KL + ORB]:24
		xba
		lda [VIA_KL + ORB]:24
		cmp 0x0672
		beq Checked10
		lda [FAILED_STEP]:24
		bne Checked10
		lda 10
		sta [FAILED_STEP]:24
Checked10:

		; 11 and 12: KL's timer 1 latch.
		lda 0x55AB
		sta [VIA_KL + T1L]:24
		xba
		lda [VIA_KL + T1L]:24
		cmp 0x55AB
		beq Checked11
		lda [FAILED_STEP]:24
		bne Checked11
		lda 11
		sta [FAILED_STEP]:24
Checked11:
		xba
		lda 0xE1C8
		sta [VIA_KL + T1L]:24
		lda [VIA_KL + T1L]:24
		cmp 0xE1C8
		beq Checked12
		lda [FAILED_STEP]:24
		bne Checked12
		lda 12
		sta [FAILED_STEP]:24
Checked12:

		; 13 and 14: the last of AB's registers and the first of CD's.
		lda 0xFFFF
		sta [VIA_CD + DDRB]:24
		lda 0x9E59
		sta [VIA_AB + ORA_ALONE]:24
		lda [VIA_AB + ORA_ALONE]:24
		cmp 0x9E59
		beq Checked13
		lda [FAILED_STEP]:24
		bne Checked13
		lda 13
		sta [FAILED_STEP]:24
Checked13:
		xba
		lda 0x4D2E
		sta [VIA_AB + ORA_ALONE]:24
		xba
		lda [VIA_AB + ORA_ALONE]:24
		cmp 0x4D2E
		beq Checked14
		lda [FAILED_STEP]:24
		bne Checked14
		lda 14
		sta [FAILED_STEP]:24
Checked14:

		; 15 and 16: the device ROM's last byte and AB's ORB.
		lda 0x335A
		sta [VIA_AB + ORB]:24
		lda [DEVICE_ROM + 0x3FF]:24
		cmp 0x5AFF
		beq Checked15
		lda [FAILED_STEP]:24
		bne Checked15
		lda 15
		sta [FAILED_STEP]:24
Checked15:
		lda 0x336B
		sta [VIA_AB + ORB]:24
		xba
		lda [DEVICE_ROM + 0x3FF]:24
		cmp 0x6BFF
		beq Checked16
		lda [FAILED_STEP]:24
		bne Checked16
		lda 16
		sta [FAILED_STEP]:24
Checked16:

		; 17 and 18: two INCs of AB's ports: a read of both bytes and a write of both.
		lda 0x40FF
		sta [VIA_AB + ORB]:24
		inc [VIA_AB & 0xFFFF]
		inc [VIA_AB & 0xFFFF]
		lda [VIA_AB + ORB]:24
		cmp 0x4101
		beq Checked17
		lda [FAILED_STEP]:24
		bne Checked17
		lda 17
		sta [FAILED_STEP]:24
Checked17:
		lda 0x40FF
		sta [VIA_AB + ORB]:24
		xba
		inc [VIA_AB & 0xFFFF]
		inc [VIA_AB & 0xFFFF]
		lda [VIA_AB + ORB]:24
		cmp 0x4101
		beq Checked18
		lda [FAILED_STEP]:24
		bne Checked18
		lda 18
		sta [FAILED_STEP]:24
Checked18:

		lda [FAILED_STEP]:24
		beq Passed
		ora FAILED
		bra Report
Passed:
		lda PASSED
Report:
		sep m
		.width A, 8
		sta [PROCESS_ID]:24
Stopped:
		stp
		bra Stopped
