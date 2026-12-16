; The kernal's copies in main memory (KernalDriver.h's KernalMainCopy): a Blitter Board's if there is one and the copy is
; long enough to be worth its registers being written, the processor's if not.
;
; A C function with the W65C816 compiler's register arguments (CppCompilerLib/W65C816.txt): the destination in A (low
; word) and X (bank), the count in Y, and the source then the transparent colour above the return address.  Only the
; register entry is here, so it can't be called through a pointer.  m and x are 16 bit on entry and on return; D and DBR
; are kept.  The pointers are in a direct page frame on the stack, so the bytes are [D + n] long indirect.

; The fewest bytes a Blitter Board is given, of each kind of copy: under them the processor is quicker.
COPY_BOARD_LEAST_OPAQUE			= 15
COPY_BOARD_LEAST_TRANSPARENT	= 9

; The Blitter Board's registers (Drivers/BlitterBoard/BlitterBoard.h) and its Flags for the two kinds of copy.
BLITTER_FLAGS				= 0x00
BLITTER_TRANSPARENT_COLOUR	= 0x02
BLITTER_DEST				= 0x04
BLITTER_START				= 0x07
BLITTER_SOURCE				= 0x08
BLITTER_COUNT				= 0x0C
BLITTER_COUNT_STOP			= 0x0E
BLITTER_OPAQUE				= 0x40
BLITTER_TRANSPARENT			= 0x41

COPY_OPAQUE					= 0xFFFF	; KERNAL_COPY_OPAQUE.
COPY_MOST					= 0x1000	; KERNAL_MAIN_COPY_MOST: a longer copy is refused (nothing is copied).

; The frame.
C_BOARD			= 1			; The board's registers (a 4 byte pointer), 0 if there is none.
C_COUNT			= 5
C_DEST			= 7			; A 4 byte pointer.
C_PUSHED		= 10		; What is pushed after the caller's D.
C_SOURCE		= 16		; A 4 byte pointer: the first argument above the return address.
C_TRANSPARENT	= 20


		.section text.KernalCopy
		.relax


; void KernalMainCopy(uint8* puiDest, const uint8* puiSource, uint16 uiCount, uint16 uiTransparent)
		.global _KernalMainCopy__FPhPKhjj.axssy
_KernalMainCopy__FPhPKhjj.axssy:
		.width (A, X), 16
		phd
		phx
		pha
		phy
		lda [_gpuiKernalBlitter + 2]:24
		pha
		lda [_gpuiKernalBlitter]:24
		pha
		tsc
		tcd
		lda [D + C_COUNT]
		beq CopyDone
		cmp COPY_MOST + 1
		bcs CopyDone
		lda [D + C_BOARD]
		ora [D + C_BOARD + 2]
		beq CopyProcessor
		lda [D + C_TRANSPARENT]
		cmp COPY_OPAQUE
		beq CopyBoardOpaque
		lda [D + C_COUNT]
		cmp COPY_BOARD_LEAST_TRANSPARENT
		bcc CopyProcessor
		sep m
		ldy BLITTER_TRANSPARENT_COLOUR
		lda [D + C_TRANSPARENT]
		sta [[D + C_BOARD]:24 + Y]
		lda BLITTER_TRANSPARENT
		bra CopyBoard
CopyBoardOpaque:
		.width A, 16
		lda [D + C_COUNT]
		cmp COPY_BOARD_LEAST_OPAQUE
		bcc CopyProcessor
		sep m
		lda BLITTER_OPAQUE

; The board's: its Flags (in A), the count's stop (its start stays 0), the addresses and Start.  It has main memory until
; its count is the stop: only the board is read meanwhile, and the interrupt handlers that would touch main memory are
; put off (gbKernalMainBusBusy).
CopyBoard:
		.width A, 8
		ldy BLITTER_FLAGS
		sta [[D + C_BOARD]:24 + Y]
		ldy BLITTER_COUNT_STOP
		lda [D + C_COUNT]
		sta [[D + C_BOARD]:24 + Y]
		iny
		lda [D + C_COUNT + 1]
		sta [[D + C_BOARD]:24 + Y]
		ldy BLITTER_SOURCE
		lda [D + C_SOURCE]
		sta [[D + C_BOARD]:24 + Y]
		iny
		lda [D + C_SOURCE + 1]
		sta [[D + C_BOARD]:24 + Y]
		iny
		lda [D + C_SOURCE + 2]
		sta [[D + C_BOARD]:24 + Y]
		ldy BLITTER_DEST
		lda [D + C_DEST]
		sta [[D + C_BOARD]:24 + Y]
		iny
		lda [D + C_DEST + 1]
		sta [[D + C_BOARD]:24 + Y]
		iny
		lda [D + C_DEST + 2]
		sta [[D + C_BOARD]:24 + Y]
		lda 1
		sta [_gbKernalMainBusBusy]:24
		ldy BLITTER_START
		sta [[D + C_BOARD]:24 + Y]
CopyWait:
		.width A, 8
		ldy BLITTER_COUNT
		lda [[D + C_BOARD]:24 + Y]
		cmp [D + C_COUNT]
		bne CopyWait
		iny
		lda [[D + C_BOARD]:24 + Y]
		cmp [D + C_COUNT + 1]
		bne CopyWait
		lda 0
		sta [_gbKernalMainBusBusy]:24
		rep m
		bra CopyDone

; The processor's: an opaque copy a word at a time then its odd byte, a transparent one a byte at a time.
CopyProcessor:
		.width (A, X), 16
		ldy 0
		lda [D + C_TRANSPARENT]
		cmp COPY_OPAQUE
		bne CopyTransparent
		lda [D + C_COUNT]
		lsr A
		beq CopyOdd
		tax
CopyWord:
		.width A, 16
		lda [[D + C_SOURCE]:24 + Y]
		sta [[D + C_DEST]:24 + Y]
		iny
		iny
		dex
		bne CopyWord
CopyOdd:
		.width A, 16
		lda [D + C_COUNT]
		lsr A
		bcc CopyDone
		sep m
		lda [[D + C_SOURCE]:24 + Y]
		sta [[D + C_DEST]:24 + Y]
		rep m
		bra CopyDone
CopyTransparent:
		.width A, 16
		ldx [D + C_COUNT]
		sep m
CopyByte:
		.width A, 8
		lda [[D + C_SOURCE]:24 + Y]
		cmp [D + C_TRANSPARENT]
		beq CopyNone
		sta [[D + C_DEST]:24 + Y]
CopyNone:
		.width A, 8
		iny
		dex
		bne CopyByte
		rep m
CopyDone:
		.width (A, X), 16
		tdc
		clc
		adc C_PUSHED
		tcs
		pld
		rtl


; void KernalMainCopyRows(SKernalCopyRows* psRows): board copies of psRows' rows (KernalDriver.h), by the Blitter Board, or
; by the Graphics Board if their count's start isn't 0: the board's Flags, transparent colour and count's start and stop
; once, then for each row its source and destination, Start and the wait.  The addresses are written and the count read a
; word at a time, which is two writes or reads of the board: the middle byte of an address is written twice, and the
; count's high byte is the one there was as its low byte was read.  The block is copied into the direct page frame, worked
; on there, and what changes (the destination, the source and the rows) copied back where it stopped.  The pointer is in A
; and X.
PR_DEST			= 0			; SKernalCopyRows.
PR_SOURCE		= 4
PR_DEST_STRIDE	= 8
PR_SOURCE_STRIDE	= 10
PR_ROWS			= 12
PR_COUNT		= 14
PR_TRANSPARENT	= 16
PR_START		= 18
PR_SOURCE_STEP	= 20
PR_REMAINDER	= 22
PR_STEP			= 24
PR_DENOMINATOR	= 26
PR_SIZE			= 28

P_BOARD			= 1			; The frame: the board's registers,
P_BLOCK			= 5			; the block's copy,
P_LAST			= P_BLOCK + PR_SIZE			; the last source a row can be copied from: a plain row is all in its bank,
P_STOP			= P_LAST + 2				; the count's stop,
P_ROWS			= P_STOP + 2				; the block.
P_RESERVED		= PR_SIZE + 4
P_PUSHED		= 4 + P_RESERVED + 4

Q_DEST			= P_BLOCK + PR_DEST
Q_SOURCE		= P_BLOCK + PR_SOURCE
Q_DEST_STRIDE	= P_BLOCK + PR_DEST_STRIDE
Q_SOURCE_STRIDE	= P_BLOCK + PR_SOURCE_STRIDE
Q_ROWS			= P_BLOCK + PR_ROWS
Q_COUNT			= P_BLOCK + PR_COUNT
Q_TRANSPARENT	= P_BLOCK + PR_TRANSPARENT
Q_START			= P_BLOCK + PR_START
Q_SOURCE_STEP	= P_BLOCK + PR_SOURCE_STEP
Q_REMAINDER		= P_BLOCK + PR_REMAINDER
Q_STEP			= P_BLOCK + PR_STEP
Q_DENOMINATOR	= P_BLOCK + PR_DENOMINATOR
GRAPHICS_COUNT_MASK	= 0x7FFF

		.global _KernalMainCopyRows__FPC15SKernalCopyRows.ax
_KernalMainCopyRows__FPC15SKernalCopyRows.ax:
		.width (A, X), 16
		phd
		phx
		pha
		tsc
		sec
		sbc P_RESERVED
		tcs
		lda [_gpuiKernalBlitter + 2]:24
		pha
		lda [_gpuiKernalBlitter]:24
		pha
		tsc
		tcd

		; The block into the frame, a word at a time.
		ldy PR_SIZE - 2
RowsCopyIn:
		.width (A, X), 16
		lda [[D + P_ROWS]:24 + Y]
		tyx
		sta [D + P_BLOCK + X]
		dey
		dey
		bpl RowsCopyIn
		lda [D + Q_ROWS]
		bne RowsBoard
		brl RowsDone

		; Once: the board, the last source there is room for a row after, the count's start and stop (the start plus the
		; count, wrapping at 32768), the transparent colour and the Flags.
RowsBoard:
		.width (A, X), 16
		lda [D + Q_START]
		beq RowsPlain
		lda [_gpuiKernalGraphics]:24
		sta [D + P_BOARD]
		lda [_gpuiKernalGraphics + 2]:24
		sta [D + P_BOARD + 2]
		lda 0xFFFF
		bra RowsLast
RowsPlain:
		.width (A, X), 16
		sec
		sbc [D + Q_COUNT]
RowsLast:
		.width (A, X), 16
		sta [D + P_LAST]
		ldy BLITTER_COUNT
		lda [D + Q_START]
		sta [[D + P_BOARD]:24 + Y]
		clc
		adc [D + Q_COUNT]
		and GRAPHICS_COUNT_MASK
		sta [D + P_STOP]
		ldy BLITTER_COUNT_STOP
		sta [[D + P_BOARD]:24 + Y]
		sep m
		lda [D + Q_TRANSPARENT + 1]
		bne RowsOpaque
		ldy BLITTER_TRANSPARENT_COLOUR
		lda [D + Q_TRANSPARENT]
		sta [[D + P_BOARD]:24 + Y]
		lda BLITTER_TRANSPARENT
		bra RowsFlags
RowsOpaque:
		.width A, 8
		lda BLITTER_OPAQUE
RowsFlags:
		.width A, 8
		ldy BLITTER_FLAGS
		sta [[D + P_BOARD]:24 + Y]
		rep m

		; Each row that is all in the bank: its source and destination, Start, and the wait for the count to reach the
		; stop.  The board has main memory meanwhile.
RowsNext:
		.width (A, X), 16
		lda [D + P_LAST]
		cmp [D + Q_SOURCE]
		bcs RowsCopy
		brl RowsStopped
RowsCopy:
		.width (A, X), 16
		ldy BLITTER_SOURCE
		lda [D + Q_SOURCE]
		sta [[D + P_BOARD]:24 + Y]
		iny
		lda [D + Q_SOURCE + 1]
		sta [[D + P_BOARD]:24 + Y]
		ldy BLITTER_DEST
		lda [D + Q_DEST]
		sta [[D + P_BOARD]:24 + Y]
		iny
		lda [D + Q_DEST + 1]
		sta [[D + P_BOARD]:24 + Y]
		sep m
		lda 1
		sta [_gbKernalMainBusBusy]:24
		ldy BLITTER_START
		sta [[D + P_BOARD]:24 + Y]
		rep m
		ldy BLITTER_COUNT
RowsWait:
		.width (A, X), 16
		lda [[D + P_BOARD]:24 + Y]
		cmp [D + P_STOP]
		bne RowsWait
		sep m
		lda 0
		sta [_gbKernalMainBusBusy]:24
		rep m

		; The next row: one fewer, and down the picture and the image.
		dec [D + Q_ROWS]
		lda [D + Q_DEST]
		clc
		adc [D + Q_DEST_STRIDE]
		sta [D + Q_DEST]
		bcc RowsDestBank
		inc [D + Q_DEST + 2]
RowsDestBank:
		.width (A, X), 16
		lda [D + Q_START]
		bne RowsGraphics
		lda [D + Q_SOURCE]
		clc
		adc [D + Q_SOURCE_STRIDE]
		sta [D + Q_SOURCE]
		bcs RowsSourceBank
		lda [D + Q_ROWS]
		bne RowsNext
		bra RowsStopped
RowsSourceBank:
		.width (A, X), 16
		inc [D + Q_SOURCE + 2]
		bra RowsStopped

		; A Graphics Board's: in its bank always, and scaled if there is a denominator.  The remainder can pass 65535.
RowsGraphics:
		.width (A, X), 16
		lda [D + Q_SOURCE]
		clc
		adc [D + Q_SOURCE_STRIDE]
		sta [D + Q_SOURCE]
		lda [D + Q_DENOMINATOR]
		beq RowsMore
		lda [D + Q_REMAINDER]
		clc
		adc [D + Q_STEP]
		bcs RowsStep
		cmp [D + Q_DENOMINATOR]
		bcc RowsRemainder
RowsStep:
		.width (A, X), 16
		sec
		sbc [D + Q_DENOMINATOR]
		sta [D + Q_REMAINDER]
		lda [D + Q_SOURCE]
		clc
		adc [D + Q_SOURCE_STEP]
		sta [D + Q_SOURCE]
		bra RowsMore
RowsRemainder:
		.width (A, X), 16
		sta [D + Q_REMAINDER]
RowsMore:
		.width (A, X), 16
		lda [D + Q_ROWS]
		beq RowsStopped
		brl RowsCopy

		; The count's start back to 0, for the plain copies that don't write it.
RowsStopped:
		.width (A, X), 16
		lda [D + Q_START]
		beq RowsDone
		ldy BLITTER_COUNT
		lda 0
		sta [[D + P_BOARD]:24 + Y]

		; What changed back into the block: the destination, the source (they are next to each other) and the rows.
RowsDone:
		.width (A, X), 16
		ldy PR_SOURCE + 2
RowsCopyOut:
		.width (A, X), 16
		tyx
		lda [D + P_BLOCK + X]
		sta [[D + P_ROWS]:24 + Y]
		dey
		dey
		bpl RowsCopyOut
		ldy PR_ROWS
		lda [D + Q_ROWS]
		sta [[D + P_ROWS]:24 + Y]
		tdc
		clc
		adc P_PUSHED
		tcs
		pld
		rtl
