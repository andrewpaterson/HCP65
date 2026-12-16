; The copies a satellite makes for MPU0 in its NMI handler (KernalCopyShare.h, BlitterSharingPlan.txt A3 and A4).
;
; Start.asm's KernalNmiTick comes here once no source of its NMI is left, if the processor has a board (gbKernalCopies),
; and this goes back to it.  It makes the jobs in MPU0's ring to this processor until there are no more, or one of this
; processor's own devices is interrupting: an interrupt waits for a job, never for two, and the jobs left wait for MPU0's
; next signal.  Between two jobs a source of the NMI's that has latched is seen to first, so no tick is lost.
;
; Nothing goes on the stack (S can be the process's, whose bank 0 is in main memory).  NMIs are masked, so nothing comes
; here twice: one direct page is enough, and keeps X and Y, which the interrupted code may have 8 bits wide (their high
; bytes are 0 then, and its P comes back with the RTI).  The job is copied into the page first, as main memory can't be
; read while the board is copying.

REGISTER_INTERRUPTS_LOW		= 0x100000	; Devices 1 to 7, D1 to D7: 0 is interrupting.
REGISTER_INTERRUPTS_HIGH	= 0x100002	; Devices 16 to 19, D0 to D3.
KERNAL_NMI_STATE			= 0x100007
KERNAL_NMI_SOURCES			= 0x0F

KERNAL_NMI_COPIES_PAGE		= 0xC140	; KernalCopyShare.h's.
N_X				= 0			; X, Y and D as they were.
N_Y				= 2
N_D				= 4
N_DONE			= 6			; The ring's uiDone, then the one after it.
N_BEGUN			= 7
N_QUEUE			= 8			; KERNAL_NMI_COPIES_QUEUE,
N_BLITTER		= 12		; KERNAL_NMI_COPIES_BLITTER
N_GRAPHICS		= 16		; and KERNAL_NMI_COPIES_GRAPHICS.
N_BOARD			= 20		; The job's of them.
N_STOP			= 24		; The count's stop.
N_LOW			= 26		; Where offsets go on the Graphics Board: their low bytes
N_HIGH			= 30		; and their high bytes.
N_JOB			= 34		; The job: KernalDriver.h's SKernalCopyRows.
J_DEST			= N_JOB + 0
J_SOURCE		= N_JOB + 4
J_DEST_STRIDE	= N_JOB + 8
J_SOURCE_STRIDE	= N_JOB + 10
J_ROWS			= N_JOB + 12
J_COUNT			= N_JOB + 14
J_TRANSPARENT	= N_JOB + 16
J_START			= N_JOB + 18
J_SOURCE_STEP	= N_JOB + 20
J_REMAINDER		= N_JOB + 22
J_STEP			= N_JOB + 24
J_DENOMINATOR	= N_JOB + 26
J_PLAIN_SIZE	= 20		; As much of it as plain rows use.
J_SIZE			= 28
J_HIGH			= J_DEST	; An offsets job's: its high bytes.

Q_WRITE			= 0			; SKernalCopyQueue.
Q_TAKEN			= 1
Q_BEGUN			= 2
Q_DONE			= 3
Q_JOBS			= 8
Q_JOBS_MASK		= 3			; KERNAL_COPY_JOBS of them, KERNAL_COPY_JOB_SIZE (32) bytes each.

BLITTER_FLAGS				= 0x00
BLITTER_TRANSPARENT_COLOUR	= 0x02
BLITTER_DEST				= 0x04
BLITTER_START				= 0x07
BLITTER_SOURCE				= 0x08
BLITTER_COUNT				= 0x0C
BLITTER_COUNT_STOP			= 0x0E
BLITTER_OPAQUE				= 0x40
BLITTER_TRANSPARENT			= 0x41
GRAPHICS_COUNT_MASK			= 0x7FFF
GRAPHICS_OFFSETS_LOW		= 0x7C00	; KernalDriver.h's, from the registers,
GRAPHICS_OFFSETS_HIGH		= 0x8000	; and the high bytes' from the low ones'.


		.section text.KernalNmiCopies, keep
		.global _KernalNmiCopies
_KernalNmiCopies:
		rep (m, x)
		.width (A, X), 16
		txa
		sta [KERNAL_NMI_COPIES_PAGE + N_X]:24
		tya
		sta [KERNAL_NMI_COPIES_PAGE + N_Y]:24
		tdc
		sta [KERNAL_NMI_COPIES_PAGE + N_D]:24
		lda KERNAL_NMI_COPIES_PAGE
		tcd

		; The next job, if there is one and no device is interrupting.  It is begun before MPU0's taking it back is looked
		; for, as MPU0 takes it back before it looks whether it is begun: one of them always sees the other, so no job is
		; made twice.  If both do this one leaves it, and says so.
CopiesNext:
		.width (A, X), 16
		sep m
		ldy Q_DONE
		lda [[D + N_QUEUE]:24 + Y]
		ldy Q_WRITE
		cmp [[D + N_QUEUE]:24 + Y]
		beq CopiesNone
		sta [D + N_DONE]
		inc A
		sta [D + N_BEGUN]
		lda [REGISTER_INTERRUPTS_LOW]:24
		ora 0x01
		cmp 0xFF
		bne CopiesNone
		lda [REGISTER_INTERRUPTS_HIGH]:24
		ora 0xF0
		cmp 0xFF
		bne CopiesNone
		lda [D + N_BEGUN]
		ldy Q_BEGUN
		sta [[D + N_QUEUE]:24 + Y]
		ldy Q_TAKEN
		lda [[D + N_QUEUE]:24 + Y]
		beq CopiesJob
		lda [D + N_DONE]
		ldy Q_BEGUN
		sta [[D + N_QUEUE]:24 + Y]
CopiesNone:
		.width A, 8
		.width X, 16
		rep m
		ldx [D + N_X]
		ldy [D + N_Y]
		lda [D + N_D]
		tcd
		sep m
		jml KernalNmiRestore

		; The job into the page, a word at a time: of plain rows only what they use, with no denominator.
CopiesJob:
		.width A, 8
		.width X, 16
		rep m
		lda [D + N_DONE]
		and Q_JOBS_MASK
		asl A
		asl A
		asl A
		asl A
		asl A
		clc
		adc Q_JOBS
		tay
		ldx 0
CopiesIn:
		.width (A, X), 16
		lda [[D + N_QUEUE]:24 + Y]
		sta [D + N_JOB + X]
		iny
		iny
		inx
		inx
		cpx J_PLAIN_SIZE
		bne CopiesIn
		lda [D + J_START]
		beq CopiesPlain
CopiesInMore:
		.width (A, X), 16
		lda [[D + N_QUEUE]:24 + Y]
		sta [D + N_JOB + X]
		iny
		iny
		inx
		inx
		cpx J_SIZE
		bne CopiesInMore
		bra CopiesRows
CopiesPlain:
		.width (A, X), 16
		sta [D + J_DENOMINATOR]
CopiesRows:
		.width (A, X), 16

		; The job's board: the Graphics Board's if its count doesn't start at 0.
		lda [D + J_ROWS]
		bne CopiesBoard
		jmp CopiesOffsets
CopiesBoard:
		.width (A, X), 16
		lda [D + N_BLITTER]
		ldx [D + N_BLITTER + 2]
		ldy [D + J_START]
		beq CopiesCount
		lda [D + N_GRAPHICS]
		ldx [D + N_GRAPHICS + 2]
CopiesCount:
		.width (A, X), 16
		sta [D + N_BOARD]
		stx [D + N_BOARD + 2]

		; Once: the count's start and stop (the start plus the count, wrapping at 32768), the transparent colour and the
		; Flags.
		tya
		ldy BLITTER_COUNT
		sta [[D + N_BOARD]:24 + Y]
		clc
		adc [D + J_COUNT]
		and GRAPHICS_COUNT_MASK
		sta [D + N_STOP]
		ldy BLITTER_COUNT_STOP
		sta [[D + N_BOARD]:24 + Y]
		sep m
		lda [D + J_TRANSPARENT + 1]
		bne CopiesOpaque
		ldy BLITTER_TRANSPARENT_COLOUR
		lda [D + J_TRANSPARENT]
		sta [[D + N_BOARD]:24 + Y]
		lda BLITTER_TRANSPARENT
		bra CopiesFlags
CopiesOpaque:
		.width A, 8
		lda BLITTER_OPAQUE
CopiesFlags:
		.width A, 8
		ldy BLITTER_FLAGS
		sta [[D + N_BOARD]:24 + Y]
		rep m

		; Each row as KernalCopy.asm's KernalMainCopyRows makes it: its source and destination, Start, and the wait for
		; the count to reach the stop.
CopiesRow:
		.width (A, X), 16
		ldy BLITTER_SOURCE
		lda [D + J_SOURCE]
		sta [[D + N_BOARD]:24 + Y]
		iny
		lda [D + J_SOURCE + 1]
		sta [[D + N_BOARD]:24 + Y]
		ldy BLITTER_DEST
		lda [D + J_DEST]
		sta [[D + N_BOARD]:24 + Y]
		iny
		lda [D + J_DEST + 1]
		sta [[D + N_BOARD]:24 + Y]
		sep m
		ldy BLITTER_START
		sta [[D + N_BOARD]:24 + Y]
		rep m
		ldy BLITTER_COUNT
CopiesWait:
		.width (A, X), 16
		lda [[D + N_BOARD]:24 + Y]
		cmp [D + N_STOP]
		bne CopiesWait
		lda [D + J_DEST]
		clc
		adc [D + J_DEST_STRIDE]
		sta [D + J_DEST]
		bcc CopiesDestBank
		inc [D + J_DEST + 2]
CopiesDestBank:
		.width (A, X), 16
		lda [D + J_SOURCE]
		clc
		adc [D + J_SOURCE_STRIDE]
		sta [D + J_SOURCE]
		lda [D + J_DENOMINATOR]
		beq CopiesMore

		; A scaled row's: the remainder, which can pass 65535, and the source a step on when it passes the denominator.
		lda [D + J_REMAINDER]
		clc
		adc [D + J_STEP]
		bcs CopiesStep
		cmp [D + J_DENOMINATOR]
		bcc CopiesRemainder
CopiesStep:
		.width (A, X), 16
		sec
		sbc [D + J_DENOMINATOR]
		sta [D + J_REMAINDER]
		lda [D + J_SOURCE]
		clc
		adc [D + J_SOURCE_STEP]
		sta [D + J_SOURCE]
		bra CopiesMore
CopiesRemainder:
		.width (A, X), 16
		sta [D + J_REMAINDER]
CopiesMore:
		.width (A, X), 16
		dec [D + J_ROWS]
		beq CopiesDone
		jmp CopiesRow
CopiesDone:
		.width (A, X), 16

		; It is done.  A source of the NMI's that has latched meanwhile is Start.asm's, which comes back here.
		sep m
		lda [D + N_BEGUN]
		ldy Q_DONE
		sta [[D + N_QUEUE]:24 + Y]
		lda [KERNAL_NMI_STATE]:24
		and KERNAL_NMI_SOURCES
		rep m
		bne CopiesSource
		jmp CopiesNext

		; Offsets for the Graphics Board, two at a time from the last: their low bytes' and their high bytes' places there,
		; and the high bytes in main memory.
CopiesOffsets:
		.width (A, X), 16
		lda [D + N_GRAPHICS]
		clc
		adc [D + J_START]
		sta [D + N_LOW]
		lda [D + N_GRAPHICS + 2]
		adc 0
		sta [D + N_LOW + 2]
		lda [D + N_LOW]
		clc
		adc GRAPHICS_OFFSETS_LOW
		sta [D + N_LOW]
		lda [D + N_LOW + 2]
		adc 0
		sta [D + N_LOW + 2]
		lda [D + N_LOW]
		clc
		adc GRAPHICS_OFFSETS_HIGH
		sta [D + N_HIGH]
		lda [D + N_LOW + 2]
		adc 0
		sta [D + N_HIGH + 2]
		lda [D + J_SOURCE]
		clc
		adc [D + J_SOURCE_STRIDE]
		sta [D + J_HIGH]
		lda [D + J_SOURCE + 2]
		adc 0
		sta [D + J_HIGH + 2]
		ldy [D + J_COUNT]
		dey
		dey
CopiesOffset:
		.width (A, X), 16
		lda [[D + J_SOURCE]:24 + Y]
		sta [[D + N_LOW]:24 + Y]
		lda [[D + J_HIGH]:24 + Y]
		sta [[D + N_HIGH]:24 + Y]
		dey
		dey
		bpl CopiesOffset
		bra CopiesDone
CopiesSource:
		.width (A, X), 16
		ldx [D + N_X]
		ldy [D + N_Y]
		lda [D + N_D]
		tcd
		sep m
		jml KernalNmiSources
