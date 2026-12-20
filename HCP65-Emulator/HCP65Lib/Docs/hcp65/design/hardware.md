# The Hardware

[Memory Map](../memory-map.md), [On-board Registers](../registers.md) and [Devices and Main Memory](../devices.md)
say what the HCP65's hardware does.  This page says where that description came from, how HCP65Lib models the
boards, and what it leaves out.  The program that runs the model is on [The Emulator](emulator.md).

## Where the description comes from

There is no specification of the HCP65 other than its boards: the KiCad projects in `Kicad/Computer`, one folder
per board family (Processor, Main, Memory, SD Card, Audio, Video and the rest; `Component Boards` holds the
standard daughter boards they share).  The memory map, the on-board registers, the kernel mode logic, the device
decode and the main memory channel were read from the schematics' netlists (`kicad-cli sch export netlist`) on
2026-10-31, at my request, and each section of the user pages names the sheet it comes from.  The device boards were
read the same way as each was emulated (the SD Card Board's on 2026-11-05).  `kicad-cli` rewrites the
project it exports from, so it is run on a copy (the recipe is in `CLAUDE.md`).

The site's build checks the memory map's kernel mode tables and the registers' addresses against the HCP65 MPU
Address Decode board itself: LogiCim simulates its schematic through every address and mode and prints each chip
select's ranges (`#!text LogiCim --decode`, `Website/tools/check_decode.py`), and a row that differs fails the build.

Reading the netlists found mistakes in the schematics, which I corrected there on 2026-10-31:

| Where | Wrong | Corrected |
|---|---|---|
| Processor Board, Address Decode V2 to V3 | The `~Main` labels were the wrong way round | Kernel mode has main memory from `$200000`, user mode all 16MB |
| HCP65 Kernal Mode | The interrupt depth counter's outputs were labelled in reverse order | I ruled the counter isn't reversed: `#!kicad HCP65 Kernal Mode:IC9`'s Q labels were fixed |
| Main Memory Channel | Each socket's two window bits were swapped | The lower data bit is the low bit of the window |
| Audio Clock | The DAC's `#!kicad Audio Clock:~WR_B` came from the '138's Y3 | Y5, with A0 kept on Q2: Q1 would change A0 on the same edge that ends each write |

No board had been made then, and these boards' PCBs haven't changed in git since.

Later readings put each board's faults in a file beside its schematic, `<board> Faults.txt` (for example
`Kicad/Computer/SD Card/SD Card Board/SD Card Board Faults.txt`, first written on 2026-11-05): what is wrong, what
it does, and the fix.  The emulator follows the boards **as they are meant to work**, not as they are drawn, and a
header comment says so where the two differ ([`HCP65Lib/HCP65SDCard.h`], [`HCP65Lib/HCP65LCD.h`],
[`HCP65Lib/HCP65Blitter.h`], [`HCP65Lib/HCP65Graphics.h`], [`HCP65Lib/HCP65Video.h`], [`HCP65Lib/HCP65PS2.h`]).
When what is meant isn't clear from the schematic, I say, and the ruling goes in the faults file: kernel mode is the
clearest case (`Kicad/Computer/Processor/HCP65 Kernal Mode/Kernal Mode Faults.txt`).

## Kernel mode

The [kernel mode](../memory-map.md#kernel-mode-and-user-mode) rule is mine (2026-10-31, and in full on 2026-11-20): the
interrupt depth count is zero in user mode and above zero in kernel mode, and kernel mode is
forced until the Native Latch is set.  The Kernal Mode sheet's gates as drawn do something else (they AND the
count's bits, and hold kernel mode off once the latch is set); the faults file gives the fixes.

[`CHCP65`] decides the mode in one place, [`CHCP65::UpdateMode`]: kernel mode is a non-zero depth or a processor
that hasn't yet been native.  [`CFastW65C816`] tells it of the bus events that change the count or the latch
through its signal callback (the vector pull, the vector's second byte, `RTI`'s opcode, the first switch to native
mode, `WDM`).  The depth counts up on the vector pull, but the mode only changes for the vector's second byte: the
board latches the mode at the end of each cycle, so the vector's first byte is read in the mode interrupted.  That
is why every process's bank 0 holds a copy of the kernal's vectors.  `RTI` counts down and changes the mode at its
opcode fetch, so its pulls come from the stack it is returning to.

## How HCP65Lib models it

### The processor and its memory

[`CHCP65`] is built on a [`CFastW65C816`] (MicroprocessorLib's instruction level W65C816), with the processor
board's memory, its registers, the main memory channel, a debug port and twenty device slots.  The processor's
reads and writes go through two callbacks that decode the address as the board does: the mode, the RAM/ROM swap
before the Native Latch, the device slots, and in user mode the bank remap through the table at `$070000`.  The one
exception is the common case: in kernel mode after the swap, MPU RAM is the processor's own flat block (its "hole"
is closed), so the kernal's accesses to MPU RAM cost no callback.

Main memory is the machine's, not the processor's ([`CHCP65MainMemory`], `MultiprocessingPlan.txt` B1): a processor
alone (the Small Mainboard) has one of its own, and the Full Mainboard's three processors share one
([`CHCP65::SetMainMemory`]).  The memory boards are in the first processor's sockets, as only MPU0's have the window
selects.  Main memory is a table of 256 bank pointers ([`CHCP65MainMemory::Map`]), filled from each memory board's chips
([`CHCP65Device::GetMemoryChip`]) at the window the main memory channel gives its socket.  It is mapped again when
a board is plugged in or the channel is written.  A bank no chip answers reads `$FF` and drops writes; two sockets
in one window answer in the channel's socket order.  A chip whose writes its board must see (the Video Board's,
while a pixel write also writes its palette byte) is marked watched and its writes go to
[`CHCP65Device::WriteMemoryChip`].

The MPU ROM is the boot loader's image ([`CHCP65::LoadROM`]); writes to it are ignored.

### Boards

Every board is a [`CHCP65Device`]: [`CHCP65Device::Read`] and [`CHCP65Device::Write`] take the offset in its slot,
[`CHCP65Device::IsInterrupting`] is its interrupt line, [`CHCP65Device::SetHeldInReset`] follows the Device
Reset/Enable registers.  The processor board's registers are slot 0 ([`CHCP65Registers`]) and the main memory
channel slot 1 ([`CHCP65MemoryChannel`]); the rest are plugged in from a mainboard description.

| Board | Class | Notes |
|---|---|---|
| On-board registers | [`CHCP65Registers`] | The NMI timer counts the 32.768kHz crystal once the Native Latch is set.  NMI State's mask is set by every vector pull and cleared by every RTI ([`CHCP65::EnterInterrupt`], [`CHCP65::LeaveInterrupt`]); the timer is brought up to a vector pull first, so an edge in the interrupt's cycles before it is taken after it, as the processor does. |
| Main memory channel | [`CHCP65MemoryChannel`] | Latches nothing resets; the emulator's start with every socket in window 0, the real ones with anything. |
| Memory Board | [`CHCP65MemoryBoard`] | Two 2MB chips, kept through resets. |
| SD Card Board | [`CHCP65SDCard`] | [Below](#the-sd-card-board). |
| Sound Board | [`CHCP65Audio`] | [Below](#the-sound-board). |
| UART Board | [`CHCP65UARTBoard`], [`CHCP65UART`] | Two TL16C550Ds on their own 1.8432MHz oscillators; the far end is the host, or a [`CHCP65Terminal`]. |
| VIA Board | [`CHCP65VIABoard`], [`CHCP65VIA`] | Up to eight W65C22S, two per optional breakout; PHI2 is half the CPU clock (VIA Control's clock holds aren't emulated). |
| PS2 Board | [`CHCP65PS2Board`], [`CHCP65PS2Port`] | Two ports, the line protocol in microseconds; [`CHCP65PS2Keyboard`] is an MF2 keyboard on scan code set 2, [`CHCP65PS2Mouse`] a mouse of three buttons and a wheel. |
| LCD and SNES Board | [`CHCP65LCDBoard`], [`CHCP65LCDController`] | A KS0066 16 by 2 display with its execution times, and two SNES controller latches. |
| Video Board | [`CHCP65VideoBoard`] | Works a line at a time; its memory windows are private. |
| Blitter Board | [`CHCP65BlitterBoard`] | Copies in main memory as the bus master, 2 processor cycles a byte. |
| Graphics Board | [`CHCP65GraphicsBoard`] | A Blitter Board that reads each byte through an offset table. |
| Coprocessor Board | [`CHCP65CoprocessorBoard`] | [Below](#the-coprocessor-board). |
| Clock Device | [`CHCP65ClockDevice`] | MPU0's device 2 on Mainboard Small and Full, made by the mainboard: [below](#the-clock-device). |

Each board makes its own device ROM with DeviceRomLib's [`CDeviceROM`], as the real board's image would be, so the
kernal finds and drives it as it would a real one.  TestHCP65Lib checks each board's ROM against what
[`CDeviceROMSchematic`] works out from its KiCad schematic, so an emulated board and its schematic can't drift
apart unnoticed.

A board whose window is in parts answers a bank at a time: the HCP65 maps main memory with
[`CHCP65Device::GetMemoryChipBank`], which is [`CHCP65Device::GetMemoryChip`]'s banks unless the board says otherwise.

[`CHCP65Mainboard`] reads a mainboard description (an XML file: which board is in which socket, and each board's
own settings such as an SD card's image) and makes and owns the boards.  [`EHCP65Mainboard`] is the mainboard: the
Small Mainboard has sockets 3, 4 and 16 to 19 (1, 2 and 7 are on the board), "Any" has every socket, and the Full
Mainboard (three processors) is refused.  [`CHCP65Mainboard::ChangeBoards`] swaps boards at a system reset and
keeps those taken out, with their memory and cards, for when the same kind is asked for again.

### Time

The processor's clock is the time: every board is driven by CPU cycles.  [`HCP65_DEFAULT_CLOCK_RATE`]
([`HCP65Lib/HCP65.h`]) is 20MHz, the board's MPU clock; the description's `<Mainboard ClockRate>` gives every processor another as
[`CHCP65Mainboard::PlugIn`] plugs its boards in ([`CHCP65::SetClockRate`]), and the kernal measures whichever it is
as it starts.  A board with its own clock converts with
[`CHCP65::DeviceTick`] and [`CHCP65::CycleOfDeviceTick`] (the UARTs' oscillators, the VIAs' PHI2, the PS/2 lines'
microseconds), or [`CHCP65::CrystalTick`] for the 32.768kHz crystal (the NMI timer and the sound board).

A board keeps its own time lazily.  [`CHCP65Device::CatchUp`] is called with the cycle being accessed before every
access to it, and at the end of every run chunk; [`CHCP65Device::NextEvent`] says when its interrupt will next
change by itself.  [`CHCP65::Run`] cuts the run into chunks that end at the earliest of those, so an interrupt is
raised on the instruction it should be, and a write that can move an event (a timer started, a board enabled) ends
the chunk after the instruction.  Nothing is stepped a cycle at a time.

### Main memory contention

There is no arbiter on the main memory bus.  My design (2026-11-05) is that contention shuts main memory off:

- Mainboard Small's Main Memory Full Abort compares the `~Main` lines.
- Main Memory Small Enable latches Contention until reset, forces main memory off and raises an NMI.

So a board that masters the bus (the SD Card Board's DMA, the Blitter and Graphics Boards' copies) owns it until its
transfer ends, and the kernal must keep the processor off main memory meanwhile.

The emulator models this.  The board says until when it has the bus ([`CHCP65::SetMainMemoryBusy`]).  A processor
access to main memory before then latches Contention ([`CHCP65::MainMemoryAccess`], which
[`CHCP65::IsContention`] then answers).  After that, main memory reads `$FF` and writes are lost until reset.

`~Contention` is each processor socket's `~NMI1`.  Its falling edge latches Break 1 in [NMI State](../registers.md),
which shows it and masks it like any source ([`CHCP65::UpdateInterrupts`]).  It stays low until the machine's
reset, so clearing the break or a processor's own reset doesn't bring it back.

Contention is main memory's ([`CHCP65MainMemory::SetContention`]).  On Mainboard Full, Main Memory Full Enable's
`~Contention` goes to all three processor sockets, so every processor latches Break 1.  Only the machine's reset
clears it ([`CHCP65MainMemory::Reset`]).

Neither mainboard drives a processor's `~ABORT`; each is only pulled up.  The abort boards find two masters on main
memory at once, nothing more (read 2026-12-10, `MultiprocessingPlan.txt` B6).

Each processor reaches main memory only in its own slot of the clock (the Triple MPU Clock Generator).  A board
masters the bus in the slot of the processor whose socket it is in, so a DMA meets only that processor:
[`CHCP65MainMemory::SetBusy`] and [`CHCP65MainMemory::IsBusy`] are per processor (Q23).

The kernal's rules for keeping off main memory are on [Interrupts](interrupts.md#main-memory-contention), and its
tests assert contention never happens.  The boards' own bus drivers aren't stopped on the real board; nothing in
the emulator stands for them.

### Mainboard Full's processor devices

Each processor's device 7 is on Mainboard Full itself: MPU0's is the Processor Full Device, and MPU1's and MPU2's a
Processor Small Device ([`CHCP65ProcessorFullDevice`], [`CHCP65ProcessorSmallDevice`]).  They are modelled from
their schematics as intended (`MultiprocessingPlan.txt` H5, B3).

[`CHCP65Mainboard`] makes them, as they aren't in the description.  It links them when it plugs in each processor
([`CHCP65Mainboard::PlugIn`]), and gives each processor its identifier, NMI State's D6 and D7, from the mainboard's
straps.

The Full Device's registers are offsets 0 to 3, bit n-1 of each for MPUn:

- 0, read: the others' requests for MPU0's attention.
- 1: the resets.
- 2: the NMIs.  An NMI goes to the processor's `~NMI2`, its Break 2 input, latched on the edge.
- 3: the IRQs.  An IRQ is the processor's device 7 interrupt line.

A reset clears the board's latches, which holds MPU1 and MPU2 in reset ([`CHCP65::SetHeldInReset`]; the resets
register reads their bits set) and takes away any NMI or IRQ to them.  They stay held until MPU0 lets them go, which
starts them from their reset vectors.

A Small Device's register 0, D0, asks for MPU0's attention, which is MPU0's device 7 interrupt.

Neither board has a device ROM: they decode A0-A4 alone, so the registers repeat every 32 bytes.  The Processor Reset
Device beside the Full Device (its offset 8 resets the machine) isn't emulated, on either mainboard.

### The Clock Device

The Clock Device board is MPU0's device 2 on both mainboards.  It is a BQ4802LY real time clock with a battery, at
the offsets with A4 set (its 16 registers repeat every 32 bytes).  Beside it, at A4 clear, is the Status Device, a
display that is only written, which reads as the bus's pull-ups (`Kernal/ClockPlan.txt` has the schematics'
reading).  It has no device ROM.

[`CHCP65ClockDevice`] is it.  [`CHCP65Mainboard`] has one whatever the mainboard, and plugs it in with MPU0's boards
on Small and Full ([`CHCP65Mainboard::HasClockDevice`]), as it does the processor devices.  It counts a second each
32,768 ticks of [`CHCP65::CrystalTick`], as the chip counts its own crystal.  It counts from the first tick it sees,
so a run gives the same times every time.

The registers are BCD.  As the datasheet says, they are a copy of the counters made each second:

- UTI set freezes the copy.
- A time register written while UTI is set goes to the copy; one written while UTI is clear is lost.
- Clearing UTI starts the counters from the copy, if the copy was written.
- A copy that isn't a date stops the clock until one is written.

12 hour mode, the day of week (which the chip only counts), the alarm, rate and enable registers and the century are
kept as the chip keeps them.  Reset does nothing.

Where it starts: a description's `<Clock Start="2026-12-11T14:35:02" Battery="Flat"/>` (UTC; a flat battery clears
BVF and leaves registers of 0, not a date), else the program's [`CHCP65Mainboard::SetClockStart`]: the emulator gives
the host's time, and the tests leave [`HCP65_CLOCK_DEFAULT_START`], 2026-01-01 00:00:00 (`ClockPlan.txt` Q4).  A
description written back keeps its `<Clock>` tag as read.

### Running the processors together

[`CHCP65Machine`] runs a machine's processors with their shared main memory (`MultiprocessingPlan.txt` B4).  They
keep one clock: [`CHCP65Machine::Run`] gives each in turn a burst of cycles up to the same time, 256 by default, or
one in the exact mode (the description's `Interleave="Instruction"`), in which each runs an instruction and waits for
the others, so the one furthest behind goes next.  The W65C816 model runs whole instructions, so that is exact to an
instruction: enough to show races between processors on main memory, not the order of cycles inside two
instructions.  A processor held in reset or stopped by STP lets the time pass ([`CHCP65::Idle`]).  A breakpoint, a
physical watch or a stop in one processor ends the machine's run ([`CHCP65Machine::GetStoppedProcessor`]).

### The SD Card Board

The board runs its cards in **4 bit mode**, the SD bus with DAT0 to DAT3, not SPI and not 1 bit (2026-11-05): a sector
moves as nybbles on the four lines.  The kernal's driver (`Kernal/KernalSDCard.cpp`, ACMD6
with argument 2 as it brings a card up) and the emulated board are both 4 bit, and must stay so.  The board has
four sockets (two full size, two micro), Flags D0 and D1 choosing which one the bus reaches.  There is no card
detect: the driver probes each socket for a card at start up.

[`CHCP65SDCard`] is the board as it is meant to work, with an SDHC card (block addressed, an image file read and
written a sector at a time, the sectors written kept until it is flushed or saved) in each socket:

- Commands and responses are bit banged through the GPIO register: SD CLK, CMD, DAT0 and DAT3.  The card samples
  CMD on CLK's rise and changes its outputs on the fall, checks each command's CRC7 and ignores a bad one.
- A block read (CMD17, or CMD18 until CMD12) is started by Read Start; the board clocks the card and stores Data
  Count bytes at the DMA address, then latches its interrupt.  The bytes are stored when the transfer ends, timed
  as SD CLK at the CPU's clock: the card's access time of 8 clocks, then two clocks a byte for the data and CRC
  bytes.  As drawn, SD CLK is the MPU clock (Fast CLK).
- A block write is the DAT stream written a byte (two nybbles) at a time to Write Data: start nybble, 1024 data
  nybbles, each line's CRC16, end nybble.  The card checks the CRC16s and gives its CRC status and busy on DAT0.
- ACMD6's bus width is recorded but a read always moves nybbles on four lines, as the board does.

My intent for the board, assuming its faults fixed (2026-11-05): at start up the driver finds the cards in the four
sockets, switches each to high speed 4 bit mode (up to about 50MHz), and a block read uses all four lanes
with Counter 24bit as the DMA address, storing a byte every two SD clocks.  The small mainboard runs the MPU, and
so SD CLK, at about 12.5MHz for testing, and the large mainboard at 25MHz: both within default speed (25MHz at
most), so high speed is only needed above that.  High speed would also need a faster clock and the read latch moved
off the rising edge (item 10 of the faults file).

### The Sound Board

[`CHCP65Audio`] is the board as I was correcting it on 2026-10-31: RAM A plays on the left and RAM B on the right
through the 8 bit stereo DAC, the interrupt is latched until cleared, and enabling the board loads the
counter from Start.  Each tick of the sample clock (the crystal divided by 1, 2, 4 or 8) writes a frame to the DAC.
The frames are kept, unsigned 8 bit left and right pairs, in a buffer under a lock (64K frames, the oldest dropped
when it is full) for the host to play on its own thread; [The Emulator](emulator.md#sound) plays them.

### The Coprocessor Board

[`CHCP65CoprocessorBoard`] is the Coprocessor Board as it is meant to work, with its faults fixed (`Kernal/CoprocessorPlan.txt`
Q7): up to four W65C816s, each a [`CFastW65C816`] in its own 1MB.  Its registers are `DeviceROM`'s description of
`#!kicad Coprocessor Board - Main:B12`'s decode: Clear Interrupt `$400`, Flags `$402` (F0 to F3 are each coprocessor's
`~Reset`), Register `$403` (CAccess0-3 in D0-D3, CRun0-3 in D4-D7), State Low and High `$404` and `$405` (INT0-3, and
Q0-Q3, the coprocessors fitted), and Clear 0 to 3 `$404` to `$407`, repeating every 32 bytes.

- **Memory.**  A coprocessor sees its 1MB again every 16 banks ([`CFastW65C816::SetMirror`]), so its memory is the
  processor's flat block at every bank.  While CAccess *n* is 1 its 1MB is in the board's window (A, then B) at *n* x 1MB
  ([`CHCP65CoprocessorBoard::GetMemoryChipBank`]); while it is 0 that part of the window reads `$FF`.  The memory is
  kept through resets and isn't filled in fill mode.
- **Running.**  A coprocessor runs while it is fitted, CRun *n* is 0, its `~Reset` is high and CAccess *n* is 0.
  Released from reset, it reads its reset vector when it next runs.  On the board a coprocessor clocked without its
  memory would read an empty bus; software never lets that happen (the plan's H8), so the emulator holds it still.
- **INT.**  Touching `$xF:FFFF`, a read or a write, sets INT *n* (the Coprocessor Support's decode; the hole in its
  flat block catches it at any mirror).  The board interrupts while Enable, the interrupt enable and any INT are on:
  the Flags & Interrupt's latch is set on every Main CLK while `~INT` is low, so Clear Interrupt alone doesn't quieten
  it, and clearing INT *n* (Clear *n*) or the interrupt enable does.
- **Time.**  The coprocessors' clock is the board's oscillator, 36MHz unless the machine file says otherwise.
  [`CHCP65CoprocessorBoard::CatchUp`] runs each running coprocessor its clock's share of the CPU's cycles, as
  [`CHCP65::DeviceTick`] converts them, before every access to the board and at the end of every run chunk.  While one
  runs and the board may interrupt, [`CHCP65CoprocessorBoard::NextEvent`] ends a chunk every
  [`HCP65_COPROCESSOR_QUANTUM`] cycles, so an INT is seen within that many.
- **Reset.**  The system reset and the device held in reset stop every coprocessor and hold it in reset with CAccess
  1 (Register `$FF`, Flags 0), as the fixed board's `~Reset` would.  The real board's latches come up random (its Faults
  6), so its driver sets them all when it starts.
- **Debugging.**  Each coprocessor's [`CFastW65C816`] has its own breakpoints and data watches.  One that reaches an
  enabled breakpoint, or reads or writes a watched address, is hit ([`CHCP65CoprocessorBoard::IsHit`]) and ends the
  CPU's run after its instruction, so the whole machine stops; while a running one has either,
  [`CHCP65CoprocessorBoard::NextEvent`] ends a chunk every [`HCP65_COPROCESSOR_QUANTUM`] cycles too, and with neither
  the board runs as fast as before (`Kernal/CoprocessorDebugPlan.txt` D1-D2).  One whose program is counted
  ([`CHCP65CoprocessorBoard::SetProfiler`], P2) runs an instruction at a time, each described to the profiler.

In a mainboard description the board takes `Coprocessors` (how many are fitted, 0 to 4, default 4; they are 0 up) and
`ClockRate` (in Hz, default 40000000):

```xml
<Board Socket="3" Type="Coprocessor Board" Coprocessors="4" ClockRate="40000000"/>
```

The coprocessors run on the runner's thread with the CPU.  Measured on 2026-12-09 (TestHCP65Lib's
`TestHCP65CoprocessorFour`, Release x64): four spinning at 40MHz beside a 10MHz CPU ran 2.5 seconds of the machine in
0.41 seconds, so they need no threads of their own.

### Debugging aids

The board has none of these; they are the emulator's:

- Breakpoints and data watches for each mode ([`CHCP65::GetModeBreakpoints`], [`CHCP65::GetModeDataWatches`]), and
  user mode's for one process ([`CHCP65::GetProcessBreakpoints`]): kernel and user mode see different memory at the
  same address.  Physical watches ([`CHCP65::GetPhysicalDataWatches`]) are at main memory's physical addresses and
  see every access to it, whoever makes it: a process, the kernal, the copier, a board's DMA
  ([`CHCP65::WriteMainAsMaster`], which the SD Card Board's and the Blitter Board's go through).  Reads are watched
  there only in kernel mode, in the copier and by DMA, as a process's own reads are its fetches too.  The first
  access ends the run after its instruction ([`CHCP65::GetPhysicalWatchHit`]), or, in the copier, once the kernal
  sets another process; the kernal giving a bank or starting or ending a process is kept for the debugger
  ([`CHCP65::TakeRemapChanged`]), as a process's addresses may then be other physical ones.
- A debug port ([`CHCP65DebugPort`]): in kernel mode, `WDM` with the signature [`HCP65_DEBUG_WDM_SIGNATURE`] hands it
  the message at X:A ([`DebugLib/HCP65DebugMessage.h`]): a process started or ended, a driver loaded, a bank given
  to a process, the process ID the kernal's copier runs as ([`CHCP65DebugPort::IsCopier`]; the HCP65 gives the
  copier no user mode breakpoints or data watches).  A real W65C816 runs `WDM` as a two byte no-op, so the kernal runs the same on the board.
- Fill mode ([`CHCP65::SetMemoryFill`]): MPU RAM and main memory read `$CC` until written, and each bank the kernal
  gives a process is filled again, so a program that reads memory it never wrote doesn't see a lucky zero.

## Decisions

- The memory map, registers and decode are what the KiCad netlists say (2026-10-31); where a sheet and my intent differ,
  my ruling, recorded in the board's faults file.
- Kernel mode is a non-zero interrupt depth, forced until the Native Latch (2026-10-31; the Kernal Mode sheet's gates
  are wrong).  The vector's first byte is read in the interrupted mode and every process's bank 0 has
  the kernal's vectors (2026-11-20).
- The schematic corrections of 2026-10-31 above (mine): the `~Main` labels, the depth counter's labels (not reversed),
  the channel's bit pairs, the Sound Board's DAC write moved to Y5 with A0 kept on Q2.
- The SD cards run in 4 bit mode, in four sockets; never "simplified" to SPI or 1 bit (2026-11-05).
- Contention is meant to shut main memory off rather than be arbitrated, and does (2026-11-05); the processor must stay
  off main memory during a DMA.
- The MPU clock is 25MHz (an LTC6903), and the emulator runs at it, though the small mainboard being built runs at
  about 12.5MHz; keep 25MHz for now (2026-10-31 and 2026-11-05).  Lowered to 20MHz, and the coprocessors from 40MHz to
  36MHz (2026-12-18).
- The timer's clock is a 32.768kHz oscillator (2026-10-31).
- The emulator models the Coprocessor Board as intended, with its faults fixed, and starts every coprocessor stopped
  and in reset; 40MHz by default, as designed, the machine file's `ClockRate` changing it (2026-12-09,
  `Kernal/CoprocessorPlan.txt` Q6 and Q7).  The coprocessors share the runner's thread, as measured
  [above](#the-coprocessor-board).
- `TestHCP650.asm` was obsolete, and the `startup.asm` once quoted beside the compiler was another W65C816 machine
  (Andre's SFT816), not the HCP65 (2026-10-31); neither is in the repositories now.

## Not done

- The Full Mainboard: [`CHCP65Mainboard`] reads it, with each processor's boards ([`CHCP65Mainboard::IsFitted`],
  [`CHCP65Mainboard::NeedsWindow`]), its processor devices link its processors and [`CHCP65Machine`] runs them
  together, but the emulator app runs only processor 0 until `MultiprocessingPlan.txt` B5.
- The PCBs carry none of the 2026-10-31 schematic corrections.  The Main Memory Channel's PCB had old tracks left
  on `#!kicad Main Memory Channel:IC2`'s pads 12 to 19 after my reroute (DRC shorts), reported on 2026-10-31.
- The faults found in the faults files are the boards' to fix; the emulator models none of them.  For the SD Card
  Board, as listed on 2026-11-05 (the file has their state): Fast CLK undriven; the Read Function counters held in
  reset; the DAT-zero inverter's polarity; `~Main RD` and `~Main WD` crossed; 5V into the cards; and likely timing
  problems (nybble pairs not resynchronised to the start bit, extra SD clocks in a write, no high speed mode).
- SD high speed mode (CMD6), multiple block writes, and card detect.  The kernal's driver and the board run at
  default speed.
- The MPU ROM is flash that can be reprogrammed in place ([Memory Map](../memory-map.md#kernel-mode)); the emulator
  ignores writes to it, so its command sequences aren't modelled.
- The device clock's holds (VIA Control's, and the other boards' Clock Hold Standard) aren't emulated: a device
  access takes the processor's cycles and no more.
- The Clock Device's alarm and periodic interrupts (its interrupt line never goes low), its watchdog, power fail and
  battery backup (the emulated machine never loses power), and DSE's daylight saving.
- A coprocessor clocked while the main bus has its memory doesn't run (it would read an empty bus).  The debugger
  can't see the coprocessors yet (`Kernal/CoprocessorPlan.txt` part D).
- Board State's presence bits beyond S0 (the timer) and S4 (the kernel mode board) aren't documented.
