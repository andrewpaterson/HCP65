# HCP65 Emulator

The HCP65 emulator runs an HCP65 machine on a PC: its mainboard and boards are read from a machine description, an
XML file.  How it is built is on [The Emulator](design/emulator.md).

## Mainboard Full

The emulator runs `Machines/Mainboard.xml` by default: Mainboard Full with only MPU0's Processor Board fitted, until the
Board Configuration dialog changes it.  `Machines/SmallMainboard.xml` is the Small Mainboard.  `--machine
Machines/FullMainboard.xml` runs Mainboard Full with all three processors: MPU0, MPU1 and MPU2, each with its own
sockets, sharing main memory.  The Board Configuration dialog chooses the mainboard, which Processor Boards are fitted,
and each one's boards; a board that needs a memory window (the Memory, Video and Coprocessor Boards) goes only in MPU0's
sockets.  OK writes them to the description the emulator was started with and resets the machine.

The processors take turns, each running a short burst of cycles, so they keep one clock.  For a program whose
processors race each other on main memory, the description's `<Mainboard Interleave="Instruction">` is the exact
mode: each processor runs one instruction in turn.

The processors' clock is 20MHz, the board's; `<Mainboard ClockRate="12500000">` (in Hz) runs every processor at
another.  The kernal measures the clock as it starts, so programs see the rate the description gives
([`KernalGetClockRate()`]).  A Coprocessor Board's clock is its own `ClockRate`, 36MHz without it.

In the debugger the Processors window lists MPU0, MPU1 and MPU2 (see
[Debugging on Mainboard Full](../ide/debugging.md#debugging-on-mainboard-full)).
