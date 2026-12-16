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
KERNAL_NMI_ENABLE	= 0x10		; Written: NMIs unmasked (a vector pull masks them, an RTI unmasks them).
KERNAL_NMI_DISABLE	= 0x20		; Written: NMIs masked.
KERNAL_BANK_CLAIM	= 0x100004	; D0: bank 0 claimed (1) or the process's for data (0): Kernal Mode Faults.txt 11.
KERNAL_NMI_PROCESSOR	= 0xC0		; D6 and D7: which processor this is, 0 for MPU0.
KERNAL_PROCESSOR_DEVICE	= 0x138000	; A satellite's Processor Small Device: D0, its request to MPU0.
KERNAL_NMI_PAGE		= 0xC100		; KernalProcessors.h's: the NMIs' direct pages.
NMI_SLOT_SIZE		= 0x10
NMI_SLOTS_MASK		= 0x30			; KERNAL_NMI_SLOTS of them.
NMI_SLOT_A			= 0
NMI_SLOT_D			= 2
NMI_SLOT_MASK		= 4
NMI_SLOT_SEEN		= 8
NMI_SLOT_CLAIM		= 12			; Register 4 as the NMI found it (after SEEN's four bytes).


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
		sep m
		lda 1
		sta [KERNAL_BANK_CLAIM]:24
		lda KERNAL_NMI_ENABLE
		sta [KERNAL_NMI_STATE]:24
		rep m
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
		; only A and D are used.  Its vector pull masks NMIs until its RTI unmasks them (the Kernal Mode board's Enter
		; Interrupt and RTI), or, from user mode, until the scheduler's switch is on the process's kernal stack
		; (KernalNmiSwitch), so another nests in it only then, or when the processor latched its edge before this one's
		; vector pull; each takes the next of KERNAL_NMI_SLOTS direct pages (KernalProcessors.h) for the A and D it
		; found, saved before it clears anything; it handles every latched source and looks again until none is (a
		; source latched while another still is makes no new edge), then gives A and D back from its own page.  It claims
		; bank 0 for its pages (Register 4, Kernal Mode Faults.txt 11), keeping in its page whether it found it claimed,
		; and lets it go again before its RTI if not: that NMI's frame went on the process's stack, where the RTI pulls it
		; from (its A comes from bank 4 then, guiKernalNmiReleaseA, as its page is in the kernal's bank 0).
		;
		; The timer's tick is counted (guiKernalTicks).  If it came from user mode once the running process's turn is
		; over (KERNAL_SLICE_TICKS since guiKernalSliceStart), the registers are saved as an IRQ from user mode saves
		; them and the scheduler may switch to another process (KernalPreemptCheck).  On a satellite (MPU1 or MPU2) Break
		; 2 is MPU0's NMI, a signal to look at the queues (C3): the request is lowered if MPU0 has seen every raise of
		; it.  With no source left, a satellite with a board makes the copies MPU0 has for it.  Other sources (Break 1, Contention, is never cleared by anyone else) are cleared.
KernalNmiTick:
		rep m
		sta [_guiKernalNmiSave]:24
		sep m
		lda [KERNAL_BANK_CLAIM]:24
		sta [_guiKernalNmiClaim]:24
		lda 1
		sta [KERNAL_BANK_CLAIM]:24
		rep m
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
		sep m
		lda [_guiKernalNmiClaim]:24
		sta [D + NMI_SLOT_CLAIM]
		.global KernalNmiSources
KernalNmiSources:
		sep m
		.width A, 8
		lda [KERNAL_NMI_STATE]:24
		and KERNAL_NMI_SOURCES
		bne KernalNmiLatched
		lda [_gbKernalCopies]:24
		bne KernalNmiToCopies
		jmp KernalNmiRestore
KernalNmiToCopies:
		jml _KernalNmiCopies		; A satellite with a board: the copies MPU0 has for it (KernalNmiCopies.asm).
KernalNmiLatched:
		.width A, 8
		sta [D + NMI_SLOT_MASK]
		and KERNAL_NMI_BREAK_2
		beq KernalNmiTimer
		lda [KERNAL_NMI_STATE]:24
		and KERNAL_NMI_PROCESSOR
		beq KernalNmiTimer
KernalNmiSignal:
		.width A, 8
		; Cleared before it is acted on, and not again after: a signal that comes meanwhile is seen next time round.
		lda KERNAL_NMI_BREAK_2
		sta [KERNAL_NMI_STATE]:24
		eor [D + NMI_SLOT_MASK]
		sta [D + NMI_SLOT_MASK]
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
		.global KernalNmiRestore
KernalNmiRestore:
		.width A, 8
		lda [D + NMI_SLOT_CLAIM]
		rep m
		.width A, 16
		bne KernalNmiRestoreClaimed
		lda [D + NMI_SLOT_A]
		sta [_guiKernalNmiReleaseA]:24
		lda [D + NMI_SLOT_D]
		tcd
		sep m
		lda 0
		sta [KERNAL_BANK_CLAIM]:24
		rep m
		lda [_guiKernalNmiReleaseA]:24
		rti
KernalNmiRestoreClaimed:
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
		sep m
		lda 1
		sta [KERNAL_BANK_CLAIM]:24
		lda KERNAL_NMI_ENABLE
		sta [KERNAL_NMI_STATE]:24
		rep m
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


		; Back to the process: its registers from gsKernalCall (KernalIrq, KernalNmiTick and KernalCop come here).  NMIs
		; are masked before S is the process's, and the RTI unmasks them once it has left kernel mode: an NMI between
		; would push its frame into the kernal's bank 0 at the process's S (ThreadsPlan.txt E1a), over a kernal stack
		; when that is a thread's.  The entries (KernalCop, KernalIrqFromUser, KernalNmiSwitch) unmask them once S is
		; on the process's kernal stack: the vector pull masked them.  And bank 0 is let go (Register 4, Kernal Mode
		; Faults.txt 11), IRQs off first, so that a frame pushed in the hole the masks leave (an edge the processor
		; latched in an entry's sequence, taken before the handler's first instruction) goes on the process's own stack;
		; the entries claim it with their unmask.
KernalReturnToUser:
		.width (A, X), 16
		sep m
		lda [_gsKernalCall + 10]:24
		pha
		plb
		sei
		lda KERNAL_NMI_DISABLE
		sta [KERNAL_NMI_STATE]:24
		lda 0
		sta [KERNAL_BANK_CLAIM]:24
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


		; A kernal call: COP n from a process.  Its frame is on the process's stack and S still points there (bank 0 stays the
		; process's until the call claims it), so the registers are saved without the stack, then the call claims bank 0 and
		; runs on the process's kernal stack, below where KernalEnterUser left it (KernalProcessMain's).  KernalCopCall (C++)
		; reads the signature byte through the remap table.  A call may sleep (KernalScheduler.cpp): other processes run and
		; come back to it.  The exit call, or a process asked to end, goes back to KernalEnterUser's caller; every other call
		; returns to the process.
		; A section of its own, as each routine below is, so that what the linker finds the interrupt handlers and the
		; scheduler reach (CAsm65Linker::AddSeldomForbidden) isn't every kernal call: it shares only the exits.  Each is
		; kept, as the text section is, so it stays early, in bank 1: KernalCop and KernalProcessEntry set the data bank
		; from their own (phk), and as late code (bank 7) they would set the wrong one.
		.section text.KernalCop, keep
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
		sep m
		lda 1
		sta [KERNAL_BANK_CLAIM]:24
		lda KERNAL_NMI_ENABLE
		sta [KERNAL_NMI_STATE]:24
		rep m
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
		beq KernalCopReturn
		jml KernalCopExit
KernalCopReturn:
		jml KernalReturnToUser


		; extern "C" void KernalEnterUser(void): RTI into the process.  KernalRunExecutable put the frame (P, PC and
		; the program bank) at the top of the process's stack and its S in gsKernalCall.uiUserS.  The RTI drops the
		; interrupt depth to 0 (user mode) before it pulls, so it pulls from the process's stack.
		.section text.KernalEnterUser, keep
		.global _KernalEnterUser
_KernalEnterUser:
		.dfunction "KernalEnterUser"
		.width (A, X), 16
		phb
		phd
		tsc
		sta [_gsKernalCall + 12]:24
		sei
		sep m
		lda KERNAL_NMI_DISABLE
		sta [KERNAL_NMI_STATE]:24
		lda 0
		sta [KERNAL_BANK_CLAIM]:24
		rep m
		lda [_gsKernalCall + 6]:24
		tcs
		rti


		; extern "C" void KernalSwitch(void): leaves the running process for another (KernalScheduler.cpp's
		; KernalSwitchTo).  P, the data bank and D go on this one's kernal stack and S to guiKernalSwitchFrom; S comes
		; from guiKernalSwitchTo, the other's, which pulls what it pushed when it left (or a new process's frame,
		; returning to KernalProcessEntry).  Everything else is the caller's to keep, as for any call.
		.section text.KernalSwitch, keep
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
		.section text.KernalProcessEntry, keep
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
		.section text.KernalRunOnFileStack, keep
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

		; The running thread's distance from the linked thread_local data, which the compiler adds to a thread_local's
		; address (CCPPTargetW65C816::HasThreadBlocks): the kernal has one thread, so it is always 0.
		.section rodata.ThreadDelta, keep
		.align 4
		.global __ThreadDelta
__ThreadDelta:
		.long 0
