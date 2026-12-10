# HCP65 Emulator

The HCP65 emulator.  Documentation to come.

## Mainboard Full

The emulator runs the Small Mainboard by default.  `--machine Machines/FullMainboard.xml` runs Mainboard Full: MPU0,
MPU1 and MPU2, each with its own sockets, sharing main memory.  The Board Configuration dialog chooses the mainboard,
which Processor Boards are fitted, and each one's boards; a board that needs a memory window (the Memory, Video and
Coprocessor Boards) goes only in MPU0's sockets.  OK resets the machine.

The processors take turns, each running a short burst of cycles, so they keep one clock.  For a program whose
processors race each other on main memory, the description's `<Mainboard Interleave="Instruction">` is the exact
mode: each processor runs one instruction in turn.

In the debugger the Processors window lists MPU0, MPU1 and MPU2 (see
[Debugging on Mainboard Full](../ide/debugging.md#debugging-on-mainboard-full)).
