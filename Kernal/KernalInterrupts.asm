; The kernal's IRQ dispatch (KernalInterrupts.h and KernalInterrupts.txt).  Start.asm's KernalIrq saves the registers
; and calls KernalIrqDispatch on the kernal's stack with D 0.  The dispatch only reads and writes MPU RAM and the device
; registers, never main memory, so it can run while the SD Card Board's DMA has the main memory bus.
;
; gasKernalInterrupts[slot] is 16 bytes: the handler (+0, a C function's stack entry: the context is pushed and the
; caller removes it), the context (+4), the device's Flags register (+8), trusted (+12) and pending (+14).

INTERRUPT_HANDLER	= 0
INTERRUPT_CONTEXT	= 4
INTERRUPT_FLAGS		= 8
INTERRUPT_TRUSTED	= 12
INTERRUPT_PENDING	= 14

REGISTER_INTERRUPTS_LOW		= 0x100000		; D1-D7: devices 1-7, 0 interrupting.
REGISTER_INTERRUPTS_HIGH	= 0x100002		; D0-D3: devices 16-19.
REGISTER_ENABLE_LOW			= 0x100003		; D1-D7: devices 1-7, 0 held in reset.
REGISTER_ENABLE_HIGH		= 0x100005		; D0-D3: devices 16-19.
KERNAL_STATUS_ADDRESS		= 0x00C000		; Kernal.h's, where gsKernalStatus is.
STATUS_STRAY_INTERRUPTS		= 32			; gsKernalStatus.uiStrayInterrupts.

; The frame (on the stack, D = S): the slots still to look at, the slot, a pointer.
L_LOW		= 1				; Devices 1-7 interrupting (or pending), one bit each from D1.
L_HIGH		= 3				; Devices 16-19, from D0.
L_SLOT		= 5
L_POINTER	= 7				; 4 bytes.
L_MODE		= 11			; 0: dispatch the interrupting slots, else run the pending ones.
L_SIZE		= 12


		.section text.KernalInterrupts
		.relax

; Each routine is described for a debugger (.dfunction: how it is called, so how its caller is found), as Start.asm's
; interrupt stubs are.


; extern "C" void KernalIrqDispatch(void): calls the handler of each device that is interrupting.
		.global _KernalIrqDispatch
_KernalIrqDispatch:
		.dfunction "KernalIrqDispatch"
		.width (A, X), 16
		phd
		tsc
		sec
		sbc L_SIZE
		tcs
		tcd
		.dframe D, L_SIZE + 5
		.dsaved D, -4
		sep m
		lda [REGISTER_INTERRUPTS_LOW]:24
		eor 0xFF
		and 0xFE
		sta [D + L_LOW]
		stz [D + L_LOW + 1]
		lda [REGISTER_INTERRUPTS_HIGH]:24
		eor 0xFF
		and 0x0F
		sta [D + L_HIGH]
		stz [D + L_HIGH + 1]
		rep m
		stz [D + L_MODE]
		jsr EachSlot
		tdc
		clc
		adc L_SIZE
		tcs
		pld
		rtl


; extern "C" void KernalRunPendingInterrupts(void): with I set, calls the handlers deferred while the main memory bus was
; busy.
		.global _KernalRunPendingInterrupts
_KernalRunPendingInterrupts:
		.dfunction "KernalRunPendingInterrupts"
		.width (A, X), 16
		php
		sei
		phd
		tsc
		sec
		sbc L_SIZE
		tcs
		tcd
		stz [D + L_LOW]
		stz [D + L_HIGH]
		ldx 1 * 16
		ldy 2
PendingLow:
		lda [_gasKernalInterrupts + INTERRUPT_PENDING + X]:24
		beq PendingLowNext
		tya
		ora [D + L_LOW]
		sta [D + L_LOW]
PendingLowNext:
		tya
		asl A
		tay
		txa
		clc
		adc 16
		tax
		cpx 8 * 16
		bne PendingLow
		ldx 16 * 16
		ldy 1
PendingHigh:
		lda [_gasKernalInterrupts + INTERRUPT_PENDING + X]:24
		beq PendingHighNext
		tya
		ora [D + L_HIGH]
		sta [D + L_HIGH]
PendingHighNext:
		tya
		asl A
		tay
		txa
		clc
		adc 16
		tax
		cpx 20 * 16
		bne PendingHigh
		lda 1
		sta [D + L_MODE]
		jsr EachSlot
		tdc
		clc
		adc L_SIZE
		tcs
		pld
		plp
		rtl


; For each slot whose bit is set in L_LOW and L_HIGH: DispatchSlot (L_MODE 0) or RunPendingSlot, with A the slot.
; They keep nothing but the frame.
EachSlot:
		.dfunction "EachSlot", short
		.width (A, X), 16
		lda 1
		sta [D + L_SLOT]
		lsr [D + L_LOW]
EachLow:
		lsr [D + L_LOW]
		bcc EachLowNext
		jsr SlotRoutine
EachLowNext:
		lda [D + L_SLOT]
		inc A
		sta [D + L_SLOT]
		cmp 8
		bne EachLow
		lda 16
		sta [D + L_SLOT]
EachHigh:
		lsr [D + L_HIGH]
		bcc EachHighNext
		jsr SlotRoutine
EachHighNext:
		lda [D + L_SLOT]
		inc A
		sta [D + L_SLOT]
		cmp 20
		bne EachHigh
		rts

SlotRoutine:
		.dfunction "SlotRoutine", short
		.width (A, X), 16
		lda [D + L_MODE]
		bne SlotRoutinePending
		lda [D + L_SLOT]
		bra DispatchSlot
SlotRoutinePending:
		lda [D + L_SLOT]
		bra RunPendingSlot


; A device in slot A is interrupting: its handler is called, or, while the main memory bus is busy and the handler isn't
; trusted, the device is quietened and the handler left pending.  With no handler the device is reset.
DispatchSlot:
		.width (A, X), 16
		jsr SlotOffset
		lda [_gasKernalInterrupts + INTERRUPT_HANDLER + X]:24
		ora [_gasKernalInterrupts + INTERRUPT_HANDLER + 2 + X]:24
		beq DispatchStray
		sep m
		lda [_gbKernalMainBusBusy]:24
		rep m
		and 0xFF
		beq CallHandler
		lda [_gasKernalInterrupts + INTERRUPT_TRUSTED + X]:24
		bne CallHandler
		; Quieten it: its Flags register with D7 (interrupt enable) written 0.
		lda [_gasKernalInterrupts + INTERRUPT_FLAGS + X]:24
		sta [D + L_POINTER]
		lda [_gasKernalInterrupts + INTERRUPT_FLAGS + 2 + X]:24
		sta [D + L_POINTER + 2]
		sep m
		lda [[D + L_POINTER]:24]
		and 0x7F
		sta [[D + L_POINTER]:24]
		rep m
		lda 1
		sta [_gasKernalInterrupts + INTERRUPT_PENDING + X]:24
		rts

DispatchStray:
		.width (A, X), 16
		; Reset the device (0 then 1 in its enable register bit) and note its slot.
		lda [D + L_SLOT]
		and 0x0F
		tay
		lda 1
DispatchStrayBit:
		cpy 0
		beq DispatchStrayReset
		asl A
		dey
		bra DispatchStrayBit
DispatchStrayReset:
		sta [D + L_POINTER]
		lda [D + L_SLOT]
		cmp 16
		bcs DispatchStrayHigh
		sep m
		lda [REGISTER_ENABLE_LOW]:24
		pha
		lda [D + L_POINTER]
		eor 0xFF
		and [S + 1]
		sta [REGISTER_ENABLE_LOW]:24
		pla
		sta [REGISTER_ENABLE_LOW]:24
		rep m
		bra DispatchStrayNoted
DispatchStrayHigh:
		.width (A, X), 16
		sep m
		lda [REGISTER_ENABLE_HIGH]:24
		pha
		lda [D + L_POINTER]
		eor 0xFF
		and [S + 1]
		sta [REGISTER_ENABLE_HIGH]:24
		pla
		sta [REGISTER_ENABLE_HIGH]:24
		rep m
DispatchStrayNoted:
		.width (A, X), 16
		; uiStrayInterrupts |= 1 << slot.
		lda [D + L_SLOT]
		tay
		lda 1
		sta [D + L_POINTER]
		stz [D + L_POINTER + 2]
DispatchStrayShift:
		cpy 0
		beq DispatchStrayOr
		asl [D + L_POINTER]
		rol [D + L_POINTER + 2]
		dey
		bra DispatchStrayShift
DispatchStrayOr:
		lda [KERNAL_STATUS_ADDRESS + STATUS_STRAY_INTERRUPTS]:24
		ora [D + L_POINTER]
		sta [KERNAL_STATUS_ADDRESS + STATUS_STRAY_INTERRUPTS]:24
		lda [KERNAL_STATUS_ADDRESS + STATUS_STRAY_INTERRUPTS + 2]:24
		ora [D + L_POINTER + 2]
		sta [KERNAL_STATUS_ADDRESS + STATUS_STRAY_INTERRUPTS + 2]:24
		rts


; A slot deferred while the bus was busy: its handler is called now (it turns its device's interrupt enable back on).
RunPendingSlot:
		.width (A, X), 16
		jsr SlotOffset
		lda 0
		sta [_gasKernalInterrupts + INTERRUPT_PENDING + X]:24
		lda [_gasKernalInterrupts + INTERRUPT_HANDLER + X]:24
		ora [_gasKernalInterrupts + INTERRUPT_HANDLER + 2 + X]:24
		bne CallHandler
		rts


; Calls the handler of the slot at X (its offset in the table) with its context, as a C function pointer is called: the
; context pushed, then a jsl to the handler (made with rtl: its address less one is pushed), then the context removed.
CallHandler:
		.width (A, X), 16
		lda [_gasKernalInterrupts + INTERRUPT_CONTEXT + 2 + X]:24
		pha
		lda [_gasKernalInterrupts + INTERRUPT_CONTEXT + X]:24
		pha
		phk
		per CallHandlerReturn - 1
		sep m
		lda [_gasKernalInterrupts + INTERRUPT_HANDLER + 2 + X]:24
		pha
		rep m
		lda [_gasKernalInterrupts + INTERRUPT_HANDLER + X]:24
		dec A
		pha
		lda [_guiKernalInterrupts]:24
		inc A
		sta [_guiKernalInterrupts]:24
		bne CallHandlerJump
		lda [_guiKernalInterrupts + 2]:24
		inc A
		sta [_guiKernalInterrupts + 2]:24
CallHandlerJump:
		rtl
CallHandlerReturn:
		.width (A, X), 16
		pla
		pla
		rts


; X = the slot in A's offset in gasKernalInterrupts (16 bytes a slot).
SlotOffset:
		.dfunction "SlotOffset", short
		.width (A, X), 16
		asl A
		asl A
		asl A
		asl A
		tax
		rts


; KernalCountClockLoops' registers: NMI State's timer latch (written 1: cleared) and NMI mask.
CLOCK_NMI_STATE		= 0x100007
CLOCK_TICKS			= 16			; KernalInterrupts.h's KERNAL_CLOCK_TICKS.


; extern "C" uint32 KernalCountClockLoops(void): for KernalMeasureClockRate (KernalInterrupts.cpp), with the timer at
; KERNAL_TICK_SPEED.  NMIs masked and the timer's latch cleared, it waits for the latch, clears it, then loops until it
; has latched CLOCK_TICKS more times, clearing it each time.  Returns the loops (ClockLoop's INX's).  From the first
; latch's read to the last's is KERNAL_CLOCK_START_CYCLES (16: ClockFirst's read, LSR, BCC, LDA, STA), each loop
; KERNAL_CLOCK_LOOP_CYCLES (14: an 8 bit long LDA 5, LSR 2, BCS 2, INX 2, BNE 3), one where X wraps
; KERNAL_CLOCK_WRAP_CYCLES more (BNE 2, INY 2, BRA 3) and each tick but the last KERNAL_CLOCK_TICK_CYCLES (30: the
; read, LSR, BCS 3, LDA 2, STA 5, XBA 3, DEC 2, BEQ 2, XBA 3, BRA 3), which no INX counts.  B holds the ticks to go.
		.global _KernalCountClockLoops
_KernalCountClockLoops:
		.dfunction "KernalCountClockLoops"
		.width (A, X), 16
		php
		sei
		lda 0x1000					; B: CLOCK_TICKS
		ldx 0
		ldy 0
		sep m
		lda 0x21					; NMIs masked, the timer's latch cleared.
		sta [CLOCK_NMI_STATE]:24
ClockFirst:
		lda [CLOCK_NMI_STATE]:24
		lsr A
		bcc ClockFirst
		lda 0x01
		sta [CLOCK_NMI_STATE]:24
ClockLoop:
		lda [CLOCK_NMI_STATE]:24
		lsr A
		bcs ClockTick
		inx
		bne ClockLoop
		iny
		bra ClockLoop
ClockTick:
		lda 0x01
		sta [CLOCK_NMI_STATE]:24
		xba
		dec A
		beq ClockDone
		xba
		bra ClockLoop
ClockDone:
		rep m
		txa
		tyx
		plp
		rtl


; extern "C" void KernalWaitForInterrupt(void): with I set, waits for an IRQ (or the timer's NMI), then lets a pending
; IRQ be taken (and dispatched) before setting I again.
		.global _KernalWaitForInterrupt
_KernalWaitForInterrupt:
		.dfunction "KernalWaitForInterrupt"
		.width (A, X), 16
		wai
		cli
		nop
		sei
		rtl


; extern "C" void KernalTakeInterrupts(void): KernalWaitForInterrupt without the wait.
		.global _KernalTakeInterrupts
_KernalTakeInterrupts:
		.dfunction "KernalTakeInterrupts"
		.width (A, X), 16
		cli
		nop
		sei
		rtl


		.global _KernalInterruptsOn
_KernalInterruptsOn:
		.dfunction "KernalInterruptsOn"
		.width (A, X), 16
		cli
		rtl


		.global _KernalInterruptsOff
_KernalInterruptsOff:
		.dfunction "KernalInterruptsOff"
		.width (A, X), 16
		sei
		rtl
