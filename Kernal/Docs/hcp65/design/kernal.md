# Kernal

The kernal is the HCP65's operating system: it brings up the boards, reads the SD card, loads and runs programs,
answers their kernel calls and owns the screen.  The user pages say what it does: [Starting Up](../boot.md),
[Kernel Calls](../kernel-calls.md), [Memory Management](../memory.md), [Screen](../screen.md),
[Sprites](../sprites.md) and [Console and Shell](../console.md); the hardware it drives is in [Memory
Map](../memory-map.md), [On-board Registers](../registers.md) and [Devices and Main Memory](../devices.md).  This
page says how it is built and why.  Its interrupts have their own page, [Interrupts](interrupts.md).  The FAT code
it reads the card with, the compiler's runtime and the heap are Libc65's and BaseLib's ([Libc65
Design](../../compiler/design/libc65.md)).

The flat images, scaled blits and canaries were planned in ImagesPlan.txt, finished and folded into this page (the
plan is in HCP65's history up to 27b9f9d).

## Two images: the boot loader and OS.SYS

The kernal was started on 2026-10-31 as the processor board's ROM.  Since 2026-11-16 the ROM holds only a boot
loader ([`Boot/Boot.cpp`], [`Boot/BootStart.asm`]) and the kernal is `\OS\OS.SYS` on the SD card, so the kernal
changes without the flash being reprogrammed.  The boot loader is linked to run from MPU RAM banks 4 and 5, out of
the way of OS.SYS, which it reads into `$00FF00` to `$03FFFF`.

The boot loader brings the machine up exactly as the kernal does because it is built from the kernal's own units:
`HCP65Boot.vcxproj` lists [`KernalStartUp.cpp`], [`KernalMemory.cpp`], [`KernalDevices.cpp`],
[`KernalDriver.cpp`], [`KernalSDCard.cpp`] and its assembly, [`KernalInterrupts.cpp`] and its
assembly, [`KernalBootBlock.cpp`] (which processor it is, and the boot block a satellite copies), and
[`StartRuntime.inc`], the start up they share.  The kernal then starts from the beginning
again, so it never depends on what the boot loader left; each clears the status block ([`SKernalStatus`] at
`$00C000`) as it starts, so a test or debugger reads one place whichever is running.

Both images are built by `hcp65build` from their solutions, as their projects' `HCP65Link` groups say.  TestHCP65Lib's
[`CHCP65KernalBuilder`] builds them for the tests, which give each test card its own OS.SYS and `STARTUP.TXT`.

OS.SYS is the bytes from `$00FF00` to the end of bank 3, 196,864 bytes at most; the kernal's code and data have banks
1 to 3, 192KB.  Its bss follows, then the drivers it loads, then its heap in bank 6.

### Late code, OS2.SYS

By 2026-12-03 the Release kernal was 193,712 bytes and the Debug one no longer fitted (197,458).  So code that runs
only once the SD card is mounted is late code, `\OS\OS2.SYS`.  `main` loads it into MPU RAM's bank 7 at `$070000`,
below the remap table's pages, and later calls [`KernalLate`] ([boot.md](../boot.md#os2sys)).

The linker places there what only the late entries lead to, as much as its 60KB holds ([Late
code](../../65c64/linking.md#late-code)).  The late entries (`HCP65Kernal.vcxproj`'s `LateEntries`) are
[`KernalLate`], [`KernalCopCall`] and [`KernalLoadSeldom`].  With the late code a Release OS.SYS has 132,598 bytes of
code and data and OS2.SYS 61,433, and a Debug one 136,923 and 61,434.  [`KernalLate`] is `noinline`: inlined into
`main`, everything would be early.

### Seldom code, OS3.SYS

Since 2026-12-11 the code the kernal seldom runs is a third file, `\OS\OS3.SYS`, in main memory
([boot.md](../boot.md#os3sys), `SeldomCodePlan.txt`), which runs as fast as MPU RAM and so must be fitted.  The
satellites call MPU0's one copy rather than load copies of their own.  It is what only the seldom entries lead to
([Seldom code](../../65c64/linking.md#seldom-code)).  The seldom entries (`HCP65Kernal.vcxproj`'s `SeldomEntries`)
are:

- [`KernalCallProgram`] (the program calls), first, as OS.SYS had no room left for the loader and the trampolines
  without it, and [`KernalCallThread`] (the thread calls).
- [`KernalSeldomFileCall`] (rename, removing a directory, touch and find).
- [`KernalSeldomSystemCall`] (listing a directory, deleting a file, making a directory, the memory listing,
  unmounting a card, a volume's details and formatting a card).
- BaseLib's FAT write path, compiled C++ again, through its ways in ([`FAT_WRITE_ENTRY`]: [`CFatFile::Write`],
  [`CFatFile::Truncate`], [`CFatFile::Flush`], [`CFatVolume::CreateFATEntry`] and
  [`CFatVolume::FreeDirectoryEntry`]).  The FAT assembly keeps the reading, which booting needs: mounting, opening,
  seeking, reading and closing ([FAT File System](../../libraries/baselib/fat.md#w65c816s-assembly)).
- [`KernalCardVolume`] (a card's volume, mounted the first time a path reaches it).
- [`KernalDebugSlotTable`] (telling the debug port where the slot table is).
- [`CKernalSDCard::WriteSectors`] (sectors written to an SD card), which only the FAT write path and formatting use, with
  the assembly it calls (`KernalSDCard.asm`'s section `text.KernalSDCardWrite`).
- [`KernalStartSatellites`] (MPU1 and MPU2 started, once, just after OS3.SYS is loaded).  Its caller sets the handler of
  the satellites' requests, as seldom code can't lead to an interrupt's.
- [`CKernalConsole::TakeVideo`] (the console taking the Video Board and loading its font) and
  [`CKernalConsole::Control`] (its size, clearing it, its mode and its colour).
- The loaders: [`KernalLoadExecutable`] (a program), [`KernalLoadPlacedHere`] (a coprocessor's program) and
  [`KernalLoadDriverFrom`] (a board's driver).
- What runs once as the kernal starts, after OS3.SYS is loaded: [`KernalReadStartUp`] (`STARTUP.TXT`), and on
  Mainboard Full [`KernalCheckMessages`] (the satellites checked) and [`KernalLoadSatelliteDrivers`] (their boards'
  drivers sent to them).
- [`KernalDeviceInfoCall`] (a board's details, for a program that lists them) and [`KernalMathTablesCall`] (the maths
  tables, loaded once).

With the write path go the files' dates: [`KernalClockNow`] and Libc65's calendar sums, which only the write path
uses.

[`KernalLoadSeldom`] puts OS3.SYS at the start of the highest free main memory banks once OS2.SYS is loaded, and
[`KernalFixSeldom`] points the trampolines in OS.SYS at it.  Built by hcp65build (2026-12-11), below `$40000`:

| Build | OS.SYS free | OS2.SYS | OS3.SYS |
|---|---|---|---|
| Release, before the seldom code | 671 bytes | full | |
| Release, the program calls | 5,891 | 61,439 | 9,122 |
| Release, and the file and system calls | 8,867 | 61,422 | 12,422 |
| Release, and the kernel's time from the clock | 6,567 | 61,422 | 12,460 |
| Release, and the FAT write path | 19,091 | 61,430 | 54,824 |
| Debug, before the seldom code | 3,999 | full | |
| Debug, the program calls | 8,067 | 61,440 | 7,881 |
| Debug, and the file and system calls | 10,995 | 61,432 | 11,545 |
| Debug, and the kernel's time from the clock | 9,223 | 61,432 | 11,461 |
| Debug, and the FAT write path | 20,007 | 61,435 | 58,283 |
| Release, and every card a volume | 24,215 | 61,439 | 59,237 |
| Debug, and every card a volume | 19,071 | 61,439 | 63,299 |
| Release, and a volume's details | 24,215 | 61,439 | 61,182 |
| Debug, and a volume's details | 19,071 | 61,439 | 65,114 |
| Release, and formatting a card | 24,131 | 61,439 | 69,200 |
| Debug, and formatting a card | 18,987 | 61,439 | 74,305 |
| Release, 2026-12-24 | 13,681 | 61,426 | 81,885 |
| Debug, 2026-12-24 | 169 | 61,433 | 90,386 |
| Release, and the loaders, the start and no logger | 37,787 | 61,417 | 101,012 |
| Debug, and the loaders, the start and no logger | 20,706 | 61,438 | 108,792 |
| Release, and the maths tables | 38,743 | 61,435 | 104,442 |
| Debug, and the maths tables | 21,462 | 61,440 | 110,202 |

The rows named for the loaders are with the program and driver loaders, what runs once as the kernal starts and
[`KernalDeviceInfoCall`] seldom, and without BaseLib's logger ([Making room](#making-room)); the last two add
[`KernalMathTablesCall`].  The two rows before all those are the same kernal without them: Debug had 169 bytes left.

Free is measured to the end of the last segment hcp65build lists: the zeroed data after it may run on past `$40000`.

The code that reads an object file can't be seldom, though the loaders that use it are: [`KernalLoadSeldom`] reads
OS3.SYS itself with it.

OS2.SYS stays full: what leaves it for OS3.SYS is replaced by what had spilled into early code, so any change to the
late code moves sections between it and OS.SYS.

The rows above the two for every card a volume were built by an hcp65build from before the compiler took `noinline`
from every declaration of a function, not only its first.  Built by one after it, the same kernal without the cards as
volumes has 25,439 bytes free in Release and 19,807 in Debug, so making every card a volume costs 1,224 and 736 bytes
of OS.SYS and 4,413 and 5,016 of OS3.SYS.

A volume's details are all seldom code (the FAT's count of free clusters 736 bytes, the call 959 in Release): against
the kernal just before them, OS.SYS has 8 bytes less free (the count's bit of bss, and strings moved), as measured
when they were built.  The table gives every card a volume and a volume's details the same 24,215, and formatting's
24,131 is that less FatFormat's 84 bytes of tables: which is out of date isn't settled (the volume's details and
formatting were built in one commit, so the first alone can't be built again to see).  Formatting is seldom code too
([`FatFormat`] 4,977 bytes), and its two tables of cluster sizes with it: the compiler puts constant tables in
`rodata`, which goes with the code that reads it.  The table above was measured with them in `data`, which is never
seldom: OS.SYS has 128 bytes more free than it says.  OS3.SYS is more than a bank: the linker keeps each section
within one, and the loader puts the module at a bank's start.

The linker checks the bus rule: nothing the roots in `SeldomForbidden` reach may be seldom.  The roots are the
interrupt handlers' entries and the exports a driver may call from its interrupt handler.  The exports that use main
memory or the SD card are a second table that isn't a root, so they may reach seldom code; a driver may call them
only from its calls ([Drivers](#drivers)).  They copy to and from a process, use the main memory heap and copies, load
a coprocessor's program and copy the maths tables.  As one root, the exports table kept the FAT write path, which
loading a coprocessor's program reaches, out of the seldom code.

The linker's walk follows sections, so [`Start.asm`] gives each routine after the IRQ and NMI handlers a
section of its own.  Each is kept (`keep`) so it stays in bank 1, where `KernalCop` and [`KernalProcessEntry`] take
the data bank from.

### Making room

When a build overflows, room is made by shrinking and moving code, never by changing the layout.  Above all, a static
helper with several callers is [`KERNAL_NO_INLINE`], because the compiler otherwise copies it, and what it inlines,
into each (the scheduler's sleep was in seven callers at about 1KB each until 2026-12-10).

The libraries' code is copied the same way, so what seldom runs there and has many callers is `noinline` too, with
BaseLib's [`NO_INLINE`]:

- [`CArrayBlockBase::SetArraySize`], which every member that grows or shrinks an array calls: 7,451 bytes of OS.SYS.
- [`CMapBlock::Kill`] and [`CArrayBlockSorted::Kill`], which the reads call wherever they can fail: 1,828 bytes.
- [`Asm65ReadText`], which each of an object's readers calls: 1,701 bytes.

They make room in a Release kernal.  They make none in a Debug one, where nothing is inlined.

BaseLib's logger isn't linked.  BaseLib logs an error as well as returning it, and the kernal, which uses only what is
returned, never initialised the logger: each message was written in the kernal's heap and then dropped.
[`KernalLogger.cpp`] defines the logger's functions and the ones that write its messages, doing nothing, so the linker
never takes BaseLib's.  That is 5,397 bytes of OS.SYS in Debug and 8,118 in Release, and 16KB of zeroed data
([`gaszLogToStringScratchPad`]), which leaves the drivers more MPU RAM.

### Assembly start up, then C++

[`Start.asm`] clears the remap table's pages for process IDs `$F0` to `$FF` and goes on in
[`StartRuntime.inc`]: the stack at `$BFFF`, D at 0, bss cleared (a word at a time when it is under 64KB),
[`KernalInitHeap`], each global's initialiser in link order, then `main` ([`Kernal.cpp`]); when `main`
returns the kernal idles in `wai`.  Everything after the start up is C++ compiled by the project's W65C816
compiler.  Bank 0 holds only the stacks (the kernal's main one and a kernal stack for each process), the direct
page, the status and the page of `jml` stubs and vectors at `$FF00`: the code is in bank 1 onwards and runs at the
address it is linked at.

The kernal has no floats: `NoFloats="true"` makes a float in its code, or in a library function it links, a build
error.  It is also built without the maths tables (`MathTables="false"`), so its multiplies and divides never read
main memory, which matters while the SD Card Board's DMA has it
([Interrupts](interrupts.md#main-memory-contention)).  The kernal loads the tables into main memory the first time a
program linked with them starts (its `UserStart` asks, [`KernalLoadMathTables`]), and INIT asks too ([Libc65
Design](../../compiler/design/libc65.md#maths-tables-and-runtime)).  A program that can't have them goes on:
it has whatever memory holds there.

What else keeps it small:

- Only BaseLib's system allocator is set up ([`CMallocators::InitSystem`]): BaseLib's global memory would add about
  24KB.
- Executables and drivers are chunk files read without hashes ([`CChunkFile::Init`]; [`CChunkFile::InitHashed`] is
  the writer's), so the kernal links no MD5.
- BaseLib's FAT reading is W65C816 assembly ([FAT File System](../../libraries/baselib/fat.md#w65c816s-assembly)): the
  kernal had grown to 194.8KB of its 192KB on 2026-10-31, and `FatVolume.cpp` alone compiled to 63.9KB.  Since
  2026-12-11 the write path is the compiled C++ again, in the seldom code.

### Telling the emulator

[`KernalDebug.cpp`] tells a debugger when a process starts and ends, when a main memory bank is given to a
process, where a driver was loaded, the copier's process ID and where the running stack's canary is
([`KernalDebugProcessStarted`], [`KernalDebugBank`], [`KernalDebugCopier`], [`KernalDebugSeldom`],
[`KernalDebugStack`] ...).  It fills an
[`SHCP65DebugMessage`] and executes `WDM` with its address in X:A.  A real W65C816 runs `WDM` as a two byte no-op,
so the kernal tells on every machine without checking that anyone listens; the emulator's debug port hears it.
This replaced a Debug Port board on 2026-11-08, freeing a socket.

## Starting up

[`KernalStartUp`] is the part both images run: it clears the status, sets up the system allocator, scans the
sockets' device ROMs ([`KernalScanDevices`], [`SKernalDeviceROM`]), gives the memory boards their main memory
windows ([`KernalInitMainMemory`]), measures the processor's clock and starts the NMI timer
([`KernalInitInterrupts`], [below](#processors-clock)), starts the built in drivers
and mounts the first SD card with a FAT volume.  Each step that works says so in the status, so a start up that
stops says where ([Status](../boot.md#status)).  The only built in driver is the SD Card Board's,
[`CKernalSDCardBoard`], for up to two boards: the boot loader needs it before any file can be read.

The kernal's `main` then loads the other boards' drivers from the card, starts the console and the screen, reads
`\OS\STARTUP.TXT` and runs the program it names as process `$FF`.  When that program exits it records its heaps'
peaks in the status for the tests.  The boot loader instead puts every board back in reset and stops the interrupts
([`KernalStopDrivers`], [`KernalStopInterrupts`]) before it copies OS.SYS's vectors over its own and jumps.

### Processor's clock

The kernal doesn't assume the processor's clock: it measures it against the 32.768kHz timer each time it starts,
on every processor.  So the same OS.SYS runs at whatever the board's oscillator is set to (20MHz, or the emulator's
`<Mainboard ClockRate>`).

[`KernalInitInterrupts`] sets the timer to its fastest tick (3.90625ms).  Then, with NMIs masked,
[`KernalCountClockLoops`] (`KernalInterrupts.asm`) waits for the timer's latch in NMI State and counts a loop of
known cycles until it has latched 16 more times, 62.5ms.  The loop's cycles, the start's, each tick's and each time X
wraps are the W65C816's cycle counts ([`KERNAL_CLOCK_LOOP_CYCLES`] and the rest, `KernalInterrupts.h`).  The count
is good to a loop's 14 cycles at either end, 224Hz, and the rate is rounded to the nearest kHz.

The rate is [`guiKernalClockRate`], exported to drivers, the status's `uiClockRate`, and a program's
[`KernalGetClockRate()`].  The Video Board's driver works out its modes' cycles a line from it
(`gauiVideoLineCycles`, for the pointer's moves in the blank).

Measuring adds up to 66ms to a start; at the tests' 4GHz that is 266M cycles of the emulator's time.

### On Mainboard Full

Every Processor Board has the same ROM and runs the same OS.SYS, so one kernal has two roles
([`KernalProcessors.h`]): MPU0 is the master, which has the SD card and the file system, and MPU1 and MPU2 are
satellites.  `main` asks NMI State which processor it is on ([`KernalProcessorNumber`]).  MPU0 starts the satellites
once its card is mounted and its late code loaded ([`KernalStartSatellites`]): it can't simply let them boot, as
their boot loaders can't reach the card, so it puts OS.SYS and OS2.SYS in main memory as a boot block for them to
copy ([Starting Up](../boot.md#on-mainboard-full)).

- The boot block is where the tables go later, the first memory board's first banks, at a place a satellite's boot
  loader can find without being told.  Its four banks hold the largest OS.SYS and OS2.SYS (258,560 bytes with its
  header).
- MPU0 reads both files from the card again rather than copying its own MPU RAM: its data has changed since it
  started.
- A satellite says it is up by setting a byte in the boot block: nothing else is set up between the processors
  yet.  MPU0 waits for both with a timeout, as the Processor Full Device can't say whether a Processor Board is
  fitted, and holds one that didn't answer in reset again, so a late one can't start from a block the tables
  have since overwritten.
- MPU0 finds the Processor Full Device by writing and reading back its register 1: it has no device ROM.  Device 7
  stays enabled on Mainboard Full, since putting it in reset would hold MPU1 and MPU2 again.

Once they are up the processors talk through messages ([`KernalSendMessage`], [`KernalReceiveMessage`]): a
queue in main memory for each direction between each pair ([`SKernalShared`], which MPU0 makes and names in the boot
block), each with one writer and one reader and 8 bit indices, so nothing needs an atomic instruction.  MPU0 signals
a satellite with an NMI, its Break 2, through the Processor Full Device; a satellite signals MPU0 with its Processor
Small Device's request, MPU0's device 7 interrupt, whose handler signals every satellite in turn, so MPU1 and MPU2
reach each other through MPU0.  A satellite's kernal answers its messages and otherwise waits
([`KernalSatellite`]); after the satellites are up MPU0 checks it all and says what it found in the status's
`uiMessages` ([`KERNAL_MESSAGES_PONG`]).

- A message is 16 bytes: a type, the sender, a tag and 12 bytes of data; a queue holds 16.  A full queue is the
  sender's to deal with ([`KernalSendMessage`] returns false).
- The request is a level the satellite raises, so MPU0 can't lower it.  The satellite counts its raises in main
  memory and MPU0 notes the count it has seen before it answers with an NMI; the satellite's NMI handler lowers the
  request only if MPU0 has seen every raise.  An NMI that merges with another is lost, so every processor looks at
  its queues whenever it wakes: a lost signal costs at most a tick (3.9 ms).
- A signal isn't left for the tick: MPU0's scheduler looks for what can run again once it has served a message
  ([`KernalSchedule`]), and a satellite's main context, which reads its answers, can run as soon as one is signalled
  ([`KernalIsReady`]).  Otherwise every forwarded call would take a whole tick; as it is, a call takes the time of
  its work, 2.5 ms for the shortest (share.exe's Calls check, Release, 2026-12-16), if MPU0 has nothing else to run.
- MPU0 signals a satellite with an NMI rather than an IRQ: the Full Device's IRQ line is a level the satellite
  can't lower, and a satellite in kernel mode has interrupts off.  The IRQ line isn't used.
- The satellites don't stop for MPU0's DMA: each processor reaches main memory only in its own slot of the clock, and
  a board masters the bus in the slot of the processor whose socket it is in, so the SD Card Board's blocks and a
  Blitter or Graphics Board's copies meet only their own processor, which keeps off main memory meanwhile as on the
  Small Mainboard.  (The kernal first paused the satellites around each, from a reading of the hardware that had a
  DMA meet every processor; the reading was corrected, and the emulator's model with it.)
- MPU0's check: a ping to each satellite, MPU1 pinging MPU2 through MPU0, and a block read from the card while the
  satellites write main memory without stopping, which would latch Contention if a DMA met them.

A call for something MPU0 owns, the files, goes to it as a message ([`KernalForwardCall`]): the caller's remap
page and registers go in its processor's [`SKernalForwardedCall`], and MPU0 runs the ordinary call
([`KernalRunForwardedCall`]) as the process whose page it is, one of the two kept for the satellites ($F0 for MPU1,
$F1 for MPU2), with the caller's page copied in.  So the copies to and from the caller's memory, the low bank copier
and the drivers work unchanged.

- Each processor runs the calls forwarded to it in its forwarding context ([`KernalStartForwarding`],
  [`KernalForwardMain`]): a scheduler entry that isn't a process, `$F0`, with a kernal stack of its own
  (`$C200`–`$CFFF`, [`KERNAL_FORWARD_STACK_BOTTOM`]), so a forwarded call may sleep.  Serving the messages only marks
  a call waiting; the context runs them one at a time, so a call that sleeps holds up the others to that processor
  until it wakes.  Besides the file calls, a satellite's screen calls and clock calls, a call for another
  processor's board and the program calls that reach another processor's programs are forwarded (below).
- A process's forwarded call sleeps until the answer comes ([`KernalSleepForCall`]), so the caller's other processes
  run meanwhile; one process's call at a time from each processor ([`KERNAL_GATE_FORWARD`]).  The kernal's own
  forwarded calls (the satellites' check at start) wait without sleeping, as before.
- The context starts with the scheduler: MPU0's before it checks the satellites, a satellite's once MPU0 has
  checked it.  It isn't a process: the start up program's end leaves it running ([`KernalEndAllProcesses`]).
- A satellite polls a byte MPU0 sets once its pointers in the shared area are written (`uiLateReady`), never the
  pointers: it once read `pfPrograms` half written and called bank 0.
- The scheduler reaches the serving through a pointer KernalLate sets ([`gfKernalServeMessages`]): called directly,
  from the early code, it led to every call's handler, which the linker then had to move out of the late code, and
  the early banks overflowed.
- A satellite's kernal calls with its arguments and buffers in main memory ([`KernalForwardKernalCall`]), never its
  own MPU RAM, which MPU0 can't reach.  Its page maps main memory's banks to themselves.
- One call at a time from each satellite; the caller waits up to 10 seconds, answering other messages meanwhile.
- MPU0's check has each satellite read OS.SYS's size and first bytes through it.

The boards are one list for the machine.  A satellite starts its own boards' built in drivers and describes
its sockets, 16 and 17, in the shared area ([`SKernalSharedBoard`]).  MPU0 reads each driver file those boards name
from the card into its main memory heap and has the satellite load it ([`KernalSendDriver`]); the satellite loads it
with the same loader as MPU0's, reading the module from memory instead of the card ([`KernalLoadDriverFrom`]).
[`KernalDeviceInfo`] lists MPU0's boards, then the satellites' ([`KernalSatelliteBoard`]), with the processor's number
above [`KERNAL_DEVICE_PROCESSOR_SHIFT`] in the socket.

- A satellite that isn't up when MPU0 checks them (not fitted, or not answering) is left out, and so are its boards.
- The loader is seldom code, so a satellite runs MPU0's copy in main memory.  What calls it on a satellite is late
  code, which a satellite's early code doesn't call directly: MPU0 puts the satellite's handler's address in the shared
  area ([`SKernalShared`]'s `pfLoadDriver`), which is the same on every processor, as they all run the same OS.SYS and
  OS2.SYS.
- MPU0 waits up to ten seconds for a satellite to load a driver.  One that doesn't answer may still be reading the
  file, so MPU0 keeps it rather than free memory in use.
- Every program can open any board: an open's index and a handle have the processor whose board it is above
  [`KERNAL_DEVICE_PROCESSOR_SHIFT`], and [`KernalCallDevice`] forwards a call for another processor's board there,
  where its forwarding context runs it; the owner takes its own number off a handle.  The list of boards is MPU0's,
  so a satellite's [`KernalDeviceInfo`] goes to MPU0.  The standard handles, 0 and 1, stay the caller's own.
- A satellite can't signal the other satellite, so a call from one to the other's board goes to MPU0, whose
  forwarding context passes it on (its handle says where), holding up the calls to MPU0 while it waits.
- Handles and files belong to the process they are for, on whichever processor it runs ([`KernalCallerID`]: the
  processor above the shift and the process), not to the page another processor's calls run as.  So does a driver's
  unit: two programs on MPU1 can't both have one coprocessor.  Its owner is a byte ([`KernalCallerOwner`]), this
  processor's process's ID or another's processor and the ID's low four bits, which the handles, the picture and its
  images keep too.  Only the first kind has a page here.
- A driver maps a board's memory into its unit's owner with [`KernalMapDeviceBanks`], the Coprocessor Board's a
  coprocessor's.  For another processor's program it asks that processor's kernal by message and sleeps for the answer
  ([`KernalAskDeviceBanks`]).  MPU0 has the program's page, sent with its call, but only as it was then: another of the
  program's threads can have grown its heap since.  Taken out the same way ([`KernalUnmapDeviceBanks`]), the banks are
  gone from the program before its coprocessor is anyone else's.  The driver is the same for either.
- A handle's entry is taken before the driver opens the unit ([`KernalDeviceOpen`]), with the board's gate held: the
  open can sleep, and the entry chosen before it was given to another program meanwhile.
- The coprocessors are allocated ([`KernalDeviceAllocate`]): a program asks for so many and gets all or none.  The
  kernal does it because a library could only open them one at a time, and two programs that each need three of a
  board's four would each hold some and both fail.  It takes the gates of all the boards of that name at once, opens
  the free units in order, and closes what it opened if there are too few, or too few handles, or the program's
  memory won't take them.  It doesn't queue: no other open waits either.
- When a process ends, its processor tells the others ([`KernalTellProcessEnded`], [`KERNAL_MESSAGE_PROCESS_ENDED`];
  a satellite tells MPU0, which passes it on), and their forwarding contexts close the files and handles it had
  there ([`KernalFreeCallerResources`]).
- A wait on another processor's board waits on that processor, holding its forwarding context and the caller's
  processor's one forwarded call until it is over.  A coprocessor's wait can be seconds, so it is answered at once
  instead (the driver says its wait needs no gate, [`CKernalDriver::IsWaitUngated`]), and the caller asks again
  every [`KERNAL_FORWARD_WAIT_TICKS`] ([`KernalForwardWait`]).  The other boards' can't all be asked again: what the
  Sound Board's and the Video Board's wait for begins with the call.
- A processor that has stopped answering: the caller gives up after the wait's ticks and
  [`KERNAL_FORWARD_TICKS`] more, so a processor that stops answering gives [`KERNAL_DEVICE_NOT_FOUND`] rather than a
  hang.  A processor that answers after the caller gave up still writes the call's registers in the shared
  area, and could spoil the caller's next forwarded call if that has started: only one more than ten seconds late.
- After a forwarded call sleeps, the scheduler puts back the page it runs as, not the context's own
  ([`guiKernalForwardPage`]): calls from the second processor run as `$F1`.

Main memory's banks are MPU0's to give ([`KernalMemory.h`]): it keeps the tables, and gives a satellite a
pool of banks when the satellite asks ([`KernalGiveSatelliteBanks`]).  A satellite's tables have only its pool's banks,
and its main memory heap is its own, from them: when the heap has no room, [`KernalMainMalloc`] asks MPU0 for at least
[`KERNAL_POOL_BANKS`] more ([`KernalAskForBanks`]) and tries again.

- A bank in a satellite's pool is a use of its own in MPU0's tables ([`KERNAL_BANK_SATELLITE`]), not an owner: an
  owner is a process's ID or a shared block's, and a shared block's 1 and 2 would read as MPU1 and MPU2.
- A pool, not a message for each bank, so that mapping banks for a process on a satellite is local.
- A satellite keeps the banks it is given, and MPU0 gives the highest free ones, not a run of neighbours, so a
  satellite's allocation of several banks may need more asks than one.
- [`KernalMainMalloc`] reaches the asking through a pointer only a satellite sets ([`gfKernalAskForBanks`]): the boot
  loader builds `KernalMemory.cpp` without the processors' code.
- A satellite's pool never has low banks, so a satellite has no copier: its processes' banks are all from `$20`
  up, which its kernel mode reaches.

The maths tables are loaded once, by MPU0, into its banks, which every processor maps: MPU0 puts the banks'
numbers in the shared area, and a satellite's maths tables call asks MPU0 to load them ([`KernalAskForTables`],
[`KernalLoadMathTables`]).  MPU0's check has each satellite do so at start, so a Mainboard Full kernal has the tables
before its first program, as INIT would load them anyway.

A satellite runs programs that MPU0 starts on it ([`KernalStartRemote`]).  A program on MPU0 names the processor in
its start call's flags.  MPU0 reads the executable into main memory, with its path after it, and sends it
([`KERNAL_MESSAGE_RUN_PROGRAM`]).  The satellite loads it from there as MPU0's loader loads one from the card: the loader
reads through [`CAbstractFile`], from the card ([`CFatAbstractFile`]) or from bytes ([`CKernalBytesFile`]).  The new
program is a process of the satellite's kernal context.  The satellite tells MPU0 when the process ends, and the
program's parent on MPU0 waits for that as for a process of its own ([`KernalWaitForRemote`], MPU0's table of
[`SKernalRemoteProgram`]).

- The satellite starts its scheduler with the first program it is sent.  Its kernal's main loop
  ([`KernalSatelliteRun`]) becomes the kernal context: it serves messages, starts what MPU0 sent and tells MPU0 of
  ended processes ([`SKernalShared`]'s `pfPrograms`, late code reached as `pfLoadDriver` is).  It then sleeps until
  the next interrupt or tick ([`KernalSleepForInterrupt`]) while its processes run.
- A program is started only from the main loop, never from inside a wait for MPU0 (a load that asks MPU0 for banks,
  say), whose message would otherwise start a load within a load.  The message waits in the satellite until the loop
  reaches it.
- A satellite's processes' file, screen and clock calls go to MPU0 ([`KernalForwardCall`] with the process's
  remap page), as do their calls for MPU0's boards; their other calls run on the satellite.  The process sleeps
  until MPU0 answers.
- A satellite with fewer than two free banks asks MPU0 for more ([`KernalFindFreeBank`] through
  [`gfKernalAskForBanks`]), as its heap does: the last free bank is never given to a process, so asking only when
  none was left would stop a satellite's second program.  A heap growing by several banks asks for what it lacks
  ([`KernalMapHeapBanks`]).
- A program's ID is its processor's number and its ID there ([`KERNAL_PROGRAM_PROCESSOR_SHIFT`]), so the program
  calls take 16 bit IDs.  MPU0's own programs keep their IDs.  The list and the end go to the program's processor,
  whose forwarding context runs them ([`KernalCallProgram`]); HCP65/User's [`KernalNextProgram`] goes on to the
  next processor when one's list ends.  A parent is a program on its child's processor, so a program MPU0 starts
  on a satellite has the kernal as its parent there.
- A program on MPU0 started without a processor named goes to the least busy one ([`KernalPlaceProgram`]): each
  counts 2 for a process that can run and 1 for one that sleeps ([`KernalLoad`]), and MPU0 wins a tie, then MPU1.
  MPU0 asks the satellites ([`KERNAL_MESSAGE_ASK_LOAD`]) when it places one and sleeps for their answers, which its
  message service keeps ([`KERNAL_MESSAGE_LOAD`]), up to a second; asking at each start costs nothing between starts,
  where a count each processor kept up to date would be written at every switch.  A satellite's programs start on the
  satellite (a start from it on another processor isn't built).
- It cost 3.4KB of the kernal's room (2026-12-10), 12.4KB left: MPU0's start and wait, the satellite's start and
  reaping, and the file job that reads the program.

### Boards that copy

The Blitter and Graphics Boards are one pool on Mainboard Full, whichever processor's sockets they are in and
whichever processor the program is on ([`KernalCopyShare.h`]).  Each board copies in its own processor's slot of main
memory's clock, so three can copy at once without meeting.  MPU0 shares the copies out, since a satellite's screen
calls and its calls for a coprocessor come to it anyway: the Video Board's driver and the Coprocessor Board's give it
rows ([`KernalShareRows`]) or a copy ([`KernalShareCopy`]), and wait for all of them ([`KernalFinishCopies`]) before
they answer.

- A job is as many rows as take the time of one copy of [`KERNAL_COPY_JOB_COUNT`] bytes, 2,048, counting
  [`KERNAL_COPY_ROW_BYTES`] for each row's own cost: as long as a satellite's other boards can wait for their
  interrupts ([Interrupts](interrupts.md)).  Twice that made the largest copies a tenth quicker, and lost a UART's
  bytes.  A satellite has one to make and the next waiting
  ([`KERNAL_COPY_JOBS_GIVEN`]), and MPU0 makes one itself when neither has room, so the quickest does the most and
  MPU0 is never idle.  It makes the last one, so a copy that is one job isn't shared: a satellite would only make it
  later.
- The jobs go through a ring in main memory ([`SKernalCopyQueue`]) whose bytes each have one writer, as the messages'
  queues do.
- A satellite makes them in its NMI handler, whatever it was running: a program there loses that time, and the copy
  doesn't wait for its turn to end.  It is the only code that starts a satellite's board, so a job can't come while
  the board's registers are half written.  The handler is in [Interrupts](interrupts.md).
- Scaled rows are jobs too, for the processors with a Graphics Board: MPU0 steps the source and its remainder past
  one job's rows to start the next, with one division for the whole blit.  The offsets are RAM on each board that only
  its own processor can write, so MPU0 works them out once in main memory ([`KernalShareOffsets`]) and a satellite's
  board is given them, as jobs of their own ([`KERNAL_COPY_OFFSETS`]), the first time it is given rows that need them.
  There is room for 1,024, the widest picture's; a blit drawn wider has only those of the pixels inside its clip
  rectangle.  A scaled blit works with a Graphics Board on any processor.
- A fill is rows copied from one line of the value, whose stride is 0, so it is shared as an image is.
- A satellite whose ring hasn't moved for a tenth of a second ([`KERNAL_COPY_TICKS`]) has stopped, or its board has.
  MPU0 takes its jobs back, makes them itself and gives it no more.  The satellite says it has begun a job before it
  looks whether they were taken back, and MPU0 takes them back before it looks whether one was begun; main memory is in
  strict turn, so one of them always sees the other and no job is made twice.  One begun and never done may have its
  board still writing, so that satellite is held in reset first ([`KernalLoseSatellites`]).  Its programs end there as
  if each had exited, but for their result, [`KERNAL_PROCESS_NO_PROCESSOR`]: a parent's wait answers, and the files,
  coprocessors and windows they had through MPU0 are closed.  The main memory it was using isn't got back.
- Who shares a copy out could be the processor the program is on, which would save a satellite's call to MPU0.  It
  stays MPU0: nearly every copy a satellite's program asks for is in a call that is forwarded for the Video Board's
  sake.

## Processes

Up to 13 processes run side by side ([`KernalScheduler.h`]).  Each has a 256 byte page of the remap table in MPU RAM
bank 7 (`$07F000` for `$F0` to `$07FFFF` for `$FF`): the start up program is `$FF`, and a new process takes the
highest ID free from `$FE` down to `$F2`, skipping `$FB`, the copier's.  `$F0` and `$F1` are kept for the Full
Mainboard's forwarded calls, and `$F0`'s entry is the forwarding context.

Each process has a kernal stack of its own, 3KB in bank 0 from `$0400` up ([`KernalStackBottom`]), below the
kernal's main stack (`$A000`–`$BFFF`).  An 8 byte canary at its bottom is checked as the scheduler leaves it, and a
changed one stops the kernal ([`KernalStackOverflowed`]).

The work that never sleeps and goes deepest, the file system's and the loader's, runs on one file stack they all
share, `$D000`–`$FEFF` ([`KernalOnFileStack`]); a call that slept there would halt the kernal.  In the Boot test a
process's stack goes 1,122 bytes deep, the file stack 4,624 and main's 4,880 (2026-12-09).  The calls' handlers are
never inlined ([`KERNAL_NO_INLINE`]): inlined into the dispatch, their locals made one 2.4KB frame on every process's
stack.

A process's life:

1. [`KernalCreateProcess`] loads the executable ([`KernalLoadProcess`]) and puts a frame on the new stack that
   [`KernalSwitch`] pulls as if the process had switched away.
2. The switch "returns" into [`KernalProcessEntry`] and [`KernalProcessMain`], which calls [`KernalEnterUser`].  That
   saves the stack pointer in [`gsKernalCall`] and `RTI`s into the process.  A process starts with `P = $30`: 8 bit
   registers and interrupts on.
3. The exit call, a changed canary or an end asked for makes a `COP` return from [`KernalEnterUser`] instead of to
   the process.
4. [`KernalProcessEnded`] then gives back what the process had ([`KernalFreeProcessResources`]: the screen, handles,
   files, boards and banks), its gates and the console.  It leaves the result for the parent's
   [`KernalWaitForProcess`], and switches away for good.

[`KernalRunExecutable`] (the execute call, and the start up program) is a create and a wait.

### Scheduler

Kernel mode is never preempted.  A process is switched away from only on its way back to user mode, or when a kernel
call sleeps:

- A call that waits sleeps ([`KernalSleepForInterrupt`] in [`CKernalDriver::WaitFor`], [`KernalSleepForEvent`],
  [`KernalSleepTicks`]) and [`KernalSchedule`] runs another; with none to run it `WAI`s on the sleeper's stack.  It
  lets a pending IRQ in before each look ([`KernalTakeInterrupts`]): switch after switch that found something ready
  kept a UART's for over a millisecond.  [`KernalCallDevice`] lets one in too, before it calls the driver, where no
  driver is in a call: at 20MHz a satellite's read of its own UART after a copy job on its board kept the UART
  waiting for 0.78ms, where its FIFO allows 0.69.  A satellite's kernal context lets one in as it looks for its own
  programs, before each, for the same reason: it looks at every signal, with I set.  Sleepers are woken lazily: each records [`guiKernalInterrupts`],
  [`guiKernalTicks`] and the event count as it sleeps, and is ready once what it waits for has changed.
- The timer's NMI (`KernalNmiTick` in [`Start.asm`]) counts the tick and, from user mode once a turn of 5 ticks
  is over, saves the process's registers as a `COP` does and calls [`KernalPreemptCheck`], which switches round robin
  (not, for up to a turn more, from code with I set: [Threads](#threads)).
- An IRQ from user mode calls it too after its dispatch: if the interrupt woke the program with the console, that one
  runs next.
- Every vector pull masks NMIs and every `RTI` unmasks them ([NMI State](../registers.md#7-nmi-state)).  An entry
  from user mode (`KernalCop`, `KernalIrqFromUser`, `KernalNmiSwitch`) unmasks them once S is on the process's kernal
  stack, and `KernalReturnToUser` and [`KernalEnterUser`] mask them before S is the process's again.  Between, kernel
  mode would take an NMI's frame into the kernal's own bank 0 at the process's S: over a kernal stack when that is a
  thread's.
- The masks leave a hole: an edge in the cycles of a `COP` or IRQ sequence before its vector pull is latched by the
  processor and taken right after it, with S still the process's.  So bank 0 stays the process's until the kernal
  claims it ([Bank 0 Claimed](../registers.md#4-bank-0-claimed)): the entries claim it with their unmask, and the exits
  set I, mask NMIs and let it go before S is the process's, so that frame lands on the process's own stack.  The NMI
  handler claims it for its direct pages and puts it back as it found it before its `RTI`, its A kept in bank 4
  meanwhile ([`guiKernalNmiReleaseA`]).

Each process keeps its own call state ([`SKernalCallState`]: [`gsKernalCall`], its arguments, its canaries, the copy
flag), saved and put back with the process ID register at each switch ([`KernalSwitchTo`]).  The copier is never
preempted.

A board's driver is entered by one process at a time: device calls take its gate ([`KernalTakeGates`]), and a
second caller sleeps until the first leaves, so a call that sleeps part way through a driver is safe.  The
Coprocessor Board's wait is the one that takes no gate: it looks only at what the board's interrupt leaves, so other
programs use the other coprocessors while one is waited for.  The console
and the screen have gates of their own; a console wait for a key holds only the input board's.  A gate let go goes
to the first process that slept for it: one that finds it free with another waiting steps aside for a tick, once.
Without that a wait for a key, which lets the input board's gate go and takes it again at once, kept it from an
ending process's [`KernalCloseDrivers`] for ever, and a killed program never ended.  The file system
never sleeps (the SD Card Board's DMA wait doesn't switch), so it needs no gate.

The console's foreground ([`KernalForegroundID`]) is the start up program's, passed to a program it executes and back
when that ends, or given with [`KernalGiveForeground`].  It is a program ID with its processor: MPU0 keeps it, and
mirrors it in the shared area for the satellites.  So on Mainboard Full a program on MPU1 or MPU2 can have it.

A satellite's console and screen calls are forwarded to MPU0 with the caller's flags ([`KernalCallerFlags`]).  Its
wait for a key polls MPU0 every [`KERNAL_CONSOLE_POLL_TICKS`]: MPU0's forwarding context serves one call at a time,
so it must not sleep there.  When a satellite's program ends, MPU0 takes back its screen images and gives the console
back.  MPU0 handles the ends that came before a forwarded call first, as the call's program may have a new process's
ID that an end still to be handled would take from it.

A process in the background:

- reads nothing from the console;
- has its writes, and its changes to the console, dropped unless it was started with [`KERNAL_PROCESS_SHARE`];
- sleeps in its input wait until it has the foreground.

A process whose parent ends is an orphan: it runs on, the kernal's, and is freed as it ends.  When the start up
program ends, [`KernalEndAllProcesses`] ends the rest.

### Threads

A program's threads ([Kernel Calls](../kernel-calls.md#threads), `ThreadsPlan.txt`) are slots of the
scheduler, as its main is: each slot has a kernal stack and a scheduler entry, and its program
([`SKernalProcessEntry`]'s `uiProgram`, [`KernalSlotProgram`]) is the main slot's ID.  Everything a program owns
(its remap page, handles, files, boards, banks, the console) is keyed by that ID, so the switch writes the program's
page to the process ID register ([`KernalSwitchTo`]) and a thread's own page goes unused.  A thread's stack is a room
in the program's bank 0, first fit from `$0200` up ([`KernalFindRoom`]), never within 1KB of main's stack pointer;
its canary is at the room's bottom, and main's moves to just above the highest room while threads run
([`KernalMoveStackCanary`]).  A new thread's kernal stack is given a frame that `RTI`s into HCP65/User's
[`UserThreadStart`], which calls the entry and ends the thread with what it returns.

A thread's `thread_local` data is the bottom of its room, its canary just above it, so a stack grown too far writes
over the canary first.

The thread call that starts it carries the program's block (`__tdata_start` and its size).  The kernal clears the
room's copy ([`KernalClearUser`]) and keeps the copy's distance from the linked block in the slot's call state
([`SKernalCallState`]'s `iThreadDelta`, 0 for main).  [`KernalLoadCallState`] writes that distance to `$F000` in the
program's bank 0 as it switches to the slot, and the compiler adds that word to every `thread_local`'s address
([Start-up and Exit](../../compiler/reference/startup.md#each-threads-own)).

HCP65/User makes the thread's objects before its entry ([`UserThreadBegin`], the `tinit` table) and destroys them from
the thread's own exit list in [`KernalEndThread`].

A program's threads run on its own processor, which may be any processor of the Full Mainboard.  StandardLib's locks
are only in programs that ask for threads, by a define hcp65build passes to the libraries a program links
([Kernel Calls](../kernel-calls.md#threads)).  A break stops every thread (all-stop).

A program in C++ uses BaseLib's classes over these calls: [`CNativeThread`], [`CMutex`], [`CSharedMutex`] and
[`CConditionVariable`].  Libc65 has no `<thread>`, `<mutex>` or `<condition_variable>`: a freestanding implementation
needn't have them, and BaseLib's do the same work.

A static local the threads share has a guard recording which thread makes it.  Another thread reaching it sleeps on
the guard with the same wait on an address a lock uses, until the maker wakes it
([Objects at Run Time](../../compiler/reference/objects.md#static-local-guards)).

A program ends when its main returns, a thread calls exit, or it is ended: [`KernalProcessEnded`] records the
program's result on its main slot once, asks every other slot of the program to end, and frees the program's
resources at the end of its last slot.  The rest end as a killed program does, at their next way back to user mode,
their waits giving up.  The slot doing the freeing isn't asked: its own waits, the console's among them, must work.

The thread calls are one `COP` of their own, with a block ([`KernalCallThread`]), and seldom code: they run when a
thread starts or ends.  Yield and the address waits are `COP`s of their own and resident, since a contended lock
makes them.  They aren't system calls, which run on the file stack where nothing may sleep.  A wait on an address
reads the word with [`KernalCopyFromUser`], so a lock in a low bank works, and keeps the address in its slot; a wake
clears it, and the sleeper is ready once it is clear.

The timer's NMI doesn't end a turn, or boost the foreground, while the P it pushed has I set
([`KernalUserInterruptsOff`]), until a whole turn more from the first tick that found it so (`KernalIsHeld`; I clear
at a look, or a kernal call made with I clear ([`KernalCallSeen`]), starts the count again), however long the turn
has run, in a kernal call too: a few instructions with I set are atomic against the program's other threads, as
Libc65's `<atomic>` expects, and a program spinning with I set loses only its own atomicity, not the machine's other
programs' turns.

### Shared memory

Processes share memory in whole banks ([Memory Management](../memory.md#shared-memory)), the remap table's unit.  So
a block is only entries in each process's page, at banks each process chooses.

A shared bank's owner in [`gauiKernalBankOwners`] is the block's ID, 1 to 8, not a process ID (those are `$F2` up).
So every check that a bank is the caller's (the heap calls, a process's end) passes it by without knowing of blocks.
A block's banks are the physical banks with its ID as their owner, lowest first, so the kernal keeps no list of them:
only how many processes map each block and its size, [`gauiKernalSharedMaps`] and [`gauiKernalSharedBanks`].

[`KernalShareBanks`] makes a block: on MPU0, [`KernalMakeShared`] takes the lowest free banks (kernel mode reaches
them, so a copy into a block needs no copier) and clears them.  [`KernalFreeProcess`] unmaps the blocks a process
still maps before it gives back its own banks, and the last unmap frees a block.  The calls are system calls
([`KernalCallSystem`]); a new block's ID goes back in the call block's result.

On the Full Mainboard the blocks are MPU0's, since main memory's banks are given out by MPU0.  It puts each block's
banks and size in the shared area ([`SKernalShared`]'s `auiSharedOwners` and `auiSharedSizes`,
[`KernalPublishShared`]).  A satellite's share call has MPU0 make the block ([`KERNAL_MESSAGE_SHARE`]), and its first
process to map one asks MPU0 ([`KERNAL_MESSAGE_MAP_SHARED`]) before it checks the banks, so the size it checks
against can't change meanwhile ([`KernalAskShared`]).  The satellite then marks the block's banks with its ID in its
own [`gauiKernalBankOwners`], so the same checks pass them by there too, and counts its own processes mapping it.
MPU0 counts a satellite as one more process mapping the block ([`KernalSatelliteShared`]); when the satellite's last
unmaps it, it unmarks the banks and tells MPU0 ([`KERNAL_MESSAGE_UNMAP_SHARED`], [`KernalDropShared`]), and MPU0
frees the block if nothing else maps it.

### Loading an executable

An executable is an Assembler65Lib object ([`CAsm65Object`]) whose sections are all placed, with a `UserStart` symbol
and, optionally, `UserHeapSize` (what to map at the heap's start before it starts), so the linker's output needs no
new format.  [`KernalLoadExecutable`] reads it as a stream: the chunk file reads through a [`CFatAbstractFile`] over
the open file, and [`CAsm65Object::SetSkipSectionBytes`] leaves the sections' bytes in the file.  Once the banks are
mapped, [`KernalReadToUser`] reads each section straight from the card into the process's banks, a bank's worth at a
time.  An executable can be much bigger than the kernal's 64KB heap (modplay.exe was 756,363 bytes on 2026-11-22); the
first loader read the whole file into the heap, and a 726KB modplay.exe ran the kernal out of it (2026-10-31).

Every section is checked before anything is mapped ([`KernalIsProcessSection`]): code and data go anywhere from
bank 1 up to the maths tables at `$FB0000`, so a program linked without `-limit` can't be loaded over its stack,
the tables or its bank `$FF` ([`KERNAL_RESULT_BAD_ADDRESS`]).  The heap starts at the first bank after the highest
section, or at `$200000` if that is higher, and the loader keeps that bank for each process, so the map and unmap
calls still refuse a bank of the program's own code.

Until 2026-12-02 code and data stopped at `$200000`, where the heap started, and a process saw the tables at
`$400000`: 2MB for code and data, where the whole TestBaseLib is about 3MB.  Nothing in the hardware set that: every
bank of a user mode address goes through the process's page of the remap table.  So the tables moved to the top of a
process's banks, `$FB`–`$FE` (physically they are still main memory's first four free banks), and code grows up from
bank 1 with the heap after it, nothing in the way.  The heap starts at `$200000` for a program smaller than 2MB, as
it always did, so no program's heap moved.  Each program's link still has its own `Limit` (the programs the kernal
loads keep `0x200000`, a check that they haven't grown by accident).  The first big program, TestHCP65Lib's Large
test (4.9MB), loads in about 179M cycles, 7.2 s at 25MHz (2026-12-03): the loader reads the card a bank at a time.

[`KernalMapBank`] gives the lowest free physical bank and doesn't clear it: a program's start up clears its own
bss.  Clearing every 64KB bank cost about 20M cycles of modplay's start up (88M to 68M to sound on, 2026-11-06,
emulator at 25 MHz).  The emulator's fill mode ([`CHCP65::SetMemoryFill`]) fills each bank the kernal reports with
`$CC` instead, so a program that reads memory it never wrote sees the same wrong byte each time.

The loader copies the kernal's vectors (`$FFE0` to `$FFFF`) into each process's bank 0.  The vector pull is what
puts the board in kernel mode, and only from its second cycle: the first vector byte is read in user mode, from the
process's bank 0 ([Interrupts from user mode](../memory-map.md#interrupts-from-user-mode)).  A program that writes
over its copy breaks only itself.

### Canaries

A wild pointer into a bank a program hasn't reaches physical bank 0, which is no one's, so it does no harm, but two
common mistakes stay inside the program's own bank 0, which is always mapped.  The loader writes eight bytes of a
pattern at `$0000` (where a NULL pointer's reads and writes land; the start up puts the direct page at `$0100`,
above it) and at `$0200` (the bottom of the stack's room).  [`KernalCheckCanaries`] compares them at every kernel
call and ends the process with [`KERNAL_RESULT_NULL_WRITE`] or [`KERNAL_RESULT_STACK_OVERFLOW`] if one has changed.  It
says only that it happened since the last call.  The check took the cheapest call from 2,888 to 3,086 cycles
(2026-11-22, `TEST_HCP65_TIME_COP`).

By the next call a thread's overflow may already have written over its `thread_local` data, below its canary, and
failed somewhere else first (2026-12-14: a NULL write in a test whose stack was too small).  So the kernal also tells
the emulator where the running stack's canary is ([`KernalDebugStack`], [`HCP65_DEBUG_STACK`]) each time it switches
to a process or thread, and when main's canary moves.  A message of its own carries it, as a switch can come while
another message is being filled.  The emulator checks every user mode write against it: S below the canary's top, or
a write into it, is an overflow, printed with the program address and S as it happens, and a stop at that address
while a debugger watches ([`CHCP65DebugPort::StackOverflow`]).  A real HCP65 runs the `WDM` as a no-op.

### Bad accesses

The Bad Access board flags a user mode write through a remap entry of 0 and holds IRQ low until register 1 is
written ([Bad Access](../registers.md#1-bad-access)).  [`KernalTakeBadAccess`] reads the flag and clears it, and both ways
in from user mode ask it before another process can run: [`KernalPreemptCheck`], for an IRQ and for the end of a turn,
and [`KernalCopCall`].  So the flag is always the running process's.  It isn't in the IRQ dispatch, which finds no device
interrupting and calls nothing.

[`KernalInitInterrupts`] finds out whether the board is fitted from Board State's S11, and a flag without it isn't
believed: nothing drives register 1's D0 then.  It is still cleared, or a board the kernal couldn't see would interrupt for
ever.  The circuit, its timing and what is left to do are in `Bad Access Detection.txt`, beside the Processor Board's
schematic.

## Kernel calls

A call is `COP n`, the call's number in the instruction's signature byte, with A the address of its arguments on
the process's stack ([How a call is made](../kernel-calls.md#how-a-call-is-made)).  `BRK` is kept for breakpoints
(2026-10-31); the kernal's `BRK` and `ABORT` handlers return at once.

The `COP` frame is pushed on the process's stack, but by the time the handler runs the board is in kernel mode and
bank 0 is MPU RAM, so S points at the right offset in the wrong memory.  `KernalCop` in [`Start.asm`] therefore
saves the registers with long stores into [`gsKernalCall`], not on the stack, then moves S to where
[`KernalEnterUser`] left the process's kernal stack.  [`KernalCopCall`] reads the signature byte through the remap
table, checks the canaries and switches on the call.

Calls read and write the process's memory through its remap page, a bank at a time ([`KernalUserPointer`],
[`KernalCopyToUser`]); an address in a bank it hasn't is refused, so a call can't reach another process's memory or
the kernal's.  [`KernalSetKernalCopy`] lets the console hand drivers its own buffers through the same calls.  The
device, system and screen calls are one `COP` each with a block in the process's memory ([`KernalCallDevice`],
[`KernalCallSystem`], [`CKernalScreen`]), so new calls don't use up signature bytes.  Calls 6 to 10 were the sound
board's until it had a driver, and are no longer used.

## Drivers

Each board in a socket has a [`CKernalDriver`]: [`CKernalDriver::Init`] takes it out of reset and
[`CKernalDriver::Kill`] holds it in reset again.  A driver is told which process opens each unit; a process has the
whole board unless the driver lets units be opened separately (the UART Board's two ports).  The kernal has 32
handles for all processes together.  The console opens the boards it uses as process 1, which no program is, so it
keeps them across programs.

Every driver but the SD Card Board's is a file on the card, `\OS\Drivers\` plus the name its device ROM gives
([Drivers](../devices.md#drivers)), so a new board needs no new kernal.  [`KernalLoadDriver`] loads a file once,
however many boards name it, and asks its `KernalCreateDriver(index)` for a driver for each.

A driver file is a relocatable module: an Assembler65Lib object with one section, `module`, whose imports are kernal
names.  [`KernalPlaceDriver`] puts it in MPU RAM, reads its bytes straight from the card, relocates it and runs its
globals' constructors.  Its place is after the kernal's bss and the drivers before it, within one bank and below the
heap ([`KernalDriverMemory`]); drivers are never unloaded.  A driver that fails to load (a short file, a name the kernal
doesn't export, no room) gives its place back: [`KernalLoadModule`] keeps what room there was before it, and none of the
driver has run by then.

A driver that doesn't fit in the rest of a bank starts the next, and the rest is kept as a gap for a later driver that
fits in it ([`KERNAL_DRIVER_GAPS`] of them).  Drivers load in slot order, and the Video Board's, most of a bank,
skipped the end of the kernal's bank, which left the PS2 Board's after it no room on the Small Mainboard
(2026-12-17).

The names a driver may import are the two tables in [`KernalExports.asm`], searched by [`KernalFindExport`];
a name that isn't there stops the driver loading ([`KERNAL_LOAD_MISSING_EXPORT`]).  The first is what a driver may
call from its interrupt handler too; the second, what uses main memory or the SD card, it calls only from its calls
(Load, Read, Write, Control and the rest), as a DMA or a Blitter copy may have main memory while an interrupt handler
runs.  Only the first is the seldom code's forbidden root ([Two images](#two-images-the-boot-loader-and-ossys)), so
the second may reach seldom code; a driver's interrupt handler touches only its board's registers and MPU RAM.  A C++
function has two entries, one taking its arguments on the stack and one with a suffix for those it takes in
registers, and both are exported when drivers call it directly.  [`CKernalDriver`]'s virtual functions are exported
because a driver's vtables hold the ones it doesn't override.  The table's length is worked out by the assembler, so
adding an entry is enough.

## File system

Every card is a volume, BaseLib's [`CFatVolume`].  The system card's, [`gcKernalVolume`], is the first card that
mounts, out of the four sockets of the first SD Card Board, as the boot loader finds it; its root is the root of
every path.  Each other card is a directory of that root, `\SDn` for socket `n` of the first board and `\SDb.n` for
socket `n` of board `b` (up to [`KERNAL_SD_MAX_BOARDS`]), and the system card's own socket has no name
([`KernalVolumes.h`]).  Each card is a [`CKernalSDCard`], a [`CFileDrive`] of 512 byte sectors.

- Every call that takes a path asks [`KernalPathVolume`] for its volume, which moves the path on to the part on that
  volume.  It is early code and only looks: a path that starts `\SD` and a digit goes to [`KernalCardVolume`], a
  seldom entry, which reads the card's name and mounts its volume the first time a path reaches it.  A card that
  didn't come up when the board's driver started, or had no volume, is brought up again first
  ([`CKernalSDCardBoard::BringUpCard`]), so a card put in while the machine runs is found.  One that came
  up but can't be mounted is brought up and tried once more, as it may have been changed for another without being
  unmounted: else `mkfs` would take the new card to have no volume, and format it without asking.  [`KernalOpenPath`] opens
  a file on any card, and closes it again when the open fails, as [`CFatFile::Open`] takes its cluster's cache
  before it looks for the file.
- A card's volume and its sector caches are on the kernal's heap, about 2KB a mounted card (1,904 to 2,456 bytes
  measured, as its sector cache grows to three unlocked sectors and those a directory listing locks); the system
  card's are counted in the boot's heap peak, the others only once a path reaches them.
- A listing of the root lists the cards after the system card's own entries, as directories without dates, and
  hides an entry of the root with a listed card's name ([`KernalDirectoryCall`]).  A card is listed if it is
  mounted, or came up and hasn't failed to mount ([`KernalCardListed`]): the listing reads nothing off a card and
  mounts none, so it takes none of the kernal's heap.  A card without a volume is listed until a path into it finds
  none, and isn't after; an empty socket isn't brought up.  `df` without a path mounts the cards it reports
  ([`KernalMountReadyCards`]).
- [`KernalUnmount`] ([`KernalUnmountCall`], the shell's `umount`) refuses while a file on the card is open, else
  unmounts it (FAT32's free count and every cached sector written) and lets the card go
  ([`CKernalSDCardBoard::TakeDownCard`]), so it can be taken out; the next path that reaches it brings it up and
  mounts it again, as a different card may have been put in.  Unmounting a card that isn't mounted succeeds.
- A rename from one card to another fails, as FAT moves an entry only within its volume; the shell's `cp` copies.
  The kernel flushes every mounted volume after a call that changes one ([`KernalFlushVolumes`]).
- [`KernalVolumeInfo`] ([`KernalVolumeCall`], the shell's `df`) gives a volume's size and free space.  The free
  clusters are counted from the FAT ([`CFatVolume::CountFreeClusters`]) the first time a volume is asked for after
  it is mounted, and the volume keeps the count from then on as clusters are taken and given back: FAT32's file
  system info sector holds a count, but another computer may have left it stale, and FAT16 has none.  Counting
  reads the whole first FAT, 1,024 sectors on the 512MB test card.
- [`KernalFormat`] ([`KernalFormatCall`], the shell's `mkfs`) formats a card with BaseLib's
  [`FatFormatPartitioned`]: FAT32, sized by its table (4KB clusters up to 8GB), or FAT16 on a card too small for
  FAT32 (about 33MB).  It writes both FATs, 2,048 sectors on the 512MB card, eight sectors at a time.  It is refused for
  the system card, which has no `\SDn` name, and while a file on the card is open; a mounted card is unmounted
  first, and the card brought up again (it may have been changed since it came up), and the new volume is mounted.
  A sector takes about 1.7ms, so a 16MB card takes 0.3 seconds and a 40MB one 2.2 in the emulator, and a 512MB card
  would take about 4, with the kernel doing nothing else (the file stack doesn't sleep).  The call doesn't ask: `mkfs` does, if [`KernalVolumeInfo`] finds a volume on the card.
- A formatted card has a partition table in sector 0 with one partition, of type `$0C` (FAT32) or `$0E` (FAT16).
  The volume's clusters start on a multiple of 64KB on a card smaller than 2GB, or of 4MB on a bigger one, so a
  cluster isn't split between two of the card's erase blocks.  The kernal and the boot loader mount a card with a
  partition table or without one ([`CFatVolume::FindBiosParameterBlock`]).

- **Commands** are bit banged through the board's GPIO register.  Until the card has its address (CMD3) the clock
  must stay under 400kHz, so the C++ path (one register write per edge) is used; after it, the assembly in
  [`KernalSDCard.asm`], which clocks at about 1MHz at 25MHz.  The CRC7 is a table lookup a byte
  ([`gauiKernalCRC7`]).
- **Reads** are the board's DMA into main memory: CMD17 for a sector, CMD18 and CMD12 for several.  When the
  destination is main memory (kernel addresses from `$200000`) the sectors go straight there; only a read into MPU
  RAM, which the board can't reach, goes through a 512 byte bounce buffer from the main memory heap
  ([`KernalMainMalloc`]).  Each block's end is the board's interrupt; the wait is in [Interrupts](interrupts.md).
- **Writes** are the CPU storing each sector's 521 byte nybble stream to Write Data: after CMD24 for one sector, or
  CMD25 for several one after another, ended by CMD12 ([`CKernalSDCard::WriteSectors`]).  A sector takes about 1.9ms
  at 25MHz on its own and 1.7ms in a run, 1.6ms of it the stream.  The first sector the card refuses ends a run, and
  the ones before it are written.  The FAT code writes a run where a cluster has several changed sectors together.

A sector's three steps after the command are assembly, in [`KernalSDCard.asm`]:

- `KernalSDWriteBlock` stores the stream and works out its CRC16s in one pass.  The four DAT lines' CRC16s are kept
  interleaved, as the 16 nybbles the lines send, which makes them one CRC of 64 bits over the data.  It needs no table,
  and the emulated card checks it with the same sum ([`CHCP65SDCard::LinesCRC16`]).
- `KernalSDWriteStatus` clocks the card's CRC status in from DAT0.
- `KernalSDWaitReady` clocks until the card lets DAT0 go: it is busy while it writes the sector.

Each byte of the stream is a store of its own.  A 16 bit store would send two, as Write Data is at two addresses, but
the board clocks a byte's two nybbles out after its store, so a store in the next cycle would cut the second one short.
The next store has to start five and a half clocks or more after the last ended: the board waits two for the store's
end, then takes one for each nybble and stops.  The emulated board doesn't time the stream, so it wouldn't show the
fault.

`WriteSectors` waits for a busy card, after each sector and after CMD12, for a little over 500ms, then fails with [`KERNAL_SD_WRITE_TIMEOUT`].  The SD
Physical Layer Specification (4.6.2.2) lets an SDHC card be busy for 250ms and an SDXC card for 500ms, and says a host
should wait for longer than 500ms.

The emulated board ([`HCP65Lib/HCP65SDCard.h`]) works as the schematics are meant to; the faults found in them are
listed in the SD Card Board's `SD Card Board Faults.txt` beside its schematic.

### Open files

The file calls (`COP 16`, [`KernalCallFile`] in [`KernalFiles.cpp`]) let a program open files by handle,
as Libc65's `host.h` and so BaseLib's files need them.

The kernal has 64 slots for all processes (BaseLib's tests have up to 48 files open at once; 32 were too few).
A handle is a slot plus one and names the process that opened it, and [`KernalCloseFiles`] closes a process's when
it ends.

Each open file is a [`CFatFile`] with its cluster's buffer straight after it, in one block from the main memory heap
([`KernalMainMalloc`]).  The buffer is given to the file with [`CFatFile::SetCache`] so the FAT code doesn't allocate
it: a 32GB card's clusters are 16KB, a quarter of the kernal's 64KB heap (2026-12-03).

Reads go straight into the process's memory ([`KernalReadToUser`]); writes come from it a bank at a time (a low
bank's through the copier's bounce buffer).  [`CFatVolume::RemoveDirectory`] was written for the calls, in C++
beside the volume's assembly.

[`CFatFile::Seek`] can't go past a file's end, and C's files can (BaseLib's tests do).  A seek past the end keeps
the position in the open file's slot and leaves the file at its end; [`KernalFileTell`] gives the kept position, a
read there reads nothing, and the next write fills the gap with zeros first.

A position is 32 bits, as a FAT file's is.  A seek from where the file is or from its end that would pass 4GB is
refused, as one before the start is, and the position stays where it was: added to the position, the offset would
have wrapped to the file's start.

A file is open any number of times for reading or once for writing, and any other use of it is refused with
[`KERNAL_RESULT_IN_USE`]:

- [`KernalOpenUnused`] looks the file's directory entry up and asks [`KernalFileInUse`] whether an open file's is at the
  same place on the volume.  Every open by a program goes through it, by handle or by path ([`KernalOpenPath`]): the
  file, load, read, write and touch calls and a program being run.
- Deleting and renaming ask [`KernalPathInUse`], which refuses a file open in any way.

Each open file is a [`CFatFile`] of its own, with its own buffer, size and copy of the directory entry, so two of one
file would undo each other's writes.  A file deleted while it was open gave its place in the directory, and its
clusters, to the next file made, which the open one then wrote over.

[`KernalFileSize`] and [`KernalFileFind`] aren't refused: they give the size on the card.  The kernal's own reads of its
system files ([`KernalOpenOn`]) don't ask.

A process's start directory is its executable's folder (2026-12-03); the kernal has no current directory, only
[`KernalProgramPath`]'s answer, and Libc65 keeps the directory and resolves relative paths.

The volume's sector cache holds directory and FAT sectors until it is flushed, and nothing flushed it: a file
written through [`KernalFileWrite`] had its clusters on the card, but its directory entry and FAT chain only in the
cache until it wrote those sectors back to make room (found by T4's test, which reads the card after the program).
So each file and system call that changes the card flushes the volume after it ([`CFatVolume::Flush`]); a write to
an open file reaches the card when it is flushed or closed.

## Memory

[Memory Management](../memory.md) says how memory is shared out.  The reasons:

- The kernal's own heap is MPU RAM bank 6 (since 2026-11-07; it was main memory before), so it is there before the
  memory boards are found, and a machine without main memory can still say so in its status.  Its peak was about
  16KB then.
- What a board must reach goes in the main memory heap ([`KernalMainMalloc`]), a [`CBankMallocator`] that takes
  banks from the top of main memory down while processes take theirs from the bottom up.  One free bank is never
  given to a process, so the heap can always grow by one.
- The maths tables are four banks mapped at `$FB0000` in every process wherever they physically are, so a program's
  runtime reads them at a fixed address ([`User/UserMathTables.asm`]).
- Window 0's lower 2MB, which kernel mode can't reach, is low banks: only a program's heap, given once the others are
  used up, and reached through a copier that runs in user mode, not through the Blitter Board ([Low
  banks](../memory.md#low-banks), [`KernalCopier.h`], `LowBanksPlan.txt`).  So a machine whose programs fit pays
  nothing, and no interrupt handler needs the copier, as none touches a program's memory.  The copier runs inside the
  call, as a process run during another's call does: the call's registers are kept, and an interrupt while it runs is
  dispatched below the call on the kernal's stack.

## Screen and sprites

The screen is the kernal's ([`CKernalScreen`]), not a board a program opens: the kernal holds the Video Board as
the console does, and a program that sets a mode has the picture until it sets text again or ends.  Draws are the
Video Board driver's; a blit's runs are copies in main memory ([`KernalMainCopy`]), which a Blitter Board makes
when the copy is long enough to be worth writing its registers and the processor makes otherwise.  With a board an
image's rows are drawn together ([`KernalMainCopyRows`], [`SKernalCopyRows`]): its flags and count are written once and
then only each row's addresses, about 510 cycles a row of 160 pixels where a copy a row was 1,030 (2026-12-16).  Rows of
an image as wide as the picture follow one another in both, so they are copies of 4,096 pixels and not of a row.

**Images.**  The Graphics Board stretches a sprite by indexing a row with its offsets, which SFT's runs can't be, so
a program unpacks an SFT once into a flat image in its own heap ([`SFTImageMake`]) and gives the kernal a handle to
it.  The image's memory stays the program's and goes when it ends; the kernal keeps only the handle.  The images
are a table of 64 in MPU RAM ([`gasKernalScreenImages`], [`SKernalImage`]), because the drivers read it while a
board has main memory.  A handle is the entry's index (six bits) and a generation counted each time the entry is
used again, so a handle that has gone, or another process's, is refused.  A program's banks aren't next to each
other in main memory, so the image's address is looked up again at each blit ([`KernalUserPointer`]) and a row that
crosses into the next bank is two copies.  SFT blits stay for the console's font and pictures drawn once.

**The pointer** is the mouse in MPU0's PS2 Board's port 2.  The screen opens the port as the console opens the
keyboard ([`KERNAL_CONSOLE_OWNER`]), and keeps it once started.  It starts it at boot, before the start up program,
if a mouse answers there ([`CKernalScreen::TakePointer`]); otherwise at the first [`CKernalScreen::StartPointer`]
that finds one plugged in since.  The first start a program asks for puts it in the middle of the picture.

The driver starts the mouse and makes its packets events in the board's interrupt (`Drivers/PS2Board/PS2Board.cpp`),
which is trusted.  The interrupt only adds and compares: the events go in the port's ring, 16 of them (12 bytes
each, the place in each), and the place is kept in the bounds the screen sets at each mode.  So the pointer moves
however long the program takes to draw a frame.

Reading the pointer takes no gate: kernel mode isn't preempted and the driver's reads don't sleep (a copy to a low
bank does, so each event is taken off before it is copied).  Starting it sleeps for the mouse's answers, at boot or
behind the PS2 Board's gate.  The driver drops what the port had before each command to the mouse, as a mouse
plugged in late sends its self test's bytes unasked.

It is MPU0's board because [`KernalFindDriver`] finds only the processor's own drivers, as for the console's
keyboard.  A satellite's program's pointer calls are screen calls, carried to MPU0 with the rest.  The pointer is
started at boot so that a satellite's program never sleeps in MPU0's forwarding context for the mouse's answers,
holding up the other satellite's calls behind it: only a mouse plugged in after boot is started from there, once.
The cost is port 2, the pointer's from boot whenever a mouse is in it.

The pointer is the picture's holder's.  The picture going back to text, or another program taking it, hides the
pointer, gives it the arrow again and drops the events waiting; the pointer stays where it was.  As it is started,
shown and hidden, the kernal tells the debug port where the driver keeps its place, with a count of the packets taken
after it ([`KernalDebugPointer`]).  So the emulator keeps it under the host's pointer ([Emulator](emulator.md)).

**The pointer is drawn** by the Video driver in the frame shown (`Drivers/VideoBoard/VideoBoardPointer.cpp`).  The
board has no sprite of its own, and the processor can reach only the frame not shown.  At a vertical blank, if no
board has the main memory bus and the line counter says enough of the blank is left, the blank's handler:

1. flips Memory Frame for a moment;
2. puts back what it kept from under the pointer;
3. keeps what is under the new place;
4. draws the image there (both planes, so direct colour is the same);
5. flips Memory Frame back before the first line is shown.

The screen gives the driver the PS2 driver's place ([`PS2_BOARD_GET_MOUSE_PLACE_ADDRESS`]), which the handler reads as
it is.  A flip asked for draws the pointer in the frame it will show, so it is in every picture.  The next blank (or
the next read, write or blit of the frame, if the blank couldn't) takes it out of the frame the program has, so a
program never finds it there.

The rows are copied and drawn by assembly (`VideoBoardPointer.asm`): the C++ took 37 lines of 640 by 480's 45-line
blank to move the arrow, the assembly 11,800 cycles, 15 lines.  A move costs about 2,500 cycles, 77 a pixel and 200 a
row.  So an image is at most 16 by 16, and one a mode's blank can't move isn't taken: 800 by 600's blank is 28 lines,
14,800 cycles at 20MHz (18,500 at 25MHz), which takes 10 by 10 (12 by 12 at 25MHz).

The image and what is kept are in one bank of the kernal's main memory, which the handler reaches only while the bus
is free; the driver's MPU RAM is short.  The handler is still trusted: it doesn't touch main memory while a board has
the bus, and it can't be put off, as a move after the blank would be seen.  It relies on the board taking a change
of Memory Frame in the blank, which the emulator does; the board hasn't been tried.

WinHCP65Lib's windows use it ([Windows](windows.md#input)).  `PointerPlan.txt`, finished, is the record of how it
was built.

**Text scrolls** by the Video Board's row table, not by moving pixels (`Drivers/VideoBoard/VideoBoardText.cpp`).  The
driver keeps the rows of text in a ring: it clears the row that comes in at the bottom, and changes where each line
starts.  It writes the row table only in the vertical blank, as the board loses a pixel to each access while it shows
a line ([Devices](../devices.md#video-board)).

The whole table must fit in one blank, so assembly writes it (`VideoWriteRows` in `VideoBoardRender.asm`).  A row's
first pixel is always a multiple of 256, so only two bytes a line change.  It takes about 250 cycles a row of text,
and 590 from looking at the line counter to the first write: 8,100 cycles for 640 by 480 and 12,650 for 1024 by 768.

An interrupt that comes late may leave too little of the blank.  The handler reads the line counter first, and leaves
a scroll for the next blank when the rest is too short (`HasScrollBlank`).  The next scroll then sleeps until a blank
has come (`WaitLateFlip`), and that blank's interrupt isn't kept waiting.  Text sleeps too, once it owes the other
frame 512 cells.

That limit is for the other boards.  The driver draws what the other frame is owed in one kernal call, with interrupts
off.  Over 1,024 cells it draws the whole screen, which takes about 33 ms, and the PS2 Board's queue of 16 bytes fills
in less: a key typed then was lost.

The cursor blinks by its palette, so that is written only in the blank too.

**Scaled blits** are a Graphics Board copy a row, its offsets mapping each pixel drawn to the nearest image pixel; the
offsets are worked out only when the image's width, the drawn width or the mirroring changes.  The rows are the same
routine's as a plain image's ([`KernalMainCopyRows`]), given a count that doesn't start at 0 and how a row's source
steps: about 300 cycles a row beside the board's, where a routine of their own took 550 (2026-12-17).

In the Sprites demo Maki's frames stay SFT blits: without a Blitter Board her transparent frame was 455,000 cycles as
an image and 144,000 as an SFT (2026-11-22).  With a Graphics Board she is drawn scaled and mirrored from an image.

## Real time clock

The mainboard's Clock Device (MPU0's device 2) is a BQ4802 real time clock on a battery, at device 2's offsets with A4
set ([Hardware](hardware.md#clock-device)); `ClockPlan.txt` is the plan.  It holds UTC, which only the
shell's `date` sets; the zone is the kernel's.  [`KernalClockInit`], called by `main` once the start up has scanned
the devices, finds it by what device 2 reads when the scan found nothing there: it has no device ROM, and its control,
flags and enables registers' unused top bits read 0 where an empty bus reads `$FF`.  It puts it in 24 hour mode with
no daylight saving and no interrupts, never writes the time, and records in the status (`uiClock`) whether it is there
and whether its battery was good.  Only MPU0 has it: a satellite's programs' calls are carried to MPU0 as
[`KernalGiveConsole`]'s are.

[`KernalClockCall`] does the programs' time and zone calls ([Kernel Calls](../kernel-calls.md#time)).  It only
moves the clock's eight time registers, as BCD, with UTI holding them still while they are read or written; the chip
counts on from what was written as UTI clears.  Whether they are a date, and the sums between them and a [`time_t`],
are Libc65's ([`__TimeKernalGet`], [`__TimeKernalSet`]), in the program.

The kernel's own [`time`] reads the registers itself and does the same sums with Libc65's [`__TimeFromRegisters`]
([`KernalClockNow`]).  Its [`localtime`] adds the zone, so the files the kernel writes are dated in local time; with
no clock set they are dated 1980-01-01 00:00, FAT's first date.  [`KernalClockInit`]'s file has its own [`time`] and
[`localtime`], which Libc65's weak ones give way to, so the kernel doesn't link a program's way to the clock.

Only the FAT write path's dates read it, so [`KernalClockNow`] is seldom code with the write path.  While it was
early (until the FAT assembly kept only the reading) it cost 2,300 bytes of OS.SYS in Release,
[`__TimeFromRegisters`] most of it (1,779 bytes, its calendar sums inlined; a loop over the registers made it 772
bytes smaller).

The zone, the minutes local time is ahead of UTC, is a kernel word, 0 at start up, kept until a reset.  The shell
keeps it in `\OS\CLOCK.TXT`, which `date -zone` writes, and gives it to the kernel as it starts, so the kernel has no
file of its own.

## Start-up time

On 2026-11-05 the HCP65 took 14.42 s at 25 MHz from reset to modplay's first sound (360.6M cycles, a sampling build
of TestHCP65Lib on the emulator):

| Part | Seconds |
|---|---|
| Loading modplay.exe (718,721 bytes) | 10.42: the FAT chain 5.90, the SD driver 2.64, copies 1.72 |
| The kernal's file load of the song | 1.38 |
| modplay parsing the song ([`LoadMOD`]) | 2.28 |

The DMA itself was about 1k cycles a sector against about 28k for the bit-banged command around it.  What was done
the same week is in [FAT File System](../../libraries/baselib/fat.md#w65c816s-assembly) (the CRC7
table, the bit banging in assembly, the forward seek, 4KB clusters, CMD18, DMA straight to the destination: 349M to
85M cycles to sound on).  On the kernal's side, files are read straight into the process's banks with no 4KB
staging buffer, the song's patterns are read a pattern at a time ([`MODReadPatterns`]), and the banks a process is
given aren't cleared (88M to 68M, 2026-11-06), about 2.7 s at 25 MHz.

## Not done

- A file being written can't be read by another handle or program until it is closed ([Open files](#open-files)).
  Handles sharing one [`CFatFile`], each with its own position, would allow it.
- The clock's alarm and periodic interrupts aren't used.
- Start-up time hasn't been measured since the boot loader (2026-11-16) and the drivers on the card changed the
  boot path.  The levers left: a smaller modplay.exe (756,363 bytes on 2026-11-22: it links BaseLib, StandardLib
  and SupportLib) and a cluster map for seeks ([Libc65 Design](../../compiler/design/libc65.md#not-done)).
- The emulator models the SD Card Board as its schematics are meant to work, not as drawn: not confirmed yet.
- SD card writes haven't been timed on a real card.  The emulated card is busy for 4 clocks after a sector; a real one
  takes longer, by an amount that depends on the card, and a run of sectors should save more there than in the emulator.
- `BRK` and `ABORT` return at once: no breakpoint or bad access handling in the kernal.
- The Bad Access board isn't made, so on the real machine the kernal knows nothing of a write to a bank a
  program hasn't ([Bad accesses](#bad-accesses)).
- Programs could run in the Video Board's memory, written into the same place in both frames, at the cost of that
  much of the picture (2026-12-03); the loader doesn't do it.
- On Mainboard Full the console's keyboard is one of MPU0's boards.  A keyboard in MPU1's or MPU2's socket is a board
  its programs open, not the console's: the console's wait for a key holds its board's gate while it sleeps, which a
  forwarded board's wait can't do; it is left so (`MultiprocessingPlan.txt`).
