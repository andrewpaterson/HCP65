# Interrupts

The HCP65's boards tell the processor they have finished with IRQ, and the kernal sends each interrupt to the
board's driver, so no driver polls a board to learn that a block has arrived or a buffer has room.  The hardware
is in [On-board Registers](../registers.md) and [Interrupts from user
mode](../memory-map.md#interrupts-from-user-mode); the rest of the kernal is in [Kernal](kernal.md).

The dispatch was planned in [`KernalInterrupts.txt`] on 2026-11-05, so that the SD Card Board's end of a block
signals by IRQ rather than being polled, and every step of it was built on 2026-11-06.  The plan is folded into this
page.

## What the hardware gives

- IRQ is low while any device's interrupt line is, and level triggered: a handler must quieten its board before it
  returns, or the IRQ is taken again at once.  Registers 0 and 2 say which devices are interrupting.  The Bad Access
  board holds it low too, with no device interrupting ([Bad accesses](kernal.md#bad-accesses)).
- The processor board can't mask one device's interrupt.  Each board masks its own (its interrupt enable), the I
  flag masks them all, and a device held in reset (registers 3 and 5) stops signalling.
- Kernel mode is a non-zero interrupt depth (register 9), counted up by each vector pull and down by each `RTI`.
  An interrupt taken in user mode pushes its frame on the process's stack before the vector pull; then bank 0 is
  MPU RAM, so S holds the process's stack address in the wrong memory, and nothing may be pushed until S is moved.
- NMI is separate: the processor board's timer and break sources, latched in register 7.
- Most boards (SD Card, Sound, PS2, Video, Graphics, Blitter) use the Flags & Interrupt component board: reading
  Flags gives D6 Enable and D7 interrupt pending, and writing it sets D7 interrupt enable.  Writing back what was
  read with D7 clear turns the interrupt off and leaves Enable on.  It also clears an interrupt that is on, which
  comes back once D7 is set again only if what set it is still there.  The VIA, UART and LCD boards don't have it.

## Main memory contention

There is no arbiter on the main memory bus.  While the SD Card Board's DMA has it (a 512 byte block is about 1,100
processor clocks), a processor access to main memory latches Contention: main memory is shut off until reset and
NMI is held low.  Main memory holds every process's memory, stack and interrupt frames, the kernal's main memory
heap (the SD bounce buffer) and the maths tables that the compiler's multiply and divide routines read.  So:

- A DMA runs only while the processor is in kernel mode, in MPU RAM and ROM, and no process runs during it.
- An interrupt taken during a DMA may only run code that never touches main memory.
- The kernal and the boot loader are built without the maths tables (`MathTables="false"`), so their own multiplies
  and divides don't read main memory.

The Blitter Board's copies have the bus the same way ([`KernalMainCopy`]), and set the same flag while they run.

On Mainboard Full each processor reaches main memory only in its own slot of the clock, and a board masters the bus in
the slot of the processor whose socket it is in.  So a DMA meets only that processor, which keeps off main memory
meanwhile as above, and the others carry on ([On Mainboard Full](kernal.md#on-mainboard-full)).  The same holds for
a satellite's own boards: their DMA meets only the satellite.

The emulator models it ([`CHCP65::SetMainMemoryBusy`], [`CHCP65::IsContention`]): main memory reads `$FF`, writes
are lost and NMI fires, so a kernal that breaks the rule is caught.  TestHCP65Contention checks the model with a
hand assembled program, and the kernal's boot and Blitter tests assert that it was never latched.

## Entry and exit

There is no compiler support for interrupt handlers (the `interrupt` attribute is planned in
[`CppCompilerLib/W65C816.txt`] but not built), so the entry and exit are assembly, `KernalIrq` in
[`Start.asm`]; the C++ is reached by `jsl` once the registers are saved.  Compiled code sets its own D and
doesn't use DBR, so the entry only saves and restores them.

- **From user mode** (the depth is 1: this vector pull counted it up from 0) A, X, Y, S and D go to
  [`gauiKernalIrqSave`] with long stores, as the `COP` handler does with [`gsKernalCall`], and S moves to where
  [`KernalEnterUser`] left the kernal's stack.  No call can be running, because `COP` sets I.  The exit puts S back
  last and `RTI`s from the process's stack.
- **From kernel mode** (a wait let the IRQ in) the registers are pushed on the kernal's stack as usual.

The boot loader's `KernalNmi` ([`StartRuntime.inc`]) pushes nothing but its frame, since an NMI can come
while an IRQ or a call is changing stacks; it saves A in [`guiKernalNmiSave`], counts the timer's tick in
[`guiKernalTicks`] and clears it.  The timer runs at speed 7, a tick every 3.90625 ms, 256 a second
([`KernalInitInterrupts`]).

The kernal's, `KernalNmiTick` in [`Start.asm`], has more sources: on Mainboard Full MPU0's NMI to a
satellite (Break 2) comes at any time, so another NMI can come while one is being handled.  NMI is an edge: a
source latched while another still is makes no new one, and once the handler clears a source the next one nests in
it.  So the handler, still with A and D only and nothing on the stack:

- saves A and D first in [`guiKernalNmiSave`] and [`guiKernalNmiSaveD`], before it clears anything, so nothing can
  nest yet, then copies them to the next of four direct pages at `$C100` ([`KERNAL_NMI_PAGE`]) and works from
  there; a nested NMI takes the page after, and each gives back A and D from its own;
- handles every latched source, clears them, and looks again until none is latched;
- clears Break 1 (Contention) and Break 3 too: nothing else does, and a source left latched holds NMI low, which
  stops the timer's NMIs.  Contention is caught from the emulator ([`CHCP65::IsContention`]), not by the kernal;
- from user mode with the process's turn over, copies the registers to where the process's own go before clearing
  the tick.

On a satellite Break 2 is MPU0's signal to look at its message queues ([`KernalProcessors.h`]), and at its
ring of copies if it has a board that makes them.  The handler makes the copies itself
([`KernalNmiCopies.asm`], [Boards that copy](kernal.md#boards-that-copy)), once no source is latched:

- Break 2 is cleared before anything is looked at, so a signal that comes while the handler looks isn't lost.
- It works from a direct page of its own, at `$C140`, and puts nothing on the stack.  A tick or a signal while its
  board copies nests as any NMI does, and a nested one makes no jobs: one is being made.
- Before each job it looks at its own devices' interrupts.  With one waiting it leaves the rest of its jobs, for
  MPU0's next signal, and returns, so a board's interrupt waits for one job at the most, 0.17 ms.  The tightest is the
  UART Board's: at 115,200 baud its FIFO, interrupting at 8 bytes of 16, can wait 0.69 ms.  The kernal's own calls
  keep interrupts off for up to 0.44 ms while a program only receives, so a job can't be much longer: at twice this it
  lost bytes (2026-12-17).  A program ending keeps them off for about 1 ms on any processor, so a UART that must lose
  nothing then needs RTS/CTS.  Those times were measured at 25MHz; at 20MHz a job's cycles are 0.21 ms, so the
  waiting loop lets a pending IRQ in between the programs it looks at ([`kernal.md`](kernal.md)).  With that the
  FIFO held 14 bytes at the most, over nine slightly different timings (2026-12-26).  SharedCopies' receiving run on MPU1, 4,096 bytes while its board copies, holds it.
- The NMI that takes a process's turn away from user mode makes none, as it has changed the registers' places
  already: MPU0 signals again.

The boot loader has its own entry, `BootIrq` in [`Boot/BootStart.asm`], and the same dispatch: it only runs in
kernel mode.  Before it jumps to OS.SYS it puts every board back in reset, which clears their handlers
([`KernalStopDrivers`]), then sets I and turns the timer's NMI off ([`KernalStopInterrupts`]), so nothing
interrupts while the vectors are replaced.

## Dispatch

The dispatch, `_KernalIrqDispatch` in [`KernalInterrupts.asm`], is assembly (2026-11-05), so no multiply or
divide can creep in from the compiler and it stays small; the handlers it calls are C++.  It reads
registers 0 and 2 once and calls the handler of every interrupting slot, then returns.  If a line is still low the
processor takes the IRQ again after the `RTI`; one pass an IRQ keeps the dispatch short.

The handlers are a table of 20 slots in MPU RAM ([`gasKernalInterrupts`], [`SKernalInterrupt`], 16 bytes each, read
by offset from the assembly): the handler, its context, the board's Flags register, whether it is trusted and
whether it is pending.  [`KernalSetInterruptHandler`] and [`KernalClearInterruptHandler`] change them with I set.
A driver registers through [`CKernalDriver::SetInterrupt`] and overrides [`CKernalDriver::Interrupt`].

| A slot that is interrupting | What the dispatch does |
|---|---|
| Has a handler, the main bus is free | Calls it |
| Has a trusted handler, the main bus is busy | Calls it |
| Has an untrusted handler, the main bus is busy | Writes its Flags back with D7 clear and marks it pending |
| Has no handler | Resets the device (its enable bit written 0 then 1) and sets its bit in the status's `uiStrayInterrupts` |

**Trusted handlers.**  A trusted handler never touches main memory: no process memory, no heap, no multiply or
divide.  It may run while [`gbKernalMainBusBusy`] says a DMA has the bus.  The Video Board's is the one exception: to
move the pointer it touches the frames and the kernal's main memory the pointer's image is kept in, but only when
[`gbKernalMainBusBusy`] says the bus is free, and it passes the blank over otherwise ([Screen and
sprites](kernal.md#screen-and-sprites)).  An untrusted handler is put off: the dispatch quietens its board
itself, through the Flags register in its slot, so deferring needs no driver code, and
[`KernalRunPendingInterrupts`] calls it once the read is over; the handler turns its board's interrupt back on.
Nothing spins in the dispatch while the bus is busy.

**No seldom code.**  An interrupt handler, trusted or not, never calls [seldom code](kernal.md#seldom-code-os3sys).
That code runs from main memory, which the processor can't reach while a DMA has the bus, and an interrupt may come
in the middle of one.  The linker checks it: the dispatch, the kernal's handlers and the exports a driver may call
from its handler are named in `HCP65Kernal.vcxproj`'s `SeldomForbidden`, and the link fails if anything they reach is
seldom, naming the way there ([Seldom code](../../65c64/linking.md#seldom-code)).  A driver is linked apart from the
kernal, so nothing checks that its handler calls only those exports ([Drivers](kernal.md#drivers)).

**Stray devices.**  A device that interrupts with no handler would hold IRQ low for ever.  A board built on the
Flags & Interrupt board comes out of reset with Enable clear, so a reset pulse silences it until a driver enables
it again.  Resetting loses the board's state, which is why it is used only for strays, never to defer a board.

**The handler's contract.**  Quieten the board first (interrupt enable off, or Clear Interrupt), record what
happened (a flag, a counter), return.  No [`malloc`], no file system, no kernel calls.

## Waiting

The kernal runs with I set, and opens it only to wait.  [`KernalWaitForInterrupt`] is `wai`, `cli`, `nop`, `sei`:
`WAI` ends on an IRQ even with I set and goes on with the next instruction, so an interrupt that arrives between
the caller's test of its flag and the `wai` isn't missed; the `cli` then lets it be dispatched.  The timer's NMI
wakes it too, so a wait can time out: callers loop on their flag and [`KernalTicks`].  [`CKernalDriver::WaitFor`]
is that loop for drivers, and a kernel call that waits for a board, a key or the vertical blank sleeps in it: it
sleeps with [`KernalSleepForInterrupt`], so other processes run meanwhile, and the scheduler `wai`s only when none
can ([Scheduler](kernal.md#scheduler)).

Processes run with interrupts on (2026-11-05): they start with `P = $30`, so a board interrupts while a program
runs.  A kernel call starts with I set, because `COP` sets it.

## SD Card Board

[`CKernalSDCard::ReadSectors`] writes the DMA address and counts, turns on the board's interrupt and sends CMD17 or
CMD18.  For each block it sets [`gbKernalMainBusBusy`], writes Read Start and waits for the board's interrupt,
three ticks at most (7.8 to 11.7 ms).  The handler, [`CKernalSDCardBoard::Interrupt`], is trusted: it quietens the
board (interrupt enable off, Clear Interrupt) and only then clears the busy flag and sets the block's done flag.
After the last block the read runs the deferred handlers ([`KernalRunPendingInterrupts`]).  A read into MPU RAM
copies out of the bounce buffer only after its DMA is over.

## Who uses it

| Board | Driver | Handler | Flags register |
|---|---|---|---|
| SD Card | [`CKernalSDCardBoard`] (built in) | trusted | yes |
| Sound | [`Drivers/SoundBoard/SoundBoard.cpp`] | trusted | yes |
| Video | [`Drivers/VideoBoard/VideoBoard.cpp`] | trusted | yes |
| PS2 | [`Drivers/PS2Board/PS2Board.cpp`] | trusted | yes |
| Coprocessor | [`Drivers/CoprocessorBoard/CoprocessorBoard.cpp`] | trusted | yes |
| VIA | [`Drivers/VIABoard/VIABoard.cpp`] | trusted | none |
| UART | [`Drivers/UARTBoard/UARTBoard.cpp`] | trusted | none |

The sound board's interrupt first went to a kernel call of its own, `KernalAudioWait` (`COP 10`, 2026-11-06); since
the board has a driver, modplay sleeps in [`KernalDeviceWait`] on the board's counter instead, and calls 6 to 10
are gone.  The board's handler only signals, and modplay sleeps until it does; the kernal doesn't refill the board
from the process's buffer.

TestHCP65KernalBoot runs modplay with interrupts on, puts a stray device in socket 3 that starts interrupting once
modplay plays, and checks it was reset and that main memory never saw contention.

It then starts the machine eight times and raises a break input's NMI while the boot loader copies OS.SYS's first
page, each time a little further through it, and checks that OS.SYS starts every time.  The boot
loader's NMI stub is where OS.SYS's `BRK` stub goes, and `BRK` returns at once, so an NMI taken then would never be
cleared and would be taken again for ever.

## Not done

- No driver has an untrusted handler, so the deferral path ([`KernalRunPendingInterrupts`], the Flags quietening)
  is used by nothing and tested by nothing.  The plan's quiet routines for the VIA, UART and LCD boards, which have
  no Flags register, weren't built: their handlers are all trusted, so they are never deferred.  An untrusted
  handler registered without a Flags register would make the dispatch write through a null pointer while the bus is
  busy.
- Only the SD read runs the pending handlers; a Blitter Board copy sets the busy flag but doesn't, so a handler
  deferred during one would wait for the next SD read.  The copy also polls the board's count rather than waiting
  for its interrupt.
- `BRK` and `ABORT` return at once.
- C interrupt handlers in the compiler aren't built; the entry and exit stay assembly.
- The LCD and SNES Board's driver doesn't use interrupts.
