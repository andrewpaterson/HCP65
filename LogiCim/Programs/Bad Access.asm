; Tests the Bad Access board on the Processor Board, for LogiCim's tests of the machines: a process's write to a bank it
; hasn't interrupts and shows in register 1, and nothing else does.  It needs the Memory Board in socket 18, for the
; process's memory.
;
; It copies itself to MPU RAM and goes on there once the Native Latch is set.  The process is ID $F0: its bank 0 is main
; memory's bank $40 and its bank 1, with its code, $41.  It hasn't banks 2 and 3.  Its banks 4 to 11 are main memory's
; $01, $02, $04 to $80, one line of KA16 to KA23 high in each: there is no memory in most of them, but it has them.
;
; The Process ID is PASSED at the end, or FAILED plus the last step that went wrong.


		.include "Registers.inc"

BAD_ACCESS			= 0x100001			; D0 is 0 once there has been one.  Writing it clears it.
BANK_CLAIM			= 0x100004
WINDOWS				= 0x108000			; Main memory's, two registers.
REMAP_PAGE			= 0x07F000
PROCESS				= 0xF0
PROCESS_BANK_0		= 0x400000
PROCESS_BANK_1		= 0x410000
KERNAL_STACK		= 0xBFFF
PROCESS_STACK		= 0xEFFF
PROCESS_CODE		= 0x8400
RAM_COPY			= 0x080000			; Where MPU RAM is before the Native Latch, and ROM after it.

FAILED_STEP			= 0x020000
COPS				= 0x020001
IRQS				= 0x020002

MEMORY_BOARD_RUNS	= 0x04				; DEVICE_RESET_16_19's bit for socket 18.


		.section rodata.NativeVectors, at 0xFFE4, keep
		.word Cop					; $FFE4 COP
		.word Stopped				; $FFE6 BRK
		.word Stopped				; $FFE8 ABORT
		.word Stopped				; $FFEA NMI
		.word 0						; $FFEC
		.word Irq					; $FFEE IRQ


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

		; MPU ROM is slow, so the copy to MPU RAM runs from there.  Going native swaps the two, and they have the same here.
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
		lda 0
		sta [FAILED_STEP]:24
		sta [COPS]:24
		sta [IRQS]:24

		; Main memory's windows: the Memory Board's is the second, and no other socket has it.
		lda 0x60
		sta [WINDOWS]:24
		lda 0xAF
		sta [WINDOWS + 1]:24
		lda MEMORY_BOARD_RUNS
		sta [DEVICE_RESET_16_19]:24
		lda PROCESS
		sta [PROCESS_ID]:24

		; 1: the reset left the flag clear.
		lda [BAD_ACCESS]:24
		and 1
		bne Checked1
		lda 1
		sta [FAILED_STEP]:24
Checked1:

		; The process's banks, its vectors and its code.
		lda PROCESS_BANK_0 >> 16
		sta [REMAP_PAGE]:24
		lda PROCESS_BANK_1 >> 16
		sta [REMAP_PAGE + 1]:24
		lda 0
		sta [REMAP_PAGE + 2]:24
		sta [REMAP_PAGE + 3]:24
		ldx 0
		lda 1
MapBank:
		sta [REMAP_PAGE + 4 + X]:24
		inx
		asl A
		bne MapBank
		ldx 0x1F
CopyProcessVectors:
		lda [0x00FFE0 + X]:24
		sta [PROCESS_BANK_0 + 0xFFE0 + X]:24
		dex
		bpl CopyProcessVectors
		ldx ProcessEnd - Process - 1
CopyProcess:
		lda [RAM_COPY + PROCESS_CODE + X]:24
		sta [PROCESS_BANK_1 + PROCESS_CODE + X]:24
		dex
		bpl CopyProcess

		; 2: the kernal's own writes aren't flagged, to its bank 0 and to one the process hasn't.
		sta [0x000200]:24
		sta [0x021234]:24
		nop
		nop
		lda [BAD_ACCESS]:24
		and 1
		bne Checked2
		lda 2
		sta [FAILED_STEP]:24
Checked2:

		; The process starts with an RTI from a frame on its own stack: 8 bit registers, and interrupts on.
		lda 1
		sta [PROCESS_BANK_0 + PROCESS_STACK]:24
		lda PROCESS_CODE >> 8
		sta [PROCESS_BANK_0 + PROCESS_STACK - 1]:24
		lda PROCESS_CODE & 0xFF
		sta [PROCESS_BANK_0 + PROCESS_STACK - 2]:24
		lda 0x30
		sta [PROCESS_BANK_0 + PROCESS_STACK - 3]:24
		lda 0
		sta [BANK_CLAIM]:24
		ldx PROCESS_STACK - 4
		txs
		rti


		; A COP from the process, to have what it did looked at.  Nothing here uses the stack, which is still the process's.
Cop:
		.width (A, X), 8
		lda [COPS]:24
		clc
		adc 1
		sta [COPS]:24
		cmp 2
		beq SecondCop
		bcs ThirdCop

		; 3: nothing the process has done yet was flagged.
		lda [IRQS]:24
		beq Checked3
		lda 3
		sta [FAILED_STEP]:24
Checked3:
		rti

		; 4: its write to a bank it hasn't interrupted once.
SecondCop:
		.width A, 8
		lda [IRQS]:24
		cmp 1
		beq Checked4
		lda 4
		sta [FAILED_STEP]:24
Checked4:
		rti

		; 5: with interrupts off its write didn't.
ThirdCop:
		.width A, 8
		lda [IRQS]:24
		cmp 1
		beq Checked5
		lda 5
		sta [FAILED_STEP]:24
Checked5:

		; 6: the flag waited in register 1 for it.
		lda [BAD_ACCESS]:24
		and 1
		beq Checked6
		lda 6
		sta [FAILED_STEP]:24
Checked6:

		; 7: until the register is written.
		sta [BAD_ACCESS]:24
		lda [BAD_ACCESS]:24
		and 1
		bne Checked7
		lda 7
		sta [FAILED_STEP]:24
Checked7:
		lda [FAILED_STEP]:24
		beq Passed
		ora FAILED
		bra Report
Passed:
		lda PASSED
Report:
		sta [PROCESS_ID]:24
Stopped:
		stp
		bra Stopped


		; The bad access' interrupt, counted.
Irq:
		.width (A, X), 8
		pha
		lda [IRQS]:24
		clc
		adc 1
		sta [IRQS]:24

		; 8: register 1 says what it is.
		lda [BAD_ACCESS]:24
		and 1
		beq Checked8
		lda 8
		sta [FAILED_STEP]:24
Checked8:

		; 9: and not once it is written.
		lda 0
		sta [BAD_ACCESS]:24
		lda [BAD_ACCESS]:24
		and 1
		bne Checked9
		lda 9
		sta [FAILED_STEP]:24
Checked9:
		pla
		rti


		; What the process runs, in its bank 1, in user mode.
		.section text.Process, at PROCESS_CODE, keep
Process:
		.width (A, X), 8

		; Nothing here is a bad access: writes to each of its banks, and reads of one it hasn't.
		lda 0x44
		sta [0x000300]:24
		sta [0x010300]:24
		sta [0x040300]:24
		sta [0x050300]:24
		sta [0x060300]:24
		sta [0x070300]:24
		sta [0x080300]:24
		sta [0x090300]:24
		sta [0x0A0300]:24
		sta [0x0B0300]:24
		pha
		lda [0x021234]:24
		lda [0x031234]:24
		sta [0x000301]:24
		lda [0x021234]:24
		pla
		nop
		nop
		cop 0

		; One is.
		sta [0x021234]:24
		nop
		nop
		cop 0

		; And another, with interrupts off.
		sei
		sta [0x031234]:24
		nop
		nop
		cop 0
		stp
ProcessEnd:
