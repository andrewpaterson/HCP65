# Devices and Main Memory

## Device sockets

Devices are boards plugged into the mainboard's device sockets.  In
[kernel mode](memory-map.md#kernel-mode) each socket has its own slot of the address space
(*HCP65 MPU Address Decode* sheet).  User mode cannot reach the devices at all.

| Device | Address | Size |
|---|---|---|
| 0 | `$100000`–`$107FFF` | 32KB: the processor board's [on-board registers](registers.md) |
| 1 | `$108000`–`$10FFFF` | 32KB |
| 2 | `$110000`–`$117FFF` | 32KB |
| 3 | `$118000`–`$11FFFF` | 32KB |
| 4 | `$120000`–`$127FFF` | 32KB |
| 5 | `$128000`–`$12FFFF` | 32KB |
| 6 | `$130000`–`$137FFF` | 32KB |
| 7 | `$138000`–`$13FFFF` | 32KB |
| 16 | `$180000`–`$19FFFF` | 128KB |
| 17 | `$1A0000`–`$1BFFFF` | 128KB |
| 18 | `$1C0000`–`$1DFFFF` | 128KB |
| 19 | `$1E0000`–`$1FFFFF` | 128KB |

Devices 8–15 do not exist.

Each device also has a reset line and an interrupt line, controlled and read through the on-board
[Device Reset/Enable](registers.md#3-and-5-device-resetenable) and
[Device Interrupt](registers.md#0-and-2-device-interrupt) registers.  Every device is held in reset
until the kernel enables it.

On both mainboards, MPU0's device 1 is the [main memory channel](#main-memory), on Mainboard Full
`#!kicad Mainboard Full:B4`.  On the small mainboard, device 7 is the processor reset device.  On Mainboard Full,
MPU0's device 7 is the Processor Full Device, which holds MPU1 and MPU2 in reset and interrupts them, and theirs is a
Processor Small Device, through which each interrupts MPU0 ([`CHCP65Mainboard::GetProcessorDevice`]).

Device 2, on both mainboards, is the Clock Device: a BQ4802 real time clock on a battery.  Its 16 registers (BCD)
are at the offsets with A4 set (`$10` to `$1F`, repeated every 32 bytes).  Beside it, at the offsets with A4 clear,
is the Status Device's display, which is only written.  It has no device ROM: the kernel finds it by its registers'
unused bits ([Kernal](design/kernal.md#real-time-clock)).

The other device boards (VIA, UART, PS/2, SD card, SNES controller, LCD, sound, video, graphics, blitter,
coprocessor) can go in any socket with a slot as big as they need.  On Mainboard Full, MPU1's and MPU2's sockets have
no window selects, so the emulator refuses a board there that gives main memory a window (memory, video,
coprocessor).

On Mainboard Full, socket 6 is best for a memory board: it has main memory's address, data and two chip selects.
Any other board that only answers works there too.  A board that reads and writes main memory itself (SD card,
graphics, blitter) can't: `~Main`, `~Main Slot` and AM21 to AM23 aren't connected, as the contention check has inputs
for MPU0 and seven sockets only.  The emulator refuses those boards there.

Socket 3 is the farthest from MPU0, about 215mm along the main memory bus where 17 and 19 are 25mm.  It suits a
board that doesn't use main memory (a UART or PS/2 board).  The boards with memory (memory, video, coprocessor) are
best close to their processor.

## Inside a device's slot

Most device boards use the standard two stage device decoder (*Device Decode stage A* and
*Device Decode stage B* sheets).  It divides the device's slot like this:

| Offset | Size | What |
|---|---|---|
| `$00000`–`$003FF` | 1KB | [Device ROM](#device-rom): what the board is and what it needs |
| `$00400`–`$007FF` | 1KB | Device registers |
| `$00800`–end of slot | Up to ~126KB | Device RAM, if the device has any |

A 32KB slot ends at `$07FFF` and a 128KB slot at `$1FFFF`.

The device registers are decoded from A0–A4: A0–A2 pick one of 8 registers, and A3–A4 pick one of
up to four groups of 8, so a device can have up to 32 registers.  They repeat through the 1KB.  Each
register can have separate read and write meanings.

## Device ROM

The first 1KB of every device's slot is its ROM, which describes the board.  The kernel reads each
socket's ROM at start up, while the devices are still held in reset.  The device bus is pulled high,
so an empty socket reads `$FF` throughout.

Words are little endian.

| Offset | Size | Field |
|---|---|---|
| `$000` | 4 | Magic: `$C0DAFE1A` (the bytes `1A FE DA C0`) |
| `$004` | 1 | Format: `1` for this layout |
| `$005` | 1 | Board revision |
| `$006` | 1 | Device bus: `0` needs a 32KB socket, `1` needs a 128KB socket (16–19) |
| `$007` | 1 | Main bus: bit 0 can drive the main bus (DMA); bit 1 provides a 2MB memory window from chip A; bit 2 from chip B; bit 3 the windows are private, the board's own memory; `0` doesn't use the main bus |
| `$008` | 8 | Reserved (`$FF`) |
| `$010` | 64 | Device name |
| `$050` | 64 | Manufacturer |
| `$090` | 32 | Driver file, in `\OS\Drivers\` on the SD card; empty if the board has none |
| `$0B0` | 2 | Number of registers listed |
| `$0B2` | 3 each | Registers: the offset in the slot (a word), then `0` read or `1` write |
| … | | Unused (`$FF`) |
| `$3FF` | 1 | Checksum: the 1KB's bytes sum to 0 (mod 256) |

The three strings are zero terminated and zero padded, so the last byte of each is always 0.

The register list has one entry per register and direction.  A register that is both read and
written is listed twice.  Entries are sorted by offset, with the read before the write.  There is
room for 281 entries.

The kernel finds a board by its manufacturer and device name.  A board is ignored, and left in reset,
in any of these cases:

- its magic, format or checksum is wrong, or a string isn't terminated;
- it needs a 128KB socket but is in a 32KB one.

A board's ROM image is made by the device ROM tool, `DeviceROM <board.xml> [<image.bin>]`, from an XML
description of the board (the HCP65's boards' descriptions are in `DeviceROM/Boards`):

```xml
<?xml version="1.0" encoding="utf-8"?>
<DeviceROM Name="SD Card Board" Manufacturer="HCP65" Revision="0" DeviceBus="32KB" MainBus="Master" Driver="SDCARD.DRV">
	<Register Name="DMA Address Low" Offset="0x400" Access="Write"/>
	<Register Name="Flags" Offset="0x40C" Access="ReadWrite"/>
</DeviceROM>
```

`DeviceBus` is `32KB` or `128KB`.  `MainBus` lists any of `Master`, `WindowA`, `WindowB` and `Private`;
leave it out if the board doesn't use the main bus.  `Private` says the windows are the board's own
memory, such as a coprocessor's, put on the main bus only to load and collect it: the kernel gives the
board a window, but its memory isn't main memory.  `Driver` and `Revision` (0) can be left out.  `Access` is
`Read`, `Write` or `ReadWrite`.  `Count` lists that many registers one after another from `Offset`.  A
register's `Name` is only for the reader.

The tool can also work the description out from the board's KiCad schematic:
`DeviceROM <board.kicad_sch> [<board.xml> [<image.bin>]]` writes the description (as `<board>.xml` in
the current directory unless it is named) and makes the image from it.  From the schematic:

- The registers come from each *Device Decode Stage B*.  What its ~E2 and E3 are wired to (A3, A4,
  ~A3, ~A4 or a supply) gives the group of eight it decodes, from `$400 + 8 × group`.  Each of its
  Y*n*R and Y*n*W outputs that is wired to something is a read or write register at *n*, named by the
  net it drives (`Write Flags` is `Flags`).
- The board needs a 128KB socket if A16 goes anywhere but *Device Decode Stage A* and the *Device
  Buffer*.
- It drives the main bus if `~Main Access` goes past the connector, and provides memory window A or B
  if `~Memory A` or `~Memory B` does.
- The name and revision are the title block's title and revision (`V0` is 0).  The manufacturer and
  the driver file are properties of the device ROM chip (the chip on *Device Decode Stage A*'s
  ~Device ROM): `ROM_Manufacturer` and `ROM_Driver`.  `ROM_Name` and `ROM_Revision` override the
  title block.  `ROM_MainBus`'s words are added to what the wiring shows: the Coprocessor Board's is
  `Private`.  Wiring that leaves through a connector isn't followed, so the Video Board, whose memory
  is on its *Video Board - Memory* board, gives `WindowA WindowB Private`.

A board whose registers aren't decoded by a *Device Decode Stage B* needs its description written by
hand: the UART Board's two UARTs are selected by gates on its *UART Signals* board
(`DeviceROM/Boards/UARTBoard.xml`), and the VIA Board's eight VIAs by its *VIA Control* board
(`DeviceROM/Boards/VIABoard.xml`).

`DeviceROM/MakeImages.ps1` makes every board's image into `DeviceROM/Images/`: from its description
in `DeviceROM/Boards/` if it has one, else from its schematic.  A programmer burns an image into the
board's SST39VF010 at address 0, the rest of the chip left erased (`$FF`).

The HCP65's own boards have the manufacturer `HCP65`:

--8<-- "devices.txt"

What each does with the main bus:

- The SD Card Board drives it to copy sectors to and from main memory (DMA).
- The Blitter Board and the Graphics Board drive it to copy in main memory.  On Mainboard Full each processor's
  boards copy in its own slot of the bus's clock, so one for each processor can copy at once, and the kernel shares
  large copies between them ([Kernal](design/kernal.md#boards-that-copy)).
- The Memory Board is 4MB of main memory, through windows A and B.  It has no driver: the kernel sets its window.
- The Coprocessor Board's windows are private: the coprocessors' own 4MB.
- The Video Board's windows are private: its video memory.

### Boards' registers

Each board's registers, from its description: offsets in its slot, and names as its schematic's nets name them (or
as its description, written by hand, does).  The LCD and SNES Board's and the Memory Board's descriptions list none.

#### Sound Board

--8<-- "SoundBoard-registers.txt"

#### SD Card Board

--8<-- "SDCardBoard-registers.txt"

#### UART Board

--8<-- "UARTBoard-registers.txt"

#### VIA Board

--8<-- "VIABoard-registers.txt"

#### Blitter Board

--8<-- "BlitterBoard-registers.txt"

#### Coprocessor Board

--8<-- "CoprocessorBoard-registers.txt"

#### Graphics Board

--8<-- "GraphicsBoard-registers.txt"

#### PS2 Board

--8<-- "PS2Board-registers.txt"

#### Video Board

--8<-- "VideoBoard-registers.txt"

A line has its shown part, then the front porch, the sync and the back porch.  The horizontal registers say where
the last three start and where the line ends, in 8 pixels.  A frame is the same in lines, counted from 0, but each
vertical register is **one less** than its line, as the board takes it as the line before ends: 640 by 480 writes
479, 489, 491 and 524.  Line 0 is the first shown, and starts at the row table's entry 0.

The row table and the palettes are in the slot's device RAM.  The board shows each pixel through the palettes and
starts each line from the row table, so a program reads and writes both only in the vertical blank, or while the
output is off.  An access while a line is shown spoils the pixels of that moment.  The emulator doesn't show that,
but counts the accesses ([`CHCP65VideoBoard::GetShownRAMAccesses`]).

Read a position's low byte first (the address, the horizontal or the vertical): the board takes the whole position
then, and gives its other bytes from what it took.

### Drivers

The kernel has the SD Card Board's driver built in, as the boot loader in the ROM does: they need the
SD card to load anything else ([Starting Up](boot.md)).  Once it has mounted the SD card, it loads the driver
of each other board from `\OS\Drivers\`, the file its device ROM names (the sound board's is `SOUND.DRV`).

A driver is a relocatable W65C816 module, built from its project in `HCP65/Drivers`.  The kernel
puts it in free MPU RAM after its own code and data, within one bank, and fills in the addresses
in it.  A driver calls the kernel by name: the kernel's *exports* (`Kernal/KernalExports.asm`) are
the names a driver may use (those using main memory or the SD card only from its calls, never from
its interrupt handler), and a driver that uses any other name isn't loaded.  The kernel then
runs the driver's constructors and calls its `KernalCreateDriver(index)`, which returns the driver
(a [`CKernalDriver`]) the kernel starts for the board.  A driver file is loaded once however many
boards use it: each board gets the next index (the sound board's driver drives up to four; the UART
Board's, the VIA Board's, the PS2 Board's, the LCD and SNES Board's and the Coprocessor Board's up to two; the
Video, Blitter and Graphics Boards' one).  A driver has up to eight units.  The built in SD Card Board driver
drives up to two boards.

On the emulator, the kernel tells the debugger, through a `WDM` instruction that a real W65C816 runs
as a no-op, of each driver it loads (its file, where it is and
its first board's socket) after filling in its addresses and before any of it runs.  While a
debugger watches, that stops the run, so breakpoints can be bound in the driver first.

### Using a board from a program

A program uses a board through its driver with the device calls (`HCP65User.h`):

- `KernalDeviceInfo(index, &info)` lists the boards in socket order: their names, revisions, how
  many units their drivers have and whether a program has them open.  On Mainboard Full the list is
  the machine's: MPU0's boards, then MPU1's and MPU2's, whose sockets have the processor's number
  above [`KERNAL_DEVICE_PROCESSOR_SHIFT`] (MPU1's socket 16 is `$0110`); a processor that isn't
  fitted, or didn't start, has none listed.
- `KernalDeviceOpen(manufacturer, name, index, unit, &handle)` opens a unit of the index'th board
  of that kind.  On Mainboard Full any program, on any processor, can open any board: the index
  has the number of the processor whose board it is above the shift too ([`KERNAL_DEVICE_ON`]`(1)`
  is MPU1's first board of the kind), and so does the handle it gives; the calls on it go to that
  processor, which runs them.  A board on a processor that isn't up, or stops answering, gives
  [`KERNAL_DEVICE_NOT_FOUND`].  A unit is the program's until it closes its last handle on it, or exits.  Most
  drivers give the program the whole board while it has any unit open, so no other program can
  open one; a driver whose units are separate gives each unit its own program (the UART Board's two
  ports, the VIA Board's eight VIAs, the PS2 Board's two ports).
- `KernalDeviceAllocate(manufacturer, name, processor, count, handles)` opens `count` units that nobody has, the
  program itself included, of any of that processor's boards of that kind ([`KERNAL_DEVICE_ON`]'s, MPU0's if 0), the
  first board's first.  It opens all of them, with a handle for each, or none.  It doesn't wait:
  [`KERNAL_DEVICE_IN_USE`] says too few are free now, [`KERNAL_DEVICE_NOT_FOUND`] that the boards haven't so many.
- [`KernalDeviceRead`], [`KernalDeviceWrite`], [`KernalDeviceControl`] and [`KernalDeviceWait`] take the
  handle.  Read and write say how many bytes they moved: a unit that is a stream (a UART port) reads
  what has arrived, which may be nothing.  What a unit, an offset, a control code or a wait value
  means is the driver's: `HCP65SoundBoard.h` has the sound board's, `HCP65UARTBoard.h` the UART
  Board's, `HCP65VIABoard.h` the VIA Board's, `HCP65PS2Board.h` the PS2 Board's, `HCP65VideoBoard.h` the
  Video Board's, `HCP65LCDBoard.h` the LCD and SNES Board's and `HCP65CoprocessorBoard.h` the
  Coprocessor Board's.
- `KernalDeviceClose(handle)`.

They are one kernel call (COP 12) with a block of arguments.

### A mouse

A PS/2 mouse goes in either port of the PS2 Board; the console's keyboard is in port 1, so a mouse
is usually in port 2.  The driver starts one ([`KernalDeviceControl`]'s [`PS2_BOARD_START_MOUSE`],
`Drivers/PS2Board/PS2Board.cpp`): it resets what is plugged in, asks for the wheel and enables it, and
says how long its packets are, 3 bytes or 4 with a wheel.  It is [`KERNAL_DEVICE_FAILED`] if what
answers isn't a mouse.  Then the port gives one of two things.

**Its bytes**, as any port does.  HCP65/User reads them (`HCP65PS2Board.h`, `UserMouse.cpp`):

- [`PS2MouseStart`] takes an open port and has the driver start the mouse for its bytes.
- [`PS2MouseRead`] takes the packets that have arrived, without waiting, and adds them up
  ([`SPS2MouseMove`]): how far the mouse moved, across and down the screen; the wheel's turns; the
  buttons as they are; and the buttons that went down or up since the last read.
- [`KernalDeviceWait`] on the port waits for a packet's bytes.

**Its events** ([`PS2_BOARD_MOUSE_EVENTS`]): the driver makes each packet an event as it arrives, in
the board's interrupt (`Drivers/PS2Board/PS2Board.cpp`), so nothing waits for the program to read.
An event ([`SKernalPointerEvent`]) is how far the mouse moved, the wheel's turns, the buttons after it,
those that went down and up, and the mouse's place as it left it.  Read gives whole events, and the port's count and
[`KernalDeviceWait`] count events.

- The driver keeps 16, in the bytes' ring (12 bytes each).  A packet that comes while they are all waiting is added to
  the last: no button's change is lost, only the order of the last's.
- A packet whose buttons didn't change is added to the last waiting event too, if that one's
  didn't change either, and its place is the event's.  So a program that reads seldom gets the
  clicks in order, each where it was made, and the movement between them added up.
- The driver also keeps the mouse's place, moved as far as each packet says and kept in bounds
  the program sets ([`PS2_BOARD_SET_MOUSE_BOUNDS`]), and moved with [`PS2_BOARD_SET_MOUSE_PLACE`].
  [`PS2_BOARD_GET_MOUSE_PLACE_ADDRESS`] says where it keeps it, for the kernal's Video driver, which
  draws the pointer there.
- Opening the port again makes it a port of bytes.

A mouse says how far it moved, not where the pointer is: the program, or the driver for its
events, keeps the place.  A packet says up to 255 each way, and a mouse sends up to 100 a second.
A packet that says it overflowed is dropped, and a byte that can't start a packet is skipped, so
the packets are found again after bytes are lost.

### LCD and SNES Board

The board has a 16 by 2 character display and two SNES controller ports.  Its driver, `LCD.DRV`,
sets the display up as it loads (on, no cursor, blank).  Its units are the display and the two
controllers:

- The display (`LCD_BOARD_DISPLAY`): a write puts characters on it from the offset (line 1 is 0 to
  15, line 2 16 to 31), a read gives them back, and `LCD_BOARD_CLEAR` blanks it.  The characters
  are the display's own codes: ASCII from `$20` to `$7D` but for a yen sign at `$5C`, then arrows,
  katakana and symbols.
- A controller (`LCD_BOARD_SNES_1`, `LCD_BOARD_SNES_2`): a read from offset 0 gives its buttons as
  a word, a bit set (`LCD_BOARD_SNES_*`) for each one pressed.  The board reads both controllers
  all the time; one that isn't plugged in has nothing pressed.

`lcdtest` in the shell (`HCP65/LCDTest`) bounces HCP65 along the first line until a key is pressed,
and `sprites` (`HCP65/Sprites`) walks Maki across its stage with the first controller.

The emulator shows the display under its screen, and drives the controllers from the host's keys.
The combo boxes to the right of the display pick each controller's key mapping, or that it isn't
plugged in.  `Machines/LCD.xml` has the board, with the arrow keys on the first controller.

The HCP65 menu's SNES Key Mappings makes or changes a mapping: its name, and a key field for each
button over a picture of the controller, which lights up each button while its key is held.  The
mappings are kept in `SNESMappings.xml` beside the emulator (Arrows, WASD and Numpad without it).

A controller's keys are typed on the keyboard too, so a program reading the controller sees them on
the console's input as well.

### Coprocessor Board

The board has up to four W65C816s at 36MHz, each with 1MB of memory of its own, for work that takes
a lot of processing (matrices, say).  Its driver, `COPROC.DRV`, stops every coprocessor and holds it
in reset as it loads.  Each coprocessor fitted is a unit, and each can be opened by a different
program, on any processor.  Opening a unit, or closing it (or the program exiting), resets the coprocessor.
A program seldom minds which coprocessors it has, so it has them allocated ([`CCoprocessor::Allocate`], over
[`KernalDeviceAllocate`]): as many as it asks for, on any of the boards, or none.

- [`KernalDeviceWrite`] and [`KernalDeviceRead`] move bytes to and from the coprocessor's memory:
  the offset is the coprocessor's own address, `0` to `$0F:FFFF`.  They are refused
  ([`KERNAL_DEVICE_BAD_ARGUMENT`]) while it runs, as its memory is its own then.  A Blitter Board or a Graphics
  Board makes the copy if there is one, at 2 cycles a byte against the processor's 7; a call costs about 8,000 cycles
  besides, so a few large copies are quicker than many small ones.
- [`KernalDeviceControl`] with [`COPROCESSOR_BOARD_RESET`] stops it and holds it in reset, ready to be
  loaded; [`COPROCESSOR_BOARD_RUN`] gives it its memory back and lets it go, from its reset vector the
  first time and from where it stopped after that; [`COPROCESSOR_BOARD_STOP`] stops its clock so its
  memory can be read and written; [`COPROCESSOR_BOARD_STATE`] says whether it is running or reset, and
  whether it has touched (below).
- [`COPROCESSOR_BOARD_MAP`] maps a stopped coprocessor's 1MB into the program, so it reads and writes
  that memory in place, with no copy: the result is the program address of the coprocessor's address
  0.  The kernal ([`KernalMapDeviceBanks`]) points 16 banks of the program's remap page, the highest
  its heap hasn't used below the maths tables, at the board's banks, and the heap can't grow into
  them.  While it is mapped [`COPROCESSOR_BOARD_RUN`] is refused with [`KERNAL_DEVICE_IN_USE`];
  [`COPROCESSOR_BOARD_UNMAP`], closing the unit or the program ending takes the map out.
- The kernal and drivers use the coprocessors the same way, with the same ownership: the first to open
  a coprocessor has it until it closes it.  [`KernalCoprocessorAllocate`] opens as many as it is asked for, or
  none; [`KernalCoprocessorOpen`] opens one of a board's
  coprocessors for the kernal (a program's open is then [`KERNAL_DEVICE_IN_USE`], and the kernal's is
  while a program has it), [`KernalCoprocessorControl`] takes the codes above,
  [`KernalCoprocessorWait`] waits for its touch, and [`KernalCoprocessorClose`] lets it go.  For the
  kernal, LOAD's path is the kernal's own string and MAP gives the coprocessor's memory as the kernal
  sees it, so it reads and writes the job block in place.
- A coprocessor tells the main processor it has finished by reading or writing `$0F:FFFF`
  ([`COPROCESSOR_TOUCH_ADDRESS`]): the board interrupts, and [`KernalDeviceWait`] wakes, or returns at
  once if the touch came first.  A wait uses the touch up; one that doesn't come in the ticks given
  returns [`KERNAL_DEVICE_TIMEOUT`].  Programs waiting for their coprocessors keep nobody from using the
  board's others, whichever processor they run on; a program on MPU1 or MPU2 hears of the touch up to a tick
  (3.9ms) late.

A coprocessor program is built as one (hcp65build's `-coprocessor`, the `Coprocessor` link output:
[Building](../compiler/building.md)) with HCP65/Coprocessor's units (`HCP65/Coprocessor`) first:
`CoprocStart.asm`, its start up, and `CoprocVectors.asm`, its vectors and a header at `$00:FFC0`
([`SCoprocessorHeader`]).  It may use the compiler's runtime, `string.h`, `math.h` and [`malloc`],
but nothing that calls the kernal ([Libc65](../compiler/libc65.md#coprocessor-programs)).  Its code and
data are from `$01:0000`; bank 0 holds its stack and the vectors, and [`malloc`] has the memory from its
end to `$0E:FFFF`, or to `$0A:FFFF` when the maths tables are in banks `$0B` to `$0E`.

A program stays loaded between jobs.  Its job block is the global `CoprocJob`, a struct in a
header the program and its host both include; the program's header gives its address.  It starts with a
[`SCoprocJobHeader`]: the program's ID, the block's layout version and its size (which the host checks
against its own copy of the header); then the command, the status and an error.  The program's `main`
loops: `CoprocWaitForJob` waits for a job the host has made busy ([`COPROCESSOR_JOB_BUSY`]) and
returns its command; the program does it; `CoprocFinishJob` sets it [`COPROCESSOR_JOB_DONE`] or
[`COPROCESSOR_JOB_FAILED`] with an error and touches `$0F:FFFF`.  The program that uses it:

1. Opens the unit and loads the program, a `.cop` file on the card: [`KernalDeviceControl`] with
   [`COPROCESSOR_BOARD_LOAD`] and the file's path resets the coprocessor, and the kernal reads each of
   the program's sections into its memory at its address and clears its bss
   ([`KernalLoadPlacedObject`]).  The header's magic says it is a coprocessor program, and its state
   is [`COPROCESSOR_PROGRAM_LOADED`]; the result is the job block's address.  A program that uses the
   maths tables has [`COPROCESSOR_FLAG_MATH_TABLES`] in its header, and the driver copies the kernal's
   tables (loading them from `\OS\Math` first if no program has) to its
   [`COPROCESSOR_TABLES_ADDRESS`] ([`KernalCopyMathTables`]).
2. Runs it and waits: start up touches once when it is over, just before `main`
   ([`COPROCESSOR_PROGRAM_STARTED`]).  Start up clears and sets the program's globals, so a job is
   written only after this.
3. Checks the job block's ID, version and size.
4. For each job: stops it, writes the inputs, then the command and status busy into the job block,
   runs it, waits for the touch, stops it and reads the status and the results.

If `main` returns (or the program calls [`exit`] or [`abort`], or an [`assert`] fails), the header says
[`COPROCESSOR_PROGRAM_EXITED`] with its result; an interrupt it has no handler for (`BRK`, `COP`) says
[`COPROCESSOR_PROGRAM_TRAPPED`].  Either fails a busy job ([`COPROCESSOR_JOB_EXITED`] or
[`COPROCESSOR_JOB_TRAPPED`]), touches and stops the coprocessor; the host loads the program again.
[`TestHCP65KernalCoprocessor`]'s host program (`Programs/CoprocHost` in TestHCP65Lib) does all of this with two
coprocessors and a resident matrix multiply.

[Coprocessor Programs](coprocessors.md) is how to write one and its host.  HCP65/User's [`CCoprocessor`]
does the host's side:

- [`CCoprocessor::Allocate`] has units allocated for an array of them; [`CCoprocessor::Open`] opens
  one in particular.
- [`CCoprocessor::Load`] does steps 1 to 3.  It is given the ID, version and size the shared header
  says.
- For each job the host writes its inputs with [`CCoprocessor::WriteJob`] (at the shared struct's
  [`offsetof`]) and calls [`CCoprocessor::Start`] with the command.  Then it calls
  [`CCoprocessor::Finish`], which waits, stops the coprocessor and reads the status (a failed job's
  error is [`CCoprocessor::GetError`]), and reads the results with [`CCoprocessor::ReadJob`].
- [`CCoprocessor::Close`] closes the unit, and the driver resets the coprocessor.

A pointer in the job block is declared [`CCoprocPointer`]: a `T*` in the coprocessor program, and in
the host a coprocessor address, four bytes on both sides.  The host reads through it with
[`CCoprocessor::Read`] (`GetAddress`).  [`TestHCP65KernalCoprocessorMatrix`]'s host program
(`Programs/CoprocMatrix`) splits a 16 by 16 matrix multiply across four coprocessors: each gets both
matrices and a quarter of the result's rows, the four run side by side, and the host reads each
quarter through the job block's pointer to make the product.

Instead of reading, the host can map the stopped coprocessor's memory with [`CCoprocessor::Map`]: the
job block is then at the address Map gives plus [`CCoprocessor::GetJob`], read in place.  The host
calls [`CCoprocessor::Unmap`] before the next [`CCoprocessor::Start`].

## Main memory

Main memory is a 16MB space.  It is made of 2MB memory chips on memory boards, which plug into device
sockets: two chips per socket, so 4MB per socket.

- In [user mode](memory-map.md#user-mode) every address is main memory, after
  [bank remapping](memory-map.md#bank-remapping).
- In kernel mode main memory is `$200000`–`$FFFFFF`; the first 2MB of main memory is only reachable
  from user mode.

### Main memory channel

Which 4MB of main memory a socket's two chips answer is set by the main memory channel, which is
device 1 (*Main Memory Channel* and *Main Memory Select* sheets).  Each socket gets a 2 bit window
number:

| Window | Main memory |
|---|---|
| 0 | `$000000`–`$3FFFFF` |
| 1 | `$400000`–`$7FFFFF` |
| 2 | `$800000`–`$BFFFFF` |
| 3 | `$C00000`–`$FFFFFF` |

Within the window, the socket's first chip is the lower 2MB and its second chip the upper 2MB.

The window numbers are set by writing two registers at the start of device 1's slot.  These are
written directly, not through the standard device decoder, and they repeat every 8 bytes through
the slot.

| Register | Address | D1–D0 | D3–D2 | D5–D4 | D7–D6 |
|---|---|---|---|---|---|
| 0 | `$108000` | Socket S (device 6) | Socket T (device 5) | Socket U (device 19) | Socket V (device 18) |
| 1 | `$108001` | Socket W (device 4) | Socket X (device 3) | Socket Y (device 17) | Socket Z (device 16) |

Sockets S and T are not wired on the small mainboard.  In each pair the lower data bit is the low
bit of the window number, so writing `%01` to a pair selects window 1.  Nothing can be read back,
and nothing resets them: they are latches, so a reset leaves every socket in the window it was in,
and at power on each socket is in any window.  Nothing may use main memory before the kernel has
written both registers.

### How the kernel uses it

The kernel finds the boards with windows by their device ROMs (`MainBus` `WindowA` and `WindowB`),
in socket order (devices 3 to 6, then 16 to 19).

Private boards (the Video Board and the Coprocessor Board) get theirs first, from the top: the first
window 3, the next 2, then 1, never 0.  Their memory isn't main memory, and their drivers find their
window in their device's `uiWindow`.  Kernel mode must reach both of a private board's chips (the
Video Board's pixels and their palette numbers), and the top window's addresses decode fastest on the
Video Board.

Then the memory boards (the *Memory Board*, `DeviceROM/Boards/MemoryBoard.xml`) get the windows left:
window 1 first, then 2, 3 and 0 last.  Window 0's lower 2MB is only reachable from user mode, so the
kernel gives it only as programs' heaps, once the rest is used up.  The kernel reaches it through a
copier that runs in user mode ([Low banks](memory.md#low-banks)).

So a Video Board and three memory boards make 10MB of main memory the kernel reaches, and 2MB more
for programs' heaps.  No more than four boards with windows are expected.

Of the banks they make, from `$200000` up:

- The kernel keeps four for the [maths tables](runtime/w65c816.md#maths-tables).
- The kernel's main memory heap takes banks from the top of main memory down as it needs them.  The
  heap is what the SD Card Board's DMA must reach, and where a driver keeps what is too big for MPU
  RAM (the Video Board's driver's font).
- Processes are given theirs from the bottom up.
- One bank is always kept free for the heap.

With one board the tables are banks `$40`–`$43` (each process sees them at `$FB0000`), the heap
starts at `$7F` and processes have `$44` up.

[Memory Management](memory.md) has the rest.  Without a memory board the kernel stops once it has
scanned the devices: the SD Card Board has nothing to read into.

The kernel's own heap is MPU RAM's bank 6, `$060000`–`$06FFFF`, below the remap table.  The
drivers it loads go in MPU RAM from the end of its data up to it.

