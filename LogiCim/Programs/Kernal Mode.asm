; Tests kernal mode and user mode on the Processor Board: a process started with an RTI, its COPs, a BRK in a handler, two
; RTIs one after the other, a process's own RTI, bank 0 let go and claimed, and the instruction count, for LogiCim's
; tests of the machines.  It needs the Memory Board in socket 18, for the process's memory.
;
; It copies itself to MPU RAM and goes on there once the Native Latch is set.  The process is ID $F0: its bank 0 is main
; memory's bank $40 and its bank 1, with its code, $41.
;
; The Process ID is PASSED at the end, or FAILED plus the last step that went wrong.  The kernal's variables are in bank
; 2, which is its own whether or not it has claimed bank 0.


		.include "Registers.inc"

BANK_CLAIM			= 0x100004
INTERRUPT_DEPTH		= 0x100009
WINDOWS				= 0x108000			; Main memory's, two registers.
INSTRUCTION_COUNT	= 0x10000C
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
BRKS				= 0x020002

MEMORY_BOARD_RUNS	= 0x04				; DEVICE_RESET_16_19's bit for socket 18.


		.section rodata.NativeVectors, at 0xFFE4, keep
		.word Cop					; $FFE4 COP
		.word Brk					; $FFE6 BRK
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
		ldx 0x5F
CopyLast:
		lda [0x008200 + X]:24
		sta [RAM_COPY + 0x8200 + X]:24
		dex
		bpl CopyLast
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
		sta [BRKS]:24

		; Main memory's windows: the Memory Board's is the second, and no other socket has it.
		lda 0x60
		sta [WINDOWS]:24
		lda 0xAF
		sta [WINDOWS + 1]:24
		lda MEMORY_BOARD_RUNS
		sta [DEVICE_RESET_16_19]:24
		lda PROCESS
		sta [PROCESS_ID]:24

		; 1: the reset's vector counted one.
		lda [INTERRUPT_DEPTH]:24
		cmp 1
		beq Checked1
		lda 1
		sta [FAILED_STEP]:24
Checked1:

		; The process's pages, its vectors and its code.
		lda PROCESS_BANK_0 >> 16
		sta [REMAP_PAGE]:24
		lda PROCESS_BANK_1 >> 16
		sta [REMAP_PAGE + 1]:24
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

		; 2: main memory and MPU RAM's bank 0 are two memories.
		lda 0x11
		sta [0x000200]:24
		lda 0x22
		sta [PROCESS_BANK_0 + 0x0200]:24
		lda [0x000200]:24
		cmp 0x11
		beq Checked2
		lda 2
		sta [FAILED_STEP]:24
Checked2:

		; 3: bank 0 is claimed at reset, and let go its data is the process's but its code isn't.
		lda [BANK_CLAIM]:24
		and 1
		cmp 1
		beq Checked3
		lda 3
		sta [FAILED_STEP]:24
Checked3:
		lda 0
		sta [BANK_CLAIM]:24
		lda [BANK_CLAIM]:24
		and 1
		cmp 0
		beq Checked4
		lda 4
		sta [FAILED_STEP]:24
Checked4:
		lda [0x000200]:24
		cmp 0x22
		beq Checked5
		lda 5
		sta [FAILED_STEP]:24
Checked5:
		lda 0x33
		sta [0x000201]:24
		lda 0x5C
		pha
		lda [PROCESS_BANK_0 + KERNAL_STACK]:24
		cmp 0x5C
		beq Checked6
		lda 6
		sta [FAILED_STEP]:24
Checked6:
		pla
		cmp 0x5C
		beq Checked7
		lda 7
		sta [FAILED_STEP]:24
Checked7:
		lda 1
		sta [BANK_CLAIM]:24
		lda [PROCESS_BANK_0 + 0x0201]:24
		cmp 0x33
		beq Checked8
		lda 8
		sta [FAILED_STEP]:24
Checked8:
		lda [0x000200]:24
		cmp 0x11
		beq Checked9
		lda 9
		sta [FAILED_STEP]:24
Checked9:

		; 10: the instructions between two reads of the count: the store, five NOPs and the read.
		lda [INSTRUCTION_COUNT]:24
		sta [0x000202]:24
		nop
		nop
		nop
		nop
		nop
		lda [INSTRUCTION_COUNT]:24
		sec
		sbc [0x000202]:24
		cmp 7
		beq Checked10
		lda 10
		sta [FAILED_STEP]:24
Checked10:

		; The process starts with an RTI from a frame on its own stack: 8 bit registers and no interrupts.
		lda 1
		sta [PROCESS_BANK_0 + PROCESS_STACK]:24
		lda PROCESS_CODE >> 8
		sta [PROCESS_BANK_0 + PROCESS_STACK - 1]:24
		lda PROCESS_CODE & 0xFF
		sta [PROCESS_BANK_0 + PROCESS_STACK - 2]:24
		lda 0x34
		sta [PROCESS_BANK_0 + PROCESS_STACK - 3]:24
		lda 0
		sta [BANK_CLAIM]:24
		ldx PROCESS_STACK - 4
		txs
		rti


		; A COP from the process.  S is still the process's, and so is bank 0's data, until it is claimed.
Cop:
		.width A, 8
		.width A, 8
		rep x
		.width X, 16
		tsx
		cpx PROCESS_STACK - 4
		beq CopFrame
		lda 11
		sta [FAILED_STEP]:24
CopFrame:
		ldx KERNAL_STACK
		txs
		lda 1
		sta [BANK_CLAIM]:24
		lda [INTERRUPT_DEPTH]:24
		cmp 1
		beq Checked12
		lda 12
		sta [FAILED_STEP]:24
Checked12:
		lda [PROCESS_BANK_0 + PROCESS_STACK]:24
		cmp 1							; The frame's bank.
		beq Checked13
		lda 13
		sta [FAILED_STEP]:24
Checked13:
		lda [COPS]:24
		clc
		adc 1
		sta [COPS]:24
		cmp 2
		beq SecondCop

		; What the process read and wrote.
		lda [PROCESS_BANK_0 + 0x0300]:24
		cmp 0x22
		beq Checked14
		lda 14
		sta [FAILED_STEP]:24
Checked14:
		lda [0x000200]:24
		cmp 0x11
		beq Checked15
		lda 15
		sta [FAILED_STEP]:24
Checked15:

		; An interrupt in this one, on the kernal's stack.
		brk 0
		lda [INTERRUPT_DEPTH]:24
		cmp 1
		beq Checked16
		lda 16
		sta [FAILED_STEP]:24
Checked16:

		; Then one just before the RTI, on the process's stack: two RTIs, one after the other.
		lda 0
		sta [BANK_CLAIM]:24
		ldx PROCESS_STACK - 4
		txs
		brk 0
		rti


SecondCop:
		.width A, 8
		lda [PROCESS_BANK_0 + 0x0301]:24
		cmp 0x88
		beq Checked17
		lda 17
		sta [FAILED_STEP]:24
Checked17:
		lda [BRKS]:24
		cmp 2
		beq Checked18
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
		sta [PROCESS_ID]:24
Stopped:
		stp
		bra Stopped


		; A BRK in kernal mode: two deep.
Brk:
		.width A, 8
		lda [INTERRUPT_DEPTH]:24
		cmp 2
		beq BrkDepth
		lda 19
		sta [FAILED_STEP]:24
BrkDepth:
		lda [BRKS]:24
		clc
		adc 1
		sta [BRKS]:24
		rti


		; What the process runs, in its bank 1, in user mode.
		.section text.Process, at PROCESS_CODE, keep
Process:
		.width (A, X), 8
		lda [0x000200]:24
		sta [0x000300]:24
		cop 0

		; Its own RTI, to itself: it is still in user mode, and the next COP is one deep.
		phk
		pea ProcessOn
		php
		rti
ProcessOn:
		.width (A, X), 8
		lda 0x88
		sta [0x000301]:24
		cop 0
		stp
ProcessEnd:
