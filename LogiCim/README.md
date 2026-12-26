# LogiCim

The computer's boards as LogiCim circuits, to simulate them and check them for faults.  Each is converted from its
KiCad schematic, and is in the same folders here as the schematic is under [`Kicad`](../Kicad/README.md):
`Computer/Audio/Audio Clock/Audio Clock.xml` is `Kicad/Computer/Audio/Audio Clock/Audio Clock.kicad_sch`.

Open one with LogiCim's Load Project, or import its schematic, which opens the file here.  A board drawn on another is
a subcircuit of it, kept only in its own file, so a change to it here is in every board that uses it.

A file knows its schematic.  LogiCim says when the schematic has changed since, and changes nothing until it is asked
to: File, Convert Again from KiCad converts the board shown, and Convert Folder Again from KiCad every board under a
folder, but those changed in LogiCim.  How that works is in LogiCim's design page
(`LogiCim/Libraries/LogicimLib/Docs/logicim/design.md`, A file for each board).

A board's file can hold tests of what the board is meant to do.  LogiCim's Test menu runs a board's, or those of every
board under a folder.  A test that fails is a fault in the schematic, or a mistake in the test.  Converting the board
again keeps them.

`Machines` has whole computers: projects that include the boards and plug them together, a plug for each connector.  A
machine's test runs a program: `Programs` has them, in assembler and as the 64KB image that the test puts in the
Processor Board's flash (B4's IC46) for its run.  A program checks its own results a step at a time and leaves how it
went in the Process ID register, which the test reads: $A5 for all of its steps, or $80 and the first that failed.
A device board's program is a table of writes and of reads with what each should give, which `Device.inc` goes
through: first the board's ROM through each of its address lines (`Device ROM.inc`), then its registers and memories.
It makes every access whatever goes wrong, so a failing test's number is the first read that failed; the comments in
the program number them.  A program that needs to do more first has its own start and includes `Device Accesses.inc`, the
part of `Device.inc` that goes through the table, as `SDRAM Board Copy.asm` does to load the board's microcode, and
`SD Card Board Read.asm` and `SD Card Board Write.asm` to start their card (`Start Card.inc`).
A machine's test shortens its reset from 150ms to 4.5ms, as late as the last of its supplies needs: the W65C816
Power board's takes 4ms to rise.

Only the boards of `Kicad/Computer` are here.  A schematic that is a sheet of a board is in the board's file.

| Files | Are | From |
|---|---|---|
| `Computer/**/*.xml` | Generated | A board's schematic in `Kicad/Computer`, converted by LogiCim (File, Import KiCad Schematic, then Save Project).  Its tests and the marks on its faults are source, and a new conversion keeps them.  Anything else added to one in LogiCim after that is source too, but a new conversion loses it. |
| `Machines/*.xml` | Source | Made in LogiCim: a mainboard, the boards plugged into it, and which connector or socket each goes to. |
| `Programs/*.asm`, `Programs/*.inc` | Source | Test programs for the machines. |
| `Programs/Programs.py` | Source | Assembles the test programs and writes `Device ROM.bin`, the `SDRAM Microcode` files, the `Video Picture` files and `SD Card.bin`. |
| `Programs/*.bin` | Generated | Each program's image, `Device ROM.bin`, what the tests put in a device board's ROM, `SDRAM Microcode 0.bin` to `2.bin`, what a test puts in the SDRAM Board's microcode memory, made from `DeviceROM/Microcode/SDRAM Board.bin`, the `Video Picture` files, what a test puts in the Video Board's memories, and `SD Card.bin`, what is on the SD card a test puts in the SD Card Board, by `Programs/Programs.py`, which needs HCP65-IDE's `hcp65build`.  Kept here so the tests run without it. |
