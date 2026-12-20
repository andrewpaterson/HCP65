# The Emulator

[HCP65 Emulator](../emulator.md) is the user page.  How the emulator program is put together: the window, the
thread the HCP65 runs on, sound, the reference build, the debugger's end of the connection, and the test suite that
builds what it boots.  How the boards themselves are modelled is on [The Hardware](hardware.md).

## What it is built from

| Part | Where | Gives the emulator |
|---|---|---|
| HCP65Lib | `HCP65-Emulator/HCP65Lib` | The machine: [`CHCP65`], its boards, [`CHCP65Mainboard`], [`CHCP65DebugTarget`] ([The Hardware](hardware.md)). |
| HCP65Emulator | `HCP65-Emulator/HCP65Emulator` | The program: [`CHCP65EmulatorApp`], its window, input, sound and dialogs. |
| MicroprocessorLib | CommonLibraries | [`CFastW65C816`], the instruction level W65C816. |
| WindowLib | CommonLibraries | The window, its components and dialogs, and the sound mixer. |
| WinGdiLib, WinWaveoutLib, WinInputLib | CommonLibraries | Windows: the window, waveOut sound and raw input. |
| X11Lib, PulseAudioLib | CommonLibraries | Linux: the window and its input, and PulseAudio sound. |
| WinRefLib | CommonLibraries | The reference screen `HCP65EmulatorRef` draws on. |
| EmulatorDebugLib | CommonLibraries | [`CEmulatorDebugger`]: the debugger's channel and server. |
| RasterLib, RasterRenderLib, RenderLib | CommonLibraries | The Board Configuration dialog's picture of the mainboard. |
| DeviceRomLib | `HCP65/Libraries` | [`CDeviceROM`]: each emulated board's device ROM; [`CDeviceROMSchematic`] reads one from a schematic, with KicadLib, for TestHCP65Lib. |

## The program

[`CHCP65EmulatorApp`] is one rooted object that owns the HCP65, its mainboard, the debugger, the runner and the
window.  Each platform has a small `main` that makes the native factories and calls [`HCP65EmulatorRun`]:
[`HCP65Emulator/HCP65Emulator_Windows.cpp`] (WinGDI, waveOut, raw input), [`HCP65Emulator/HCP65Emulator_Linux.cpp`]
(X11, PulseAudio, X11's key and mouse events given to the input as Windows raw input events) and
[`HCP65Emulator/HCP65EmulatorRef.cpp`] (the reference screen, no sound).

[`CHCP65EmulatorApp::Setup`] reads the command line:

- the debugger's arguments;
- `--machine`, a mainboard description (below);
- `--card`, an image for the first SD Card Board's socket 0;
- `--fill-memory` ([`CHCP65::SetMemoryFill`]), `--exit-when-done`, `--keep-card` and `--fast`.

The mainboard descriptions are in `Machines`.  Among them:

- `Mainboard.xml` is the one used without `--machine`.  Board Configuration writes the boards chosen to the
  description the emulator was started with, so to this one without `--machine`.
- `Large.xml`, with a Video Board and three Memory Boards, is for a program that needs the memory.
- `Coprocessor.xml`, with a Coprocessor Board of two coprocessors, is for a coprocessor program and its host.
- `Sound.xml` is the Small Mainboard with the Sound Board where the default has the LCD and SNES Board.  It is for
  ModPlay and the Sound Board's driver.

The windows are drawn with Vulkan and presented through a swapchain
([Backends](../../libraries/windowlib/backends.md)), or with GDI (X11 on Linux) if there's no device that can.
`--gdi` chooses GDI; each platform's `main` reads it before the app is made.

`Setup` loads the boot loader's ROM from TestHCP65Lib's `Output/Boot.rom`.  The test suite builds it, and the card
images the descriptions name: the emulator has no copy of its own.  A debugger that will load the ROM itself
(`--debug-wait`) lets the emulator start without one.

`--exit-when-done` is for a run nobody watches, the IDE's Start Without Debugging and a test suite run from a run
configuration.  The debug port knows when the last process has ended ([`CHCP65DebugPort::HasFinished`]: one ran,
and none is left), with the exit code of the last to end, the start up program's.  The runner then goes on for 100 ms of
the HCP65's time, so the UART can send what the program printed, and stops; the emulator closes with that exit code.
It closes too if the processor stops (the kernal stops when a start up fails), with exit code 1.  The kernal itself
never ends: after the start up program it waits for interrupts, so the clock is no sign.

Watched or not, a program whose stack goes below its canary (the kernal tells the debug port where each running stack
ends: [Canaries](kernal.md#canaries)) is reported on the error stream as it happens, with the
processor, the process, S, the canary and the program address ([`CHCP65EmulatorRunner::ReportStackOverflows`]); the
kernal only finds the broken canary at the program's next call.

`--keep-card` names a file the first SD Card Board's card 0 is written to as the emulator closes
([`CHCP65SDCard::SaveCard`]): what the HCP65 made of the card, for a test's output files.  The card's own file is
left as it was, so the next run starts from the same card.

The HCP65 runs on a thread of its own, [`CHCP65EmulatorRunner`] (EmulatorLib's [`CEmulatorRunner`], which the SFT's
emulator runs on too, with what the HCP65 adds), not in the window's ticks: a modal dialog stops
the ticks, and the machine must keep running under it.  The runner runs the HCP65 to where its clock should be by
now, at most 100 ms of its time at once, and sleeps when it is there; when the host falls behind, the HCP65 slows
down rather than catching up in a burst.  Anything else that changes the HCP65 (a reset, a board change, a debugger
request) pauses the runner first ([`CEmulatorRunner::Pause`]), and its clock starts again from where it
stopped.  With a debugger attached the debugger runs it, and the HCP65's time stands still while it is stopped.

On Mainboard Full the app makes MPU1 and MPU2 where the description fits them, each with the boot ROM MPU0 has and
its own boards ([`CHCP65EmulatorApp::SetUpMachine`]), and the runner runs the three together
([`CHCP65EmulatorRunner::SetMachine`], [`CHCP65Machine`]); a reset is the machine's, after which MPU0's Processor Full
Device holds the others until its kernal lets them go.  The debugger runs the whole machine, MPU1 and MPU2 its
processors after MPU0 ([`CHCP65DebugTarget::SetMachine`], `MultiprocessingPlan.txt` D1).  The processors run in
bursts, or an instruction each in turn in the exact mode (the description's `<Mainboard Interleave="Instruction">`,
[Running the processors together](hardware.md#running-the-processors-together)).

`--fast` ([`CEmulatorRunner::SetFast`]) is for a test suite: the runner runs 100 ms of the HCP65's time at once
and again at once, never sleeping, so the HCP65 runs as fast as the host can, about 290M cycles a second on a fast
host (Release x64, `large.exe`: 2.3 s for what takes 19.5 s at 25MHz).  The HCP65's time then has nothing to do with
the host's, so sound and anything timed by the host's clock are wrong; the program's own timers count the HCP65's
cycles, as ever.

What the window shows comes from the boards across that thread boundary, under each board's lock:

- The screen ([`CEmulatorScreenDraw`]) is the first Video Board's last whole frame, scaled by a whole number so its
  pixels stay square.  It has the focus, and gives each host key going down and up to the [`CHCP65PS2Keyboard`] on
  port 1 of the first PS2 Board, and to the SNES controller whose mapping has the key ([`CSNESKeys`]).
- Under it, while there is an LCD and SNES Board, its display ([`CHCP65LCDDraw`]) and a combo box per controller
  choosing its key mapping.  The mappings are the emulator's, in `SNESMappings.xml` beside it, edited in the SNES
  Key Mappings dialog ([`CSNESMappingDialog`]), whose OK also gives the first controller the mapping it shows.  A
  controller's mapping is the board's, kept in the machine description (`<Controller Port="1" Keys="WASD"/>`),
  which a choice in either writes.
- The HCP65 menu's Board Configuration ([`CBoardConfigurationDialog`]) chooses the mainboard and changes the boards
  in the sockets, over a turning 3D picture of the mainboard with the chosen boards standing in it
  ([`CBoardSceneDraw`]): the Small Mainboard, or Mainboard Full with a Processor Board in each processor socket
  fitted, its sockets placed from its PCB.  The models are KiCad's VRML exports, which take seconds to read, so each
  is read on one of four loader threads when first wanted and cached as a scene file in `Output/ModelsYUp` (y up, as
  every mesh is); the dialog answers meanwhile.  The left button holds the picture still and turns it with the
  pointer; let go, it keeps the speed it was dragged at, which falls back to its slow turn ([`CBoardSpin`]).  It is lit
  by the rasteriser's own light and one half as bright from the other side.  On Mainboard Full MPU0's sockets are one
  column and MPU1's and MPU2's another, each with a check box for whether its Processor Board is fitted; a board
  needing a memory window isn't offered to them, nor one that drives main memory to MPU0's socket 6
  ([`CHCP65Mainboard::Fits`]).  A VIA Board's breakouts are check boxes
  beside its combo box, or on Mainboard Full, whose columns are too narrow, in a row under it.  Choosing another
  mainboard lays the dialog out again where it is ([`CDialog::Fit(int32)`], [`CForm::RemoveAllRows`]), keeping each processor's choices, so a socket
  the other mainboard hasn't got has its board back when it's chosen again; the picture switches mainboards
  ([`CBoardSceneDraw::SetMainboard`]) and keeps the boards' models (`MultiprocessingPlan.txt` Q21).  OK writes
  the description and resets the HCP65; when the mainboard or the processors fitted changed, the app first takes
  every board out and the machine down ([`CHCP65EmulatorApp::TakeDownMachine`]), changes the mainboard
  ([`CHCP65Mainboard::SetType`]) and makes the machine again (`Machines/FullMainboard.xml` is Mainboard Full's
  example).

The window redraws only what changed; `HCP65_EMULATOR_VERIFY_REDRAW` checks each partial paint against a whole one.
`HCP65_EMULATOR_TRACE` prints how far the HCP65 has got each second, and `HCP65_EMULATOR_SECONDS` closes the window
after that many seconds (no use when someone wants to listen).

## Sound

The first Sound Board is heard.  The board keeps the frames its DAC was given, unsigned 8 bit stereo, under a lock
([`CHCP65Audio::ReadFrames`]); [`CHCP65SoundVoice`] is a stream voice in the window's sound mixer that takes them
at the board's sample rate, and the mixer plays on a thread of its own, for the same reason the HCP65 does.  While
the board is disabled it makes no frames and the voice is silent.

The host's sound is a native sound factory: waveOut on Windows ([`CWinWaveoutSoundFactory`]), and on Linux
PulseAudio's simple API, which PulseAudioLib loads at run time (`dlopen` of `libpulse-simple.so.0`), so the
emulator builds and runs without PulseAudio's development files (my choices, 2026-10-31).  The reference build has no
sound factory, and so no mixer.

The emulator runs at the board's 20MHz ([`CHCP65::GetClockRate`]) in real time (25MHz until 2026-12-18).  On 2026-10-31 it played Space
Debris through modplay at that clock on Linux in real time; that it keeps up is what TestHCP65Lib's Boot test at
`TEST_HCP65_CLOCK=25000000` is meant to check ([below](#testhcp65lib)).

## The reference build

`HCP65EmulatorRef` is the emulator on WinRefLib's reference screen: drawn into memory, nothing on a display, no
sound, and no input from outside.  It is to the emulator what `HCP65IDERef` is to the IDE: the IDE's debugger
checks start it (`HCP65_IDE_EMULATOR` names it) and debug programs in it.  It takes the same arguments and
`HCP65_EMULATOR_*` variables and runs from the same folder.  Only the Linux CMake build makes it: there the
emulator's sources are a library that both mains link.

## The debugger's end

[The Debugger](../../ide/design/debugger.md) is the protocol and the IDE's side.  The emulator's side is:

- [`CEmulatorDebugger`], shared with the X65C64 Emulator: the channel from the command line (`--debug-shm`,
  `--debug-tcp`, `--debug-wait`, `--exit-on-detach`, [`EmulatorDebugLib/DebugLaunch.h`]) and the server.
  `--debug-watch-log <file>` has the server write a line to the file for each change to the data breakpoints, each
  watched access that ends a run or a step (a data breakpoint's or not) and each stop and continue, as they happen
  ([`CDebugServer::LogWatches`]): where a data breakpoint's stop went missing, it says whether the emulator saw the
  access and told the IDE.
- [`CHCP65DebugTarget`], the HCP65 as a [`CDebugTarget`]: the W65C816's registers and the process the remap is for;
  two breakpoint spaces, "Kernel" and "User", and user mode's breakpoints for one process; data watches per space,
  and a third watch space, physical main memory, where a process's user address (by its remap page) and kernel
  mode's main memory are aliased ([`CHCP65DebugTarget::GetWatchAlias`]), so the kernal, its copier, a device's DMA
  or another process writing a program's memory stops too (`LowBanksPlan.txt`, decided 2026-12-04; the server fills
  the aliases again when the kernal gives a bank or starts or ends a process).  Each coprocessor is a processor with a
  space of its own after them, its watches its [`CFastW65C816`]'s, and its addresses aliased in physical memory where
  its board's window puts its 1MB, so the host writing a coprocessor's memory stops there too (the server fills the
  aliases again when a board's window moves; `Kernal/CoprocessorDebugPlan.txt` D1).  On Mainboard Full
  (`Kernal/MultiprocessingPlan.txt` D1) the processors are "MPU0", "MPU1" and "MPU2", then the coprocessors: each
  MPU has its own Kernel and User spaces ("MPU1 Kernel", "MPU1 User") after MPU0's "Kernel" and "User", and a
  breakpoint in every space is in each MPU's, as the kernal is the same on each.  A process is named with its MPU
  above its ID (MPU1's process 5 is `$105`), so a process's breakpoints go to its MPU's User space whichever MPU's
  User space they are given in.  The whole machine ([`CHCP65Machine`]) runs; a step of an MPU runs the machine a cycle
  at a time until that MPU has finished an instruction, another MPU stopping at a breakpoint ending it.  Instructions are decoded by what the assembler knows
  ([`CAsmW65C816DebugDecoder`]).  Memory is read and written without touching devices: a device address reads `$FF`
  and a write stops at it.  User mode's memory is read through the remap table of the process the processor board
  names, so a stop in a kernal call can read its caller's stack.
- The processes and modules come from the kernal itself: it tells [`CHCP65DebugPort`] of each process it starts and
  ends and each driver it loads, with `WDM` ([The Hardware](hardware.md#debugging-aids)).  While a debugger
  watches, a process started stops the run before its first instruction, and a driver loaded before any of its code
  runs, so the debugger can bind their breakpoints first.
- The kernal's copier (which moves a program's memory in low banks, [Low banks](../memory.md#low-banks)) runs in
  user mode as a process ID of its own, which the kernal tells the debug port of, but it isn't a process: no user
  mode breakpoint or data watch stops in it, and a step that enters it runs the whole of it to the kernel mode
  instruction after ([`CHCP65DebugTarget::Step`]), so stepping over or out of a kernal call that copies never stops
  there (`LowBanksPlan.txt` C4).  A physical watch the copier writes is held until the kernal sets the program's
  process again, and stops there, in the kernal ([`CHCP65::SetProcessID`]).
- Reset from the File menu goes through the debugger when there is one, so the debugger can tell its client.
- A profiled session ([Profiling](../../ide/design/debugger.md#profiling)) gives the HCP65 the debugger's profilers
  ([`CHCP65::SetProfilers`]) while one counts in kernel or user mode, and its run loop then takes each step through
  [`CHCP65::ProfiledStep`]: an instruction (not an interrupt's entry or a wait) in a space and process counted is fed
  to that program's counter ([`StepW65C816Profiled`]), with S, D and the opcode as the processor sees them.  Without
  one the loop steps the processor as before; a coprocessor's program is counted by its board
  ([`CHCP65CoprocessorBoard::SetProfiler`]).

## TestHCP65Lib

TestHCP65Lib tests HCP65Lib and builds everything the emulator boots.  It runs a group for each of its test files:

| Group | Tests |
|---|---|
| TestHCP65Font | The console font's SFT against its bitmap. |
| TestHCP65Machine | The boot and the modes, a device clock's ticks, the timer, contention, mainboard descriptions and board changes, and each board's device ROM against what [`CDeviceROMSchematic`] works out from its schematic. |
| TestHCP65MemoryBoard | The memory boards and the main memory channel, and fill mode. |
| TestHCP65Audio | The sound board, on its own and played by a program. |
| TestHCP65UART | The TL16C550D on its own, the UART Board, and the terminal and printer at a UART's far end. |
| TestHCP65VIA | The W65C22S on its own, the VIA Board, its interrupt and its breakouts. |
| TestHCP65PS2 | A PS/2 port on its own, a keyboard in one, a mouse in one (and following a computer's pointer), the PS2 Board and its interrupt. |
| TestHCP65Video | The Video Board. |
| TestWinHCP65 | WinHCP65Lib on the PC: its colours and the theme's palette, the keys and input devices, the theme's and fonts' files (a small font, a large one, one past 2,114 glyphs), many windows, and reading a canvas's pixels back. |
| TestRaster65 | Raster65Lib: the small Goober's tables, the bins' triangles, a frame drawn by the C stages on the PC (`Output/Raster65Goober.png`), and the coprocessor programs, assembly and C, on the emulated Coprocessor Board against the PC's vertices, bands and pixels, with their cycles and their errors. |
| TestHCP65Blitter | The Blitter Board. |
| TestHCP65Graphics | The Graphics Board. |
| TestHCP65LCD | The LCD and SNES Board. |
| TestHCP65Debugger | The debug port and target: the kernal's `WDM` messages in either mode, the stops they make, process breakpoints, data watches, and the protocol over them. |
| TestHCP65Kernal | Builds the boot loader's ROM, the kernal (`OS.SYS`), the drivers and the programs with the compiler in the test ([`CHCP65KernalBuilder`], [`CHCP65DriverBuilder`], [`CHCP65ExeBuilder`]), puts them on copies of the blank card, and boots machines described in its `Machines` folder. |

The kernal tests are in groups, run in the order below; `TEST_HCP65_KERNAL_ONLY=<name>` runs one group.

- Boot, UART and VIA.
- Coprocessor, CoprocDebug and CoprocShare (the Coprocessor Board shared by several programs).
- PS2, Mouse, Pointer (the kernal's pointer), PointerDrawn (the kernal drawing it), PointerFull (the pointer from
  Mainboard Full's MPU1, passed between programs) and PointerFollow (the emulator's mouse keeping the kernal's pointer
  under the host's).
- Window, and DRGView (drgview.exe drawing a scene through the coprocessors in a window, its menus and chooser, timed
  by stage).
- Shell, Clock, Cards (every SD card a volume, on two SD Card Boards) and Console.
- Blitter, Copies (what the Video and Coprocessor Boards' drivers copy in main memory, run only when
  `TEST_HCP65_COPIES` names a file for its counts), SharedCopies (the copies shared by the processors of Mainboard
  Full), LCD and Video.
- NoMainMemory, Exceptions, Walk, Large, Print, Program, Multitask and Threads (a program's threads).
- StandardLib0 to StandardLib3: CommonLibraries' TestStandardLib as one program on the kernal, a quarter of its calls
  each.
- Full, FullDebug and Files.
- LowBanks, LowBoards, LowDebug, LowWatch and LowCost.
- Profile (print.exe profiled in its process over the debug protocol, its calls checked against the ones the program
  makes).

What the tests write to `Output` is what the emulator boots (`Boot.rom`, `SDCard.img`) and what the IDE's debugger
checks run on (`BootCard.img`).  So the suite is run before either.

The machine tests read the boards' schematics from `Kicad/Computer`.  A private copy of the test folder needs that
folder linked at the same place relative to it, as it needs the program folders, `Libraries` and CommonLibraries.

The boards' kernal tests (UART, VIA, PS2, Video, Blitter and LCD) are in files of their own, `TestHCP65KernalUART.cpp`
and the others.  TestHCP65Kernal runs them once it has built the kernal and the boot loader they boot.

The kernal tests run the HCP65 at 4GHz ([`TEST_HCP65_CLOCK_RATE`] in [`TestHCP65Lib/TestHCP65Kernal.h`]), so
modplay never runs out of samples and what the sound board plays is exactly what [`CModPlayer`] renders on the
host.  `TEST_HCP65_CLOCK`, [`TEST_MODPLAY_SECONDS`] and [`TEST_HCP65_RUN_CYCLES`] override the clock, the seconds
modplay plays and the cycles of each run, to time modplay at the board's clock.  `TEST_HCP65_VERBOSE` prints each
run's state, `TEST_HCP65_MAP` writes the link maps to files, and `TEST_HCP65_TIME_COP` times the bank mapping
calls.

## Decisions

- Two Visual Studio projects in a solution of their own (`HCP65Emulator.sln`), the app HCP65Emulator built as
  WindowInputTester is and the machine a library, HCP65Lib (2026-10-31).  The memory and device map are the KiCad
  schematics' (2026-10-31).
- The emulator runs at the real clock, 25MHz, and stays there although the small mainboard being built runs at
  about 12.5MHz (2026-10-31 and 2026-11-05).  Lowered to 20MHz, and the coprocessors to 36MHz (2026-12-18).
- A Linux build beside the Windows one, with X11, and host sound by waveOut on Windows and PulseAudio's simple API
  loaded at run time on Linux (my choices, 2026-10-31).
- The HCP65 runs on a thread of its own, so it keeps running under modal dialogs; the mixer plays on its own thread
  for the same reason.
- `HCP65EmulatorRef` for the IDE's checks, as `HCP65IDERef` is for the IDE.
- TestHCP65Lib builds the ROM and the cards the emulator boots; the emulator keeps no copy of them (a stale kernal
  ROM in `HCP65Emulator/Input` was deleted on 2026-11-22).

## Not done

- TestHCP65Lib's Boot test doesn't finish its boot at `TEST_HCP65_CLOCK=25000000`.  Checked on 2026-11-26 (HCP65
  8fc6ad1, CommonLibraries 70b41db52, Release x64, `TEST_HCP65_KERNAL_ONLY=Boot`, `TEST_HCP65_VERBOSE=1`):
  modplay's sound starts after about 8 s of the HCP65's time, and at the end of every run after that the processor
  is in kernel mode at `$0107E0` while the Sound Board plays its buffer round and round.  The test uses up its 2000
  runs (40G cycles, 3.5 minutes) and fails with the kernal still at state 6 (mounted), not 8 (the start up program
  exited), then stops on the failed assert.  modplay doesn't get past that wait, so this is a hang, not slowness.
  At the default 4GHz the same run passes (all 1683 asserts).  It is the kernal's and modplay's to find; until then
  nothing checks that modplay keeps up at the board's clock.
- The Board Configuration dialog doesn't offer the Any mainboard unless the machine has it (it has no model).
- The Windows build is built by me in Visual Studio; it isn't built or run on this Linux machine.  `HCP65EmulatorRef`
  has no Visual Studio project, which the IDE's debugger checks on Windows would need.
- The emulator has no copy of the ROM or the card: it boots TestHCP65Lib's `Output`, so a fresh checkout must run
  the suite first.
- Only the first Sound Board is heard, only the first Video Board shown, and only the first LCD and SNES Board's
  display and controllers are wired to the window.  A mouse ([`CHCP65PS2Mouse`]) is in port 2 of the first PS2 Board: while
  there is a picture the mouse moves as far as the host's pointer does in it ([`CHCP65PS2Mouse::Point`],
  [`CEmulatorScreenDraw::PicturePoint`]; outside the picture the point is its nearest pixel).  The host's buttons and wheel
  are the mouse's.

**The kernal's pointer is kept under the host's** ([`CHCP65PS2Mouse::Follow`], `Kernal/PointerPlan.txt` step 5).  The
kernal tells MPU0's debug port where it keeps its pointer's place, and whether it shows it, as it starts, shows and
hides it ([`KernalDebugPointer`]); the debug port reads the place from MPU RAM there for the mouse
([`CHCP65DebugPort::GetPointerPlace`]).  While the pointer is shown and there is a point, each packet due once the
kernal has taken every packet sent moves the pointer from where it is to the point, with ordinary movement packets,
even with the host's pointer still: a pointer started in the middle, left at an edge the mouse took it to while
hidden, or kept across a mode, comes to the host's.  Decisions:

- The kernal is told the place once, not each move (R3): the PS2 driver keeps it in its port record, and a byte after
  it counts the packets it has taken, changed after the place (`uiTaken` in `Drivers/PS2Board/PS2Board.h`).  The mouse
  counts what it sends; a packet due while the counts differ has only the host's own movement, so a correction is
  never added to movement the kernal hasn't taken, and it can't overshoot.  The emulator reads the place between
  instructions, and a count that has moved means the place has too.
- A count that stays short of what was sent for a tenth of a second ([`HCP65_PS2_MOUSE_FOLLOW_LOST`], after the last
  packet and its last change) is a packet the driver dropped, and the counts are put level.
- Corrections are made while a button is down too (Q2): after the first they are a pixel or two.
- It stands down, the host's movement only, while the kernal shows no pointer or hasn't told of one (text, an older
  kernal, another system), and while there is no picture.
- The point is worked out each tick, not only as the host's pointer moves: a program that changes the mode puts
  another pixel of the picture under a pointer that is still.
- The host's pointer isn't shown over the picture while the kernal's is ([`NC_Hidden`],
  [`CHCP65EmulatorApp::UpdatePointer`]), so there is one pointer to see.  It is shown over the background around the
  picture and the menus, and while the kernal's can't move: the HCP65 paused, stopped or stopped by a debugger
  ([`CHCP65EmulatorRunner::IsPointerLive`]), under a dialog, and with no PS2 Board.
- Nothing of this is on a real board.
- The UART Board's far end is the host's calls, a terminal ([`CHCP65Terminal`]) or a file ([`CHCP65UARTPrinter`]);
  the window shows no terminal.  The emulator puts its standard output at the far end of the first UART Board's TTL
  port, so what the kernal's console sends there (`console uart` in `STARTUP.TXT`, or a machine with no Video Board)
  is printed, a line at a time, where the IDE's Run tab shows it.
