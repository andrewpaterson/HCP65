; Tests that the processor's writes elsewhere aren't taken for a main memory contention, with the Blitter Board in device
; socket 19 and the Memory Board in socket 18: the processor writes to bank 0 while the board copies.
;
; Until the W65C816 has put an access's bank out, the bank lines have the byte it wrote before, and one that is a main
; memory bank takes ~Main low.  It has to be too short to set Contention, which turns main memory off until a reset.  The
; W65C816 Breakout's IC4 keeps it so: it lets the bank lines have the data bus late.
;
; It stays in emulation mode in MPU ROM as Contention.asm does.  The Process ID is PASSED at the end, or FAILED plus the
; step that went wrong.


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
OUTSIDE				= 0x0000FC			; Bank 0 is all MPU ROM out of reset, and a write to it does nothing.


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

		; 2: writes to bank 0 while it copies, of bytes that are main memory's banks, aren't a contention.
		lda 0x80
		sta [OUTSIDE]:24
		nop
		lda 0x40
		sta [OUTSIDE]:24
		nop
		lda 0xC1
		sta [OUTSIDE]:24
		nop
		nop
		lda [NMI_STATE]:24
		and BREAKS
		ldy 2
		cmp 0
		bne Failed
		bra Passed

Nmi:
		ldy 3							; 3: nor an interrupt.
		bra Failed

Passed:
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
