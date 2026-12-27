; Tests that a main memory contention interrupts the processor, with the Blitter Board in device socket 19 and the Memory
; Board in socket 18: the processor reads main memory while the board copies.
;
; It stays in emulation mode in MPU ROM as Processor Board.asm does, with no stack to write: the NMI's handler doesn't
; return.  The Process ID is PASSED at the end, or FAILED plus the step that went wrong.


		.include "Registers.inc"

WINDOWS				= 0x108000			; Main memory's, two registers.
BLITTER				= 0x1E0400
DEST				= BLITTER + 0x04
START				= BLITTER + 0x07
SOURCE				= BLITTER + 0x08
COUNT				= BLITTER + 0x0C
STOP				= BLITTER + 0x0E
MAIN				= 0x400010
BOARDS_RUN			= 0x0C				; DEVICE_RESET_16_19's bits for sockets 18 and 19.
BREAKS				= 0x0F				; The flags of the timer and the three breaks.
CONTENTION			= 0x02				; Break 1's.


		.section text.Start, at 0x8000, keep
Start:
		.width (A, X), 8
		sei
		cld
		lda NMI_DISABLE | NMI_CLEAR
		sta [NMI_STATE]:24
		lda 0x60						; As Device Accesses.inc has them.
		sta [WINDOWS]:24
		lda 0xAF
		sta [WINDOWS + 1]:24
		lda BOARDS_RUN
		sta [DEVICE_RESET_16_19]:24
		ldx 0							; Whether the NMI is expected.
		lda NMI_ENABLE
		sta [NMI_STATE]:24

		; 1: main memory can be read before the copy.
		lda 0x5A
		sta [MAIN]:24
		lda [MAIN]:24
		ldy 1
		cmp 0x5A
		bne Failed

		; 256 bytes, 26us.
		lda 0x40
		sta [BLITTER]:24
		sta [SOURCE + 2]:24
		sta [DEST + 2]:24
		lda 0
		sta [SOURCE]:24
		sta [SOURCE + 1]:24
		sta [DEST]:24
		sta [COUNT]:24
		sta [COUNT + 1]:24
		sta [STOP]:24
		lda 1
		sta [DEST + 1]:24
		sta [STOP + 1]:24
		sta [START]:24

		; 2: the copy alone isn't a contention.
		nop
		nop
		lda [NMI_STATE]:24
		and BREAKS
		ldy 2
		cmp 0
		bne Failed

		; 3: reading main memory is, and interrupts.
		ldx 1
		lda [MAIN]:24
		nop
		nop
		nop
		ldy 3
		bra Failed

Nmi:
		cpx 1							; 4: none before that.
		beq Expected
		ldy 4
		bra Failed
Expected:
		lda [NMI_STATE]:24				; 5: it's Break 1's.
		and BREAKS
		ldy 5
		cmp CONTENTION
		bne Failed
		lda NMI_CLEAR					; 6: cleared, it stays so, as the contention is still there but isn't new.
		sta [NMI_STATE]:24
		lda [NMI_STATE]:24
		and BREAKS
		ldy 6
		cmp 0
		bne Failed

		lda PASSED
		bra Report
Failed:
		tya
		ora FAILED
Report:
		sta [PROCESS_ID]:24
Stopped:
		stp
		bra Stopped


		.section rodata.EmulationVectors, at 0xFFF4, keep
		.word Stopped				; $FFF4 COP
		.word 0						; $FFF6
		.word Stopped				; $FFF8 ABORT
		.word Nmi					; $FFFA NMI
		.word Start					; $FFFC RESET
		.word Stopped				; $FFFE IRQ and BRK
