; OS.SYS's start up.  The boot loader (HCP65/Boot) read OS.SYS into MPU RAM, its first 256 bytes to $00FF00 (the
; stubs and vectors below) and the rest to banks 1 to 3, then jumped to $00FF00: ResetStub, which goes on at Start.
; The processor is native and in kernel mode, with interrupts disabled and the NMI timer's NMI off; ROM and RAM have long
; since swapped (HCP65Lib/Docs/hcp65/memory-map.md).  So the start up:
;
;   1. Clears the top 4KB of RAM bank 7: the user mode remap table's pages for process IDs $F0-$FF.
;   2. Sets the stack and the direct page, clears bss, sets up the heap, calls the init table's routines (each global's
;      R_Initialise, in link order) and main, then waits for interrupts.
;
; The maths tables aren't in OS.SYS: the kernal is built without them (MathTables="false") and the start up program
; loads them from the SD card into main memory at $400000 (\OS\Math), where every process has them.
;
; Bank 0 holds only the stack, the direct page, the status (KERNAL_STATUS_ADDRESS), the vectors and a jml stub per
; vector; the code is in bank 1 onwards and runs at the address it is linked at.


KERNAL_STACK_TOP	= 0xBFFF		; The kernal's main's stack (KernalScheduler.h's); each process has its own below it.
KERNAL_REMAP_TABLE	= 0x07F000		; Process $F0's page of the remap table (KernalScheduler.h's KERNAL_PROCESS_BASE_ID).
KERNAL_SLICE_TICKS	= 5				; KernalScheduler.h's: a process's turn.
KERNAL_FILE_STACK_TOP	= 0xFEFF		; KernalScheduler.h's: the stack the calls that never sleep share.
KERNAL_INTERRUPT_DEPTH	= 0x100009	; The processor board's interrupt depth register.
KERNAL_NMI_STATE	= 0x100007		; D0: the timer's NMI (written 1: cleared).
KERNAL_NMI_TIMER	= 0x01
KERNAL_NMI_BREAK_2	= 0x04		; MPU0's NMI to a satellite (KernalProcessors.h).
KERNAL_NMI_SOURCES	= 0x0F
KERNAL_NMI_PROCESSOR	= 0xC0		; D6 and D7: which processor this is, 0 for MPU0.
KERNAL_DEVICE_INTERRUPTS	= 0x100000	; D1-D7: devices 1-7, 0 = interrupting.
KERNAL_PROCESSOR_DEVICE	= 0x138000	; A satellite's Processor Small Device: D0, its request to MPU0.
KERNAL_NMI_PAGE		= 0xC100		; KernalProcessors.h's: the NMIs' direct pages.
NMI_SLOT_SIZE		= 0x10
NMI_SLOTS_MASK		= 0x30			; KERNAL_NMI_SLOTS of them.
NMI_SLOT_A			= 0
NMI_SLOT_D			= 2
NMI_SLOT_MASK		= 4
NMI_SLOT_PAUSED		= 8
NMI_SLOT_SEEN		= 12


		.section rodata.NativeVectors, at 0xFFE4, keep
		.word CopStub				; $FFE4 COP
		.word BrkStub				; $FFE6 BRK
		.word AbortStub				; $FFE8 ABORT
		.word NmiStub				; $FFEA NMI
		.word 0						; $FFEC
		.word IrqStub				; $FFEE IRQ

		; ResetStub is OS.SYS's entry (its first byte is the jml): the boot loader jumps to it.
		.section text.Stubs, at 0xFF00, keep
ResetStub:
		jml Start
CopStub:
		jml KernalCop
BrkStub:
		jml KernalBrk
AbortStub:
		jml KernalAbort
NmiStub:
		jml KernalNmiTick
IrqStub:
		jml KernalIrq


		.section text, keep
Start:
		sei
		cld
		rep (m, x)

		; Clear the remap table: a zero word, then copy it up through the table.
		.width (A, X), 16
		lda 0
		sta [KERNAL_REMAP_TABLE]:24
		lda 0x1000 - 3
		ldx KERNAL_REMAP_TABLE & 0xFFFF
		ldy (KERNAL_REMAP_TABLE & 0xFFFF) + 2
		mvn 0x07, 0x07
		jml StartInRAM

		.include "StartRuntime.inc"


		; BRK and ABORT are not handled yet: they return at once.  (An interrupt taken in user mode pushed its frame on
		; the process's stack before the vector pull raised the interrupt depth, and RTI drops the depth again before
		; it pulls, so the frame comes back from the same stack.)
KernalBrk:
KernalAbort:
		rti


		; An IRQ (KernalInterrupts.asm dispatches it).  From user mode (the interrupt depth is 1: this vector pull
		; counted it up from 0) the frame is on the process's stack and S still points there, in MPU RAM now: the
		; registers are saved in gsKernalCall without the stack, as KernalCop saves them, and the dispatch runs on the
		; process's kernal stack below where KernalEnterUser left it.  Then the scheduler may switch to another process
		; (KernalPreemptCheck: the interrupt woke the foreground one), which is why the registers go where the process's
		; own are (the scheduler keeps a gsKernalCall for each), and the process may have been asked to end.  From kernel
		; mode (a wait let it in) they go on the kernal's stack and it returns to the wait.
		;
		; For a debugger (DebuggerPlan.txt, decision 6) each way is described from where it is known (.dfunction,
		; Assembler65Lib's CAsm65StackWalker): from kernel mode its caller is found from the pushes; from user mode
		; (userinterrupt) the process's S and D are pushed on the kernal's stack, kept there (.dsaved) until the call
		; returns (.dend): its frame address there is S + 4.
KernalIrq:
		rep (m, x)
		sta [_gauiKernalIrqSave + 0]:24
		sep m
		lda [KERNAL_INTERRUPT_DEPTH]:24
		rep m
		and 0xFF
		cmp 1
		beq KernalIrqFromUser
		.dfunction "[Interrupt]", interrupt
		lda [_gauiKernalIrqSave + 0]:24
		pha
		phx
		phy
		phd
		phb
		lda 0
		tcd
		phk
		plb
		jsl _KernalIrqDispatch
		.width (A, X), 16
		plb
		pld
		ply
		plx
		pla
		rti
KernalIrqFromUser:
		.dfunction "[Interrupt]", userinterrupt
		.width (A, X), 16
		lda [_gauiKernalIrqSave + 0]:24
		sta [_gsKernalCall + 0]:24
		txa
		sta [_gsKernalCall + 2]:24
		tya
		sta [_gsKernalCall + 4]:24
		tsc
		sta [_gsKernalCall + 6]:24
		tdc
		sta [_gsKernalCall + 8]:24
		lda [_gsKernalCall + 12]:24
		tcs
		lda 0
		sep m
		phb
		pla
		rep m
		sta [_gsKernalCall + 10]:24
		phk
		plb
		lda [_gsKernalCall + 6]:24
		pha
		phd
		.dframe S, 4
		.dsaved D, -3
		.dsaved S, -1
		lda 0
		tcd
		jsl _KernalIrqDispatch
		jsl _KernalPreemptCheck
		.width (A, X), 16
		lda [_gsKernalCall + 14]:24
		.dend
		bne KernalIrqEnded
		jmp KernalReturnToUser
KernalIrqEnded:
		jmp KernalCopExit


		; An NMI (Start.asm's own; the boot loader's is StartRuntime.inc's KernalNmi).  Nothing goes on the stack but the
		; frame (an NMI can come at any time, even while an IRQ or COP is changing stacks: from user mode nothing is), and
		; only A and D are used.  Once a source is cleared another NMI can come, nested in this one, so each takes the
		; next of KERNAL_NMI_SLOTS direct pages (KernalProcessors.h) for the A and D it found, saved before it clears
		; anything; it handles every latched source and looks again until none is (a source latched while another still
		; is makes no new edge), then gives A and D back from its own page.
		;
		; The timer's tick is counted (guiKernalTicks).  If it came from user mode once the running process's turn is
		; over (KERNAL_SLICE_TICKS since guiKernalSliceStart), the registers are saved as an IRQ from user mode saves
		; them and the scheduler may switch to another process (KernalPreemptCheck).  On a satellite (MPU1 or MPU2) Break
		; 2 is MPU0's NMI: a pause while MPU0 holds this processor's device 7 interrupt line, a signal to look at the
		; queues otherwise (C3, Q23).  A pause lowers the request, says it is paused in main memory and spins until the
		; line is let go, counting the ticks.  Then the request is lowered if MPU0 has seen every raise of it.  Other
		; sources (Break 1, Contention, is never cleared by anyone else) are cleared.
KernalNmiTick:
		rep m
		sta [_guiKernalNmiSave]:24
		tdc
		sta [_guiKernalNmiSaveD]:24
		lda [_guiKernalNmiNext]:24
		and NMI_SLOTS_MASK
		ora KERNAL_NMI_PAGE
		tcd
		clc
		adc NMI_SLOT_SIZE
		and NMI_SLOTS_MASK
		sta [_guiKernalNmiNext]:24
		lda [_guiKernalNmiSave]:24
		sta [D + NMI_SLOT_A]
		lda [_guiKernalNmiSaveD]:24
		sta [D + NMI_SLOT_D]
KernalNmiSources:
		sep m
		.width A, 8
		lda [KERNAL_NMI_STATE]:24
		and KERNAL_NMI_SOURCES
		bne KernalNmiLatched
		jmp KernalNmiRestore
KernalNmiLatched:
		.width A, 8
		sta [D + NMI_SLOT_MASK]
		and KERNAL_NMI_BREAK_2
		beq KernalNmiTimer
		lda [KERNAL_NMI_STATE]:24
		and KERNAL_NMI_PROCESSOR
		beq KernalNmiTimer
		lda [KERNAL_DEVICE_INTERRUPTS]:24
		bmi KernalNmiSignal
		lda 0
		sta [KERNAL_PROCESSOR_DEVICE]:24
		lda 1
		sta [[D + NMI_SLOT_PAUSED]:24]
KernalNmiPaused:
		.width A, 8
		lda [KERNAL_NMI_STATE]:24
		and KERNAL_NMI_TIMER
		beq KernalNmiPausedTicked
		sta [KERNAL_NMI_STATE]:24
		rep m
		lda [_guiKernalTicks]:24
		inc A
		sta [_guiKernalTicks]:24
		bne KernalNmiPausedCounted
		lda [_guiKernalTicks + 2]:24
		inc A
		sta [_guiKernalTicks + 2]:24
KernalNmiPausedCounted:
		sep m
KernalNmiPausedTicked:
		.width A, 8
		lda [KERNAL_DEVICE_INTERRUPTS]:24
		bpl KernalNmiPaused
		lda 0
		sta [[D + NMI_SLOT_PAUSED]:24]
		lda [D + NMI_SLOT_MASK]
		and 0xFF ^ KERNAL_NMI_TIMER
		sta [D + NMI_SLOT_MASK]
KernalNmiSignal:
		.width A, 8
		lda 1
		sta [_gbKernalSignalled]:24
		lda [[D + NMI_SLOT_SEEN]:24]
		eor [_guiKernalRaised]:24
		beq KernalNmiRequest
		lda 1
KernalNmiRequest:
		.width A, 8
		sta [KERNAL_PROCESSOR_DEVICE]:24
KernalNmiTimer:
		.width A, 8
		lda [D + NMI_SLOT_MASK]
		and KERNAL_NMI_TIMER
		beq KernalNmiClear
		rep m
		lda [_guiKernalTicks]:24
		inc A
		sta [_guiKernalTicks]:24
		bne KernalNmiTickCounted
		lda [_guiKernalTicks + 2]:24
		inc A
		sta [_guiKernalTicks + 2]:24
KernalNmiTickCounted:
		sep m
		lda [KERNAL_INTERRUPT_DEPTH]:24
		cmp 1
		bne KernalNmiClear
		rep m
		lda [_guiKernalTicks]:24
		sec
		sbc [_guiKernalSliceStart]:24
		cmp KERNAL_SLICE_TICKS
		bcc KernalNmiInSlice
		jmp KernalNmiFromUser
KernalNmiInSlice:
		sep m
KernalNmiClear:
		.width A, 8
		lda [D + NMI_SLOT_MASK]
		sta [KERNAL_NMI_STATE]:24
		jmp KernalNmiSources
KernalNmiRestore:
		rep m
		.width A, 16
		tdc
		and NMI_SLOTS_MASK
		beq KernalNmiRestore0
		cmp NMI_SLOT_SIZE
		beq KernalNmiRestore1
		cmp NMI_SLOT_SIZE * 2
		beq KernalNmiRestore2
		lda [KERNAL_NMI_PAGE + NMI_SLOT_SIZE * 3 + NMI_SLOT_D]:24
		tcd
		lda [KERNAL_NMI_PAGE + NMI_SLOT_SIZE * 3 + NMI_SLOT_A]:24
		rti
KernalNmiRestore0:
		.width A, 16
		lda [KERNAL_NMI_PAGE + NMI_SLOT_D]:24
		tcd
		lda [KERNAL_NMI_PAGE + NMI_SLOT_A]:24
		rti
KernalNmiRestore1:
		.width A, 16
		lda [KERNAL_NMI_PAGE + NMI_SLOT_SIZE + NMI_SLOT_D]:24
		tcd
		lda [KERNAL_NMI_PAGE + NMI_SLOT_SIZE + NMI_SLOT_A]:24
		rti
KernalNmiRestore2:
		.width A, 16
		lda [KERNAL_NMI_PAGE + NMI_SLOT_SIZE * 2 + NMI_SLOT_D]:24
		tcd
		lda [KERNAL_NMI_PAGE + NMI_SLOT_SIZE * 2 + NMI_SLOT_A]:24
		rti
		; From user mode with the turn over: the registers as the NMI found them go where the process's own are, then
		; the tick is cleared.  A source latched meanwhile (no edge came for it) is handled first, and the switch is
		; left for the next tick.
KernalNmiFromUser:
		.dfunction "[Interrupt]", userinterrupt
		rep (m, x)
		.width (A, X), 16
		lda [D + NMI_SLOT_A]
		sta [_gsKernalCall + 0]:24
		txa
		sta [_gsKernalCall + 2]:24
		tya
		sta [_gsKernalCall + 4]:24
		tsc
		sta [_gsKernalCall + 6]:24
		lda [D + NMI_SLOT_D]
		sta [_gsKernalCall + 8]:24
		sep m
		.width A, 8
		lda [D + NMI_SLOT_MASK]
		sta [KERNAL_NMI_STATE]:24
		lda [KERNAL_NMI_STATE]:24
		and KERNAL_NMI_SOURCES
		beq KernalNmiSwitch
		jmp KernalNmiSources
KernalNmiSwitch:
		rep m
		.width A, 16
		lda [_gsKernalCall + 12]:24
		tcs
		lda 0
		sep m
		phb
		pla
		rep m
		sta [_gsKernalCall + 10]:24
		phk
		plb
		lda [_gsKernalCall + 6]:24
		pha
		lda [_gsKernalCall + 8]:24
		tcd
		phd
		.dframe S, 4
		.dsaved D, -3
		.dsaved S, -1
		lda 0
		tcd
		jsl _KernalPreemptCheck
		.width (A, X), 16
		lda [_gsKernalCall + 14]:24
		.dend
		bne KernalNmiEnded
		jmp KernalReturnToUser
KernalNmiEnded:
		jmp KernalCopExit


		; A kernal call: COP n from a process.  Its frame is on the process's stack and S still points there (in MPU
		; RAM now), so the registers are saved without the stack, then the call runs on the process's kernal stack, below
		; where KernalEnterUser left it (KernalProcessMain's).  KernalCopCall (C++) reads the signature byte through the
		; remap table.  A call may sleep (KernalScheduler.cpp): other processes run and come back to it.  The exit call,
		; or a process asked to end, goes back to KernalEnterUser's caller; every other call returns to the process.
KernalCop:
		.dfunction "[Kernal call]", userinterrupt
		rep (m, x)
		sta [_gsKernalCall + 0]:24
		txa
		sta [_gsKernalCall + 2]:24
		tya
		sta [_gsKernalCall + 4]:24
		tsc
		sta [_gsKernalCall + 6]:24
		tdc
		sta [_gsKernalCall + 8]:24
		lda [_gsKernalCall + 12]:24
		tcs
		lda 0
		sep m
		phb
		pla
		rep m
		sta [_gsKernalCall + 10]:24
		phk
		plb
		lda [_gsKernalCall + 6]:24
		pha
		phd
		.dframe S, 4
		.dsaved D, -3
		.dsaved S, -1
		lda 0
		tcd
		jsl _KernalCopCall
		.width (A, X), 16
		lda [_gsKernalCall + 14]:24
		.dend
		bne KernalCopExit

		; Back to the process: its registers from gsKernalCall (KernalIrq and KernalNmiTick come here too).
KernalReturnToUser:
		.width (A, X), 16
		sep m
		lda [_gsKernalCall + 10]:24
		pha
		plb
		rep m
		lda [_gsKernalCall + 8]:24
		tcd
		lda [_gsKernalCall + 6]:24
		tcs
		lda [_gsKernalCall + 4]:24
		tay
		lda [_gsKernalCall + 2]:24
		tax
		lda [_gsKernalCall + 0]:24
		rti

		; The process has exited: back on the kernal's stack, return from KernalEnterUser.  The COP's vector pull
		; left the interrupt depth where KernalEnterUser's RTI found it.
KernalCopExit:
		.width (A, X), 16
		lda [_gsKernalCall + 12]:24
		tcs
		pld
		plb
		rtl


		; extern "C" void KernalEnterUser(void): RTI into the process.  KernalRunExecutable put the frame (P, PC and
		; the program bank) at the top of the process's stack and its S in gsKernalCall.uiUserS.  The RTI drops the
		; interrupt depth to 0 (user mode) before it pulls, so it pulls from the process's stack.
		.global _KernalEnterUser
_KernalEnterUser:
		.dfunction "KernalEnterUser"
		.width (A, X), 16
		phb
		phd
		tsc
		sta [_gsKernalCall + 12]:24
		lda [_gsKernalCall + 6]:24
		tcs
		rti


		; extern "C" void KernalSwitch(void): leaves the running process for another (KernalScheduler.cpp's
		; KernalSwitchTo).  P, the data bank and D go on this one's kernal stack and S to guiKernalSwitchFrom; S comes
		; from guiKernalSwitchTo, the other's, which pulls what it pushed when it left (or a new process's frame,
		; returning to KernalProcessEntry).  Everything else is the caller's to keep, as for any call.
		.global _KernalSwitch
_KernalSwitch:
		.dfunction "KernalSwitch"
		.width (A, X), 16
		php
		phb
		phd
		tsc
		sta [_guiKernalSwitchFrom]:24
		lda [_guiKernalSwitchTo]:24
		tcs
		pld
		plb
		plp
		rtl


		; extern "C" void KernalProcessEntry(void): where a new process's kernal stack starts (the frame
		; KernalCreateProcess puts there for KernalSwitch to pull).  KernalProcessMain never returns.
		.global _KernalProcessEntry
_KernalProcessEntry:
		.dfunction "KernalProcessEntry"
		rep (m, x)
		.width (A, X), 16
		lda 0
		tcd
		phk
		plb
		jsl _KernalProcessMain
KernalProcessEntryEnd:
		bra KernalProcessEntryEnd


		; extern "C" void KernalRunOnFileStack(void): calls KernalFileStackMain with S at the file stack's top
		; (KernalScheduler.cpp's KernalOnFileStack), and puts S back after.  Everything else is the caller's to keep, as
		; for any call.
		.global _KernalRunOnFileStack
_KernalRunOnFileStack:
		.dfunction "KernalRunOnFileStack"
		.width (A, X), 16
		tsc
		sta [_guiKernalFileStackFrom]:24
		lda KERNAL_FILE_STACK_TOP
		tcs
		jsl _KernalFileStackMain
		.width (A, X), 16
		lda [_guiKernalFileStackFrom]:24
		tcs
		rtl
