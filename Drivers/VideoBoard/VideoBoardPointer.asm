; The Video Board driver's pointer (VideoBoardPointer.cpp): what is under it kept and it drawn, and what was kept put
; back, a row at a time, as the C++'s loops and copies took 37 lines of a vertical blank's 45 for a move of the arrow in
; 640 by 480 (15 here).  C functions without arguments, m and x 16 bit, D and the data bank kept; what they work on is
; the driver's globals (VideoBoard.h's gpuiVideoPointerFrame ...).  A row's indices and
; palette numbers are copied a word at a time (the odd last one a byte), the image drawn a byte at a time, its 0s not.
; A pointer and Y reach past the end of a bank: [dp],y adds into the bank.  What is kept and the image are in one bank
; of the kernal's main memory, so their rows are moved on in 16 bits.

VIDEO_POINTER_MOST		= 16			; HCP65VideoBoard.h's: the image's rows are this far apart.
VIDEO_NUMBERS_BANKS		= 0x20			; The palette numbers are VIDEO_BOARD_FRAME_SIZE past the indices.

; The frame.
P_FRAME		= 1				; The row's first index (a 4 byte pointer, in the main memory window).
P_NUMBERS	= 5				; Its palette number.
P_UNDER		= 9				; Where the row's indices are kept,
P_KEPT		= 13			; and its palette numbers, just after them.
P_IMAGE		= 17			; The image's row.
P_ROWS		= 21			; The rows still to do.
P_ACROSS	= 23			; The pixels of a row.
P_STRIDE	= 25			; The pixels of a line of the mode.
P_PALETTE	= 27			; The palette number the image is drawn with.
P_SIZE		= 28


		.section text.VideoBoardPointer
		.relax


; extern "C" void VideoPointerPut(void): guiVideoPointerRows rows of guiVideoPointerAcross pixels from
; gpuiVideoPointerFrame, a line of the mode guiVideoPointerStride pixels, kept at gpuiVideoPointerUnder (each row its
; indices, then its palette numbers), then gpuiVideoPointerImage's pixels that aren't 0 drawn over them, with palette
; number guiVideoPointerPalette.
		.global _VideoPointerPut
_VideoPointerPut:
		.width (A, X), 16
		jsr PointerStart
		bcs PointerLeave
PutRow:
		.width (A, X), 16
		ldy 0
		lda [D + P_ACROSS]
		lsr A
		beq PutOdd
		tax
PutWord:
		lda [[D + P_FRAME]:24 + Y]
		sta [[D + P_UNDER]:24 + Y]
		lda [[D + P_NUMBERS]:24 + Y]
		sta [[D + P_KEPT]:24 + Y]
		iny
		iny
		dex
		bne PutWord
PutOdd:
		lda [D + P_ACROSS]
		lsr A
		bcc PutDraw
		sep m
		lda [[D + P_FRAME]:24 + Y]
		sta [[D + P_UNDER]:24 + Y]
		lda [[D + P_NUMBERS]:24 + Y]
		sta [[D + P_KEPT]:24 + Y]
		rep m
PutDraw:
		.width (A, X), 16
		ldy 0
		ldx [D + P_PALETTE]
		sep m
PutPixel:
		lda [[D + P_IMAGE]:24 + Y]
		beq PutNone
		sta [[D + P_FRAME]:24 + Y]
		txa
		sta [[D + P_NUMBERS]:24 + Y]
PutNone:
		iny
		cpy [D + P_ACROSS]
		bne PutPixel
		rep m
		jsr PointerNextRow
		dec [D + P_ROWS]
		bne PutRow

PointerLeave:
		.width (A, X), 16
		tdc
		clc
		adc P_SIZE
		tcs
		pld
		rtl


; extern "C" void VideoPointerRestore(void): what VideoPointerPut kept at gpuiVideoPointerUnder put back, the same
; rows from gpuiVideoPointerFrame (gpuiVideoPointerImage isn't read).
		.global _VideoPointerRestore
_VideoPointerRestore:
		.width (A, X), 16
		jsr PointerStart
		bcs PointerLeave
RestoreRow:
		.width (A, X), 16
		ldy 0
		lda [D + P_ACROSS]
		lsr A
		beq RestoreOdd
		tax
RestoreWord:
		lda [[D + P_UNDER]:24 + Y]
		sta [[D + P_FRAME]:24 + Y]
		lda [[D + P_KEPT]:24 + Y]
		sta [[D + P_NUMBERS]:24 + Y]
		iny
		iny
		dex
		bne RestoreWord
RestoreOdd:
		lda [D + P_ACROSS]
		lsr A
		bcc RestoreNext
		sep m
		lda [[D + P_UNDER]:24 + Y]
		sta [[D + P_FRAME]:24 + Y]
		lda [[D + P_KEPT]:24 + Y]
		sta [[D + P_NUMBERS]:24 + Y]
		rep m
RestoreNext:
		.width (A, X), 16
		jsr PointerNextRow
		dec [D + P_ROWS]
		bne RestoreRow
		bra PointerLeave


; The frame made below the caller's return address and the globals read into it, D at it.  Carry set if there are no
; rows or no pixels in them: the frame is made all the same, for PointerLeave.
PointerStart:
		.width (A, X), 16
		ply
		phd
		tsc
		sec
		sbc P_SIZE
		tcs
		tcd
		phy
		lda [_gpuiVideoPointerFrame]:24
		sta [D + P_FRAME]
		sta [D + P_NUMBERS]
		lda [_gpuiVideoPointerFrame + 2]:24
		sta [D + P_FRAME + 2]
		clc
		adc VIDEO_NUMBERS_BANKS
		sta [D + P_NUMBERS + 2]
		lda [_gpuiVideoPointerUnder + 2]:24
		sta [D + P_UNDER + 2]
		sta [D + P_KEPT + 2]
		lda [_gpuiVideoPointerImage]:24
		sta [D + P_IMAGE]
		lda [_gpuiVideoPointerImage + 2]:24
		sta [D + P_IMAGE + 2]
		lda [_guiVideoPointerStride]:24
		sta [D + P_STRIDE]
		lda [_guiVideoPointerPalette]:24
		sta [D + P_PALETTE]
		lda [_guiVideoPointerRows]:24
		sta [D + P_ROWS]
		beq PointerNone
		lda [_guiVideoPointerAcross]:24
		sta [D + P_ACROSS]
		beq PointerNone
		lda [_gpuiVideoPointerUnder]:24
		sta [D + P_UNDER]
		clc
		adc [D + P_ACROSS]
		sta [D + P_KEPT]
		clc
		rts
PointerNone:
		.width (A, X), 16
		sec
		rts


; The frame's pointers moved on to the next row.
PointerNextRow:
		.width (A, X), 16
		clc
		lda [D + P_FRAME]
		adc [D + P_STRIDE]
		sta [D + P_FRAME]
		sta [D + P_NUMBERS]
		bcc NextKept
		inc [D + P_FRAME + 2]
		inc [D + P_NUMBERS + 2]
NextKept:
		lda [D + P_KEPT]
		clc
		adc [D + P_ACROSS]
		sta [D + P_UNDER]
		clc
		adc [D + P_ACROSS]
		sta [D + P_KEPT]
		lda [D + P_IMAGE]
		clc
		adc VIDEO_POINTER_MOST
		sta [D + P_IMAGE]
		rts
