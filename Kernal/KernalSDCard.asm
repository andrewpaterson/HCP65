; The SD Card Board's bit banging for the kernal's SD driver (KernalSDCard.cpp): commands go out on CMD, responses
; come back on it, a bit per SD CLK, through the board's GPIO register (gpuiKernalSDGPIO).  Each bit is a store with CLK
; low then a store with CLK high (the card takes CMD as CLK rises and changes it as CLK falls); a bit is read once CLK
; has risen.  The GPIO values are D0 CLK, D1 CMD, D4 drive CLK, D5 drive CMD.
;
; C functions with the W65C816 compiler's register arguments (CppCompilerLib/W65C816.txt): a pointer in A (low word) and
; X (bank), a 16 bit value in the next free register.  The plain labels are the stack entries.  m and x are 16 bit on
; entry and on return; D and DBR are kept.  The GPIO pointer and the locals are copied to a direct page frame on the
; stack so the stores are [D + n] long indirect.

GPIO_CLK_LOW		= 0x10		; Drive CLK low, CMD let go.
GPIO_CLK_HIGH		= 0x11
GPIO_IDLE_LOW		= 0x32		; Drive CLK low and CMD high.
GPIO_IDLE_HIGH		= 0x33
GPIO_CMD			= 0x02
GPIO_DAT0			= 0x04

GPIO_TO_WRITE_DATA	= 10		; From the GPIO register to Write Data's.


		.section text.KernalSDCard


; extern "C" void KernalSDSendBits(const uint8* puiBytes, uint16 uiBytes): uiBytes bytes on CMD, high bit first, CMD
; driven.  CLK is left high.
		.global _KernalSDSendBits
_KernalSDSendBits:
		.width (A, X), 16
		lda [S + 8]
		tay
		lda [S + 6]
		tax
		lda [S + 4]

		.global _KernalSDSendBits.axy
_KernalSDSendBits.axy:
		.width (A, X), 16
		phd
		phx							; D + 11: the bytes' bank
		pha							; D + 9: the bytes
		phy							; D + 7: how many
		pea 0						; D + 5: the byte going out
		lda [_gpuiKernalSDGPIO + 2]:24
		pha							; D + 3: GPIO bank
		lda [_gpuiKernalSDGPIO]:24
		pha							; D + 1: GPIO
		tsc
		tcd
		cpy 0
		beq SDSendDone
		ldy 0
		sep m
SDSendByte:
		lda [[D + 9]:24 + Y]
		sta [D + 5]

		; Each bit: shifted out into C, then 0x0C rol asl is GPIO_IDLE_LOW less CMD with C in CMD's place.
		asl [D + 5]
		lda 0x0C
		rol A
		asl A
		sta [[D + 1]:24]
		ora 1
		sta [[D + 1]:24]

		asl [D + 5]
		lda 0x0C
		rol A
		asl A
		sta [[D + 1]:24]
		ora 1
		sta [[D + 1]:24]

		asl [D + 5]
		lda 0x0C
		rol A
		asl A
		sta [[D + 1]:24]
		ora 1
		sta [[D + 1]:24]

		asl [D + 5]
		lda 0x0C
		rol A
		asl A
		sta [[D + 1]:24]
		ora 1
		sta [[D + 1]:24]

		asl [D + 5]
		lda 0x0C
		rol A
		asl A
		sta [[D + 1]:24]
		ora 1
		sta [[D + 1]:24]

		asl [D + 5]
		lda 0x0C
		rol A
		asl A
		sta [[D + 1]:24]
		ora 1
		sta [[D + 1]:24]

		asl [D + 5]
		lda 0x0C
		rol A
		asl A
		sta [[D + 1]:24]
		ora 1
		sta [[D + 1]:24]

		asl [D + 5]
		lda 0x0C
		rol A
		asl A
		sta [[D + 1]:24]
		ora 1
		sta [[D + 1]:24]

		iny
		cpy [D + 7]
		bne SDSendByte
		rep m
SDSendDone:
		tsc
		clc
		adc 12
		tcs
		pld
		rtl


; extern "C" void KernalSDReceiveBits(uint8* puiBytes, uint16 uiBits): clocks uiBits bits in from CMD (CMD let go), high
; bit first, after a start bit the caller has already clocked in.  The start bit (0) is the first byte's top bit, so the
; first byte takes 7 bits and every byte after takes 8: uiBits + 1 must be a multiple of 8.  CLK is left high.
		.global _KernalSDReceiveBits
_KernalSDReceiveBits:
		.width (A, X), 16
		lda [S + 8]
		tay
		lda [S + 6]
		tax
		lda [S + 4]

		.global _KernalSDReceiveBits.axy
_KernalSDReceiveBits.axy:
		.width (A, X), 16
		phd
		phx							; D + 9: the bytes' bank
		pha							; D + 7: the bytes
		pea 2						; D + 5: the byte coming in, with a marker bit above the 7 still to come
		lda [_gpuiKernalSDGPIO + 2]:24
		pha							; D + 3: GPIO bank
		lda [_gpuiKernalSDGPIO]:24
		pha							; D + 1: GPIO
		tsc
		tcd
		tyx
		beq SDReceiveDone
		ldy 0
		sep m
SDReceiveBit:
		lda GPIO_CLK_LOW
		sta [[D + 1]:24]
		lda GPIO_CLK_HIGH
		sta [[D + 1]:24]
		lda [[D + 1]:24]
		lsr A
		lsr A
		rol [D + 5]
		bcc SDReceiveNext
		; The marker came out: the byte is complete.
		lda [D + 5]
		sta [[D + 7]:24 + Y]
		iny
		lda 1
		sta [D + 5]
SDReceiveNext:
		dex
		bne SDReceiveBit
		rep m
SDReceiveDone:
		tsc
		clc
		adc 10
		tcs
		pld
		rtl


; extern "C" uint16 KernalSDWaitStart(uint16 uiClocks): clocks with CMD let go until the card pulls CMD low (a
; response's start bit), at most uiClocks times.  Returns 0 if it never did, otherwise not 0.  CLK is left high.
		.global _KernalSDWaitStart
_KernalSDWaitStart:
		.width (A, X), 16
		lda [S + 4]

		.global _KernalSDWaitStart.a
_KernalSDWaitStart.a:
		.width (A, X), 16
		phd
		tax
		lda [_gpuiKernalSDGPIO + 2]:24
		pha							; D + 3: GPIO bank
		lda [_gpuiKernalSDGPIO]:24
		pha							; D + 1: GPIO
		tsc
		tcd
		cpx 0
		beq SDWaitDone
		sep m
SDWaitClock:
		lda GPIO_CLK_LOW
		sta [[D + 1]:24]
		lda GPIO_CLK_HIGH
		sta [[D + 1]:24]
		lda [[D + 1]:24]
		and GPIO_CMD
		beq SDWaitFound
		dex
		bne SDWaitClock
SDWaitFound:
		rep m
SDWaitDone:
		pla
		pla
		txa
		pld
		rtl


; extern "C" void KernalSDClocks(uint16 uiClocks): uiClocks clocks with CMD driven high.  CLK is left high.
		.global _KernalSDClocks
_KernalSDClocks:
		.width (A, X), 16
		lda [S + 4]

		.global _KernalSDClocks.a
_KernalSDClocks.a:
		.width (A, X), 16
		phd
		tax
		lda [_gpuiKernalSDGPIO + 2]:24
		pha							; D + 3: GPIO bank
		lda [_gpuiKernalSDGPIO]:24
		pha							; D + 1: GPIO
		tsc
		tcd
		cpx 0
		beq SDClocksDone
		sep m
SDClock:
		lda GPIO_IDLE_LOW
		sta [[D + 1]:24]
		lda GPIO_IDLE_HIGH
		sta [[D + 1]:24]
		dex
		bne SDClock
		rep m
SDClocksDone:
		pla
		pla
		pld
		rtl


; What only a write calls, in a section of its own: the kernal keeps it with its seldom code (OS3.SYS).
		.section text.KernalSDCardWrite


; extern "C" void KernalSDWriteBlock(const uint8* puiData): the 521 bytes of a block write to the board's Write Data
; register: a start nybble (0), the sector's 1,024 nybbles, high first, 16 nybbles of CRC and an end nybble (F).  The
; stream is one nybble behind the data.
;
; The CRC is the four DAT lines' CRC16s, kept interleaved: nybble j of the 64 bit R is bit j of the four, so R is what
; the lines send, its top nybble first.  They are one CRC of the data, with the polynomial x^64 + x^48 + x^20 + 1.  A
; word of data moves it so, X being R's top word ^ the data's word (high byte first):
;	R = (R << 16) ^ X ^ (X << 20) ^ (X << 48)
; The shift is the words' places in the frame moving round by one, so the loop is four words long.
; CHCP65SDCard::LinesCRC16 is the same sum a byte at a time.
;
; Each byte of the stream is a store of its own, not two with a 16 bit store, though Write Data is at two addresses: the
; board clocks a byte's two nybbles out after its store, and a store the cycle after would cut the second one short.
		.global _KernalSDWriteBlock
_KernalSDWriteBlock:
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]

		.global _KernalSDWriteBlock.ax
_KernalSDWriteBlock.ax:
		.width (A, X), 16
		phd
		phx							; D + 17: the data's bank
		pha							; D + 15: the data
		pea 0						; D + 7 to D + 14: R, four words
		pea 0
		pea 0
		pea 0
		pea 0						; D + 5: the last nybble of the data so far, as the top nybble of a word
		lda [_gpuiKernalSDGPIO + 2]:24
		pha							; D + 3: Write Data's bank
		lda [_gpuiKernalSDGPIO]:24
		clc
		adc GPIO_TO_WRITE_DATA
		pha							; D + 1: Write Data
		tsc
		tcd
		ldy 0
SDWriteWords:
		; Word 1 of 4: R's top word is at D + 7.
		lda [[D + 15]:24 + Y]
		xba
		tax
		eor [D + 7]
		sta [D + 7]
		eor [D + 9]
		sta [D + 9]
		lda [D + 7]
		asl A
		asl A
		asl A
		asl A
		eor [D + 13]
		sta [D + 13]
		lda [D + 7]
		xba
		lsr A
		lsr A
		lsr A
		lsr A
		and 0x000F
		eor [D + 11]
		sta [D + 11]
		txa
		lsr A
		lsr A
		lsr A
		lsr A
		ora [D + 5]
		xba
		sep m
		sta [[D + 1]:24]
		xba
		sta [[D + 1]:24]
		rep m
		txa
		and 0x000F
		xba
		asl A
		asl A
		asl A
		asl A
		sta [D + 5]
		iny
		iny

		; Word 2 of 4: R's top word is at D + 9.
		lda [[D + 15]:24 + Y]
		xba
		tax
		eor [D + 9]
		sta [D + 9]
		eor [D + 11]
		sta [D + 11]
		lda [D + 9]
		asl A
		asl A
		asl A
		asl A
		eor [D + 7]
		sta [D + 7]
		lda [D + 9]
		xba
		lsr A
		lsr A
		lsr A
		lsr A
		and 0x000F
		eor [D + 13]
		sta [D + 13]
		txa
		lsr A
		lsr A
		lsr A
		lsr A
		ora [D + 5]
		xba
		sep m
		sta [[D + 1]:24]
		xba
		sta [[D + 1]:24]
		rep m
		txa
		and 0x000F
		xba
		asl A
		asl A
		asl A
		asl A
		sta [D + 5]
		iny
		iny

		; Word 3 of 4: R's top word is at D + 11.
		lda [[D + 15]:24 + Y]
		xba
		tax
		eor [D + 11]
		sta [D + 11]
		eor [D + 13]
		sta [D + 13]
		lda [D + 11]
		asl A
		asl A
		asl A
		asl A
		eor [D + 9]
		sta [D + 9]
		lda [D + 11]
		xba
		lsr A
		lsr A
		lsr A
		lsr A
		and 0x000F
		eor [D + 7]
		sta [D + 7]
		txa
		lsr A
		lsr A
		lsr A
		lsr A
		ora [D + 5]
		xba
		sep m
		sta [[D + 1]:24]
		xba
		sta [[D + 1]:24]
		rep m
		txa
		and 0x000F
		xba
		asl A
		asl A
		asl A
		asl A
		sta [D + 5]
		iny
		iny

		; Word 4 of 4: R's top word is at D + 13.
		lda [[D + 15]:24 + Y]
		xba
		tax
		eor [D + 13]
		sta [D + 13]
		eor [D + 7]
		sta [D + 7]
		lda [D + 13]
		asl A
		asl A
		asl A
		asl A
		eor [D + 11]
		sta [D + 11]
		lda [D + 13]
		xba
		lsr A
		lsr A
		lsr A
		lsr A
		and 0x000F
		eor [D + 9]
		sta [D + 9]
		txa
		lsr A
		lsr A
		lsr A
		lsr A
		ora [D + 5]
		xba
		sep m
		sta [[D + 1]:24]
		xba
		sta [[D + 1]:24]
		rep m
		txa
		and 0x000F
		xba
		asl A
		asl A
		asl A
		asl A
		sta [D + 5]
		iny
		iny

		cpy 512
		beq SDWriteCRC
		brl SDWriteWords

		; R's words, its top one at D + 7 again after a multiple of four.
SDWriteCRC:
		ldy 0
SDWriteCRCWord:
		tyx
		lda [D + 7 + X]
		tax
		lsr A
		lsr A
		lsr A
		lsr A
		ora [D + 5]
		xba
		sep m
		sta [[D + 1]:24]
		xba
		sta [[D + 1]:24]
		rep m
		txa
		and 0x000F
		xba
		asl A
		asl A
		asl A
		asl A
		sta [D + 5]
		iny
		iny
		cpy 8
		bne SDWriteCRCWord

		; The CRC's last nybble and the end nybble.
		lda [D + 5]
		xba
		ora 0x000F
		sep m
		sta [[D + 1]:24]
		rep m
		tsc
		clc
		adc 18
		tcs
		pld
		rtl


; extern "C" uint16 KernalSDWriteStatus(void): clocks with CMD driven high until the card pulls DAT0 low (its CRC
; status's start bit), at most 16 times, then the 4 bits after it: the 3 status bits and an end bit, which are the
; result's low 4.  All are 1 if the card gave no status.  CLK is left high.
		.global _KernalSDWriteStatus
_KernalSDWriteStatus:
		.width (A, X), 16
		phd
		pea 0						; D + 5: the bits
		lda [_gpuiKernalSDGPIO + 2]:24
		pha							; D + 3: GPIO bank
		lda [_gpuiKernalSDGPIO]:24
		pha							; D + 1: GPIO
		tsc
		tcd
		ldx 16
		sep m
SDStatusStart:
		lda GPIO_IDLE_LOW
		sta [[D + 1]:24]
		lda GPIO_IDLE_HIGH
		sta [[D + 1]:24]
		lda [[D + 1]:24]
		and GPIO_DAT0
		beq SDStatusBits
		dex
		bne SDStatusStart
SDStatusBits:
		ldx 4
SDStatusBit:
		lda GPIO_IDLE_LOW
		sta [[D + 1]:24]
		lda GPIO_IDLE_HIGH
		sta [[D + 1]:24]
		lda [[D + 1]:24]
		lsr A
		lsr A
		lsr A
		rol [D + 5]
		dex
		bne SDStatusBit
		rep m
		pla
		pla
		pla
		pld
		rtl


; extern "C" uint16 KernalSDWaitReady(uint16 uiClocks): clocks with CMD driven high until DAT0 is high (the card isn't
; busy), at most uiClocks times.  Returns 0 if it was low every time, otherwise not 0.  CLK is left high.
		.global _KernalSDWaitReady
_KernalSDWaitReady:
		.width (A, X), 16
		lda [S + 4]

		.global _KernalSDWaitReady.a
_KernalSDWaitReady.a:
		.width (A, X), 16
		phd
		tax
		lda [_gpuiKernalSDGPIO + 2]:24
		pha							; D + 3: GPIO bank
		lda [_gpuiKernalSDGPIO]:24
		pha							; D + 1: GPIO
		tsc
		tcd
		cpx 0
		beq SDReadyDone
		sep m
SDReadyClock:
		lda GPIO_IDLE_LOW
		sta [[D + 1]:24]
		lda GPIO_IDLE_HIGH
		sta [[D + 1]:24]
		lda [[D + 1]:24]
		and GPIO_DAT0
		bne SDReadyFound
		dex
		bne SDReadyClock
SDReadyFound:
		rep m
SDReadyDone:
		pla
		pla
		txa
		pld
		rtl
