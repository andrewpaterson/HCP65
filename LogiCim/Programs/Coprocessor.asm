; What coprocessor 0 runs in Coprocessor Board Run.asm's test, from its own memory, bank 0 of which this image is.
;
; It writes to both of its memory's chips and reads them back, then tells the main processor by reading the address that
; interrupts it.  It goes on writing until the main processor has written to its memory, so it's likely to be stopped in a
; write, then tells the main processor again.  If a byte is wrong it stops without telling it.


FIRST_CHIP			= 0x050010		; In each of the memory's 512KB chips.
SECOND_CHIP			= 0x0A0010
INTERRUPT			= 0x0FFFFF		; The Coprocessor Support tells the main processor of a read here.

WORK				= 0x0300		; Written for as long as it waits.
MAILBOX				= 0x0310		; The main processor writes GO here.
RESULT				= 0x0311		; What it has done.
GO					= 0x34
CHECKED				= 0x12			; Results.
ANSWERED			= 0x56
WRONG				= 0xEE


		.section text.Start, at 0x8000, keep
Start:
		.width (A, X), 8
		sei
		cld
		lda 0x3C
		sta [FIRST_CHIP]:24
		lda 0xC3
		sta [SECOND_CHIP]:24
		lda [FIRST_CHIP]:24
		cmp 0x3C
		bne Wrong
		lda [SECOND_CHIP]:24
		cmp 0xC3
		bne Wrong
		lda CHECKED
		sta [RESULT]
		lda [INTERRUPT]:24

Wait:
		lda 0x77
		sta [WORK]
		sta [WORK + 1]
		sta [WORK + 2]
		lda [MAILBOX]
		cmp GO
		bne Wait

		lda ANSWERED
		sta [RESULT]
		lda [INTERRUPT]:24
Stopped:
		stp
		bra Stopped

Wrong:
		lda WRONG
		sta [RESULT]
		bra Stopped


		.section rodata.EmulationVectors, at 0xFFF4, keep
		.word Stopped				; $FFF4 COP
		.word 0						; $FFF6
		.word Stopped				; $FFF8 ABORT
		.word Stopped				; $FFFA NMI
		.word Start					; $FFFC RESET
		.word Stopped				; $FFFE IRQ and BRK
