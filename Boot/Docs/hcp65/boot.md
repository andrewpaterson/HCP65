# Starting Up

The HCP65 starts in two stages, so that the processor board's flash ROM rarely needs
reprogramming.  The ROM holds only a **boot loader**.  Everything that is likely to change (the
kernel, its drivers and the programs it runs) is on the SD card.

```text
ROM boot loader  ->  \OS\OS.SYS  ->  \OS\OS2.SYS, \OS\OS3.SYS  ->  the start up program  (\OS\STARTUP.TXT names it)
```

## The boot loader

The boot loader is the MPU ROM (`HCP65/Boot`).  It is linked to run from MPU RAM banks 4 and 5,
out of the kernel's way, and the ROM image has it at the same offsets.

1. At reset the processor is in emulation mode with the ROM at `$000000`
   ([RAM and ROM swap at boot](memory-map.md#ram-and-rom-swap-at-boot)).  The reset vector's stub
   jumps to the boot loader in ROM, which goes native, swapping RAM and ROM.  It then copies ROM
   banks 4 and 5 to MPU RAM banks 4 and 5, and the page of stubs and vectors at `$FF00` to
   `$00FF00`, and goes on in RAM.
2. It brings up the machine as the kernel does: it scans the device sockets, gives the memory boards
   their [main memory windows](devices.md#main-memory), starts the NMI timer and the SD Card Board's
   driver, and mounts the first card with a FAT volume.
3. It reads `\OS\OS.SYS`: the first 256 bytes into a buffer, and the rest straight to MPU RAM from
   `$010000`.  The boot loader isn't there, so nothing needs moving.  It only reads: the boot loader
   defines the three functions through which the FAT code reaches its write path, each refusing, so BaseLib's
   write path isn't linked into it ([`Boot.cpp`]).
4. It puts every board back in reset, disables interrupts and turns the NMI timer's NMI off.  Then
   it copies the first 256 bytes to `$00FF00`, the kernel's stubs and vectors, and jumps to
   `$00FF00`.

If there is no main memory, SD Card Board, card or volume, or `OS.SYS` is missing or isn't an OS,
the boot loader stops and idles, and its status says why.

## OS.SYS

`\OS\OS.SYS` is the kernel (`HCP65/Kernal`).  It is the bytes for `$00FF00` to `$03FFFF`:

| In the file | In MPU RAM | What |
|---|---|---|
| `$00000`–`$000FF` | `$00FF00`–`$00FFFF` | The stubs and native vectors.  The first byte is the entry, a `jml` to the kernel's start up. |
| `$00100`–`$300FF` | `$010000`–`$03FFFF` | The kernel's code and data. |

A file shorter than this holds only what it has.  The kernel's bss follows its data, and may go up
to the remap table.

The kernel starts from the beginning again: it clears the remap table's pages for process IDs `$F0`
to `$FF`, its bss and its heap, then does what the boot loader did, so that it never depends on what
the boot loader left.  Then it loads its late code, `\OS\OS2.SYS`, its seldom code, `\OS\OS3.SYS`, each board's
[driver](devices.md#drivers) from `\OS\Drivers\`, and runs the start up program.

## OS2.SYS

OS.SYS can't be any bigger, as the ROM's boot loader runs from MPU RAM banks 4 and 5 and refuses a
bigger file.  So the kernel's code that isn't needed until the SD card is mounted is in
`\OS\OS2.SYS`, which the kernel reads itself into MPU RAM from `$070000`: bank 7 below the remap
table's pages (`$F0`–`$FF`, kept for process IDs: the processes are `$F2`–`$FA` and `$FC`–`$FF`, and
`$FB` is the kernel's copier).  It may be up to 60KB, `$070000`–`$07EFFF`.

The linker decides what goes there ([Late code](../65c64/linking.md#late-code)): the code that
only [`KernalLate`] (the rest of the start up) and [`KernalCopCall`] (the kernel calls, which only
programs make) lead to, as much as fits; the rest stays in OS.SYS.  The file must be the size the
kernel was linked with.  If it is missing, the wrong size or can't be read, the kernel stops with
[`KERNAL_STATE_NO_LATE`] and the reason in `uiBootResult`, as the boot loader does for OS.SYS.

## OS3.SYS

Code the kernel seldom runs is in `\OS\OS3.SYS`, in main memory, which runs as fast as MPU RAM.

The code is chosen by hand.  `HCP65Kernal.vcxproj`'s `SeldomEntries` names the functions that lead
to it, the program calls ([`KernalCallProgram`]) first, and the linker puts in OS3.SYS what only
they lead to ([Seldom code](../65c64/linking.md#seldom-code)).

OS3.SYS is a module, as a driver is.  Once OS2.SYS is loaded, [`KernalLoadSeldom`] puts it at the
start of the highest free main memory banks that hold it ([`KERNAL_BANK_SELDOM`]).  It relocates
the module there and gives its trampolines in OS.SYS its place.

The module must be there.  If it can't be loaded, the kernel stops with [`KERNAL_STATE_NO_SELDOM`],
and `uiBootResult` says why:

- 1, [`KERNAL_LOAD_NOT_FOUND`]: the file is missing.
- 2, [`KERNAL_LOAD_BAD_FILE`]: it isn't the kernel's module.
- 3, [`KERNAL_LOAD_NO_MEMORY`]: main memory has no room for it.
- 4, [`KERNAL_LOAD_MISSING_EXPORT`]: it imports a name the kernel doesn't export.
- 5, [`KERNAL_LOAD_BAD_RELOCATION`]: it has a field the kernel can't write.

Nothing an interrupt handler runs is in OS3.SYS, as main memory may be busy with a board's DMA.
The project's `SeldomForbidden` names the code an interrupt starts in, and the exports table drivers
call through; the linker checks that nothing they lead to is seldom code.

## STARTUP.TXT

`\OS\STARTUP.TXT`'s first line names the start up program and, after spaces, its arguments, to the
line's end: its command line ([`SKernalCommandLine`]), which its `main` gets as `argc` and `argv`, split at
spaces with double quotes keeping spaces in a word ([Kernel Calls](kernel-calls.md#programs)).
Arguments 128 bytes long or more aren't cut: the program isn't run, and the boot fails with
[`KERNAL_RESULT_BAD_ARGUMENTS`].

```text
\boottest.exe 1
```

Without the file the kernel runs `\OS\INIT.EXE` with no arguments, which has the maths tables loaded and
keeps the shell running ([The Console and the Shell](console.md)).  The program runs as process `$FF` in user mode.

The lines after the first are settings, one a line; a line the kernel doesn't know is ignored, and
`INIT.EXE` reads them too:

| Setting | Read by | What it does |
|---|---|---|
| `console uart` | The kernel | The console's text goes to the UART Board's TTL port as well as the Video Board ([The console](console.md#the-console)).  Off without it. |
| `run` *path* *argument* | `INIT.EXE` | Once the maths tables are loaded, `INIT.EXE` runs that program (as process `$FE`, its argument 0 if none is given) in place of the shell, and exits with its exit code, as a test suite run from the IDE does.  A program that uses the tables can also be the file's program: the first program linked with them has the kernel load them as it starts ([`KernalLoadMathTables`]). |

```text
\OS\INIT.EXE
console uart
run \TESTBASE\TESTBASE.EXE
```

## On Mainboard Full

Mainboard Full has three Processor Boards, MPU0, MPU1 and MPU2, with the same ROM.  Only MPU0
starts at reset: its Processor Full Device (device 7) holds the others in reset.  MPU0 boots as
above.  Once its kernel has mounted the card and loaded OS2.SYS, and before anything else uses
main memory, it finds the Processor Full Device (it has no device ROM, so the kernel writes and
reads back its register 1, which an empty slot can't), puts `OS.SYS` and `OS2.SYS` in main memory
as the **boot block**, and releases MPU1 and MPU2 ([`KernalStartSatellites`]).  OS3.SYS isn't in
the boot block: the satellites call MPU0's copy, which every processor's kernel mode reaches at the
same address, and each points its own trampolines at it as it starts.

The boot block is at the start of the first memory board's window that kernel mode reaches
(`$400000` with a memory board in window 1): the banks the [maths tables](memory.md#main-memorys-banks)
take later.  It is a header ([`SKernalBootBlock`]: a magic, the parts' bytes added up, and where
each part goes) followed by the two files.  A released processor's boot loader sees from NMI
State's D6 and D7 ([registers.md](registers.md)) that it isn't MPU0, so it brings up nothing: it
looks for the boot block where the kernel can put it (windows 1, 2 and 3, then window 0's upper
half), checks its magic and sum, copies the two parts to where they run and jumps to `$00FF00` as
MPU0's boot loader does.

Its kernel is a **satellite** ([`KernalSatellite`]): it finds its own sockets' boards and starts its
NMI timer, but has no SD card or main memory of its own to set up.  It says it is up in the boot
block, and its state is 15.  MPU0 waits up to two seconds for each, then holds one that didn't
answer (a Processor Board that isn't fitted) in reset again, clears the block's magic and goes on;
its status's `uiProcessors` has a bit for each processor that is up (1 on the Small Mainboard).
How the three kernels then share the machine is on [The Kernal](design/kernal.md#on-mainboard-full).

## Memory while starting

| MPU RAM | The boot loader running | The kernel running |
|---|---|---|
| `$000000`–`$00BFFF` | Stack and direct page | Stack and direct page |
| `$00C000` | The status | The status |
| `$00FF00`–`$00FFFF` | The boot loader's stubs and vectors | The kernel's |
| Banks 1–3 | `OS.SYS` is read into them | The kernel |
| Banks 4–5 | The boot loader | Drivers, after the kernel's bss |
| Bank 6 | The heap | The kernel's heap |
| Bank 7 | | The remap table |

## The status

Both stages keep what they found in one block at `$00C000` ([`SKernalStatus`] in
`Kernal/Kernal.h`), which tests and debuggers read.  Each clears it as it starts, so a reader
needn't know which stage is running.  Its state is one of:

| State | Meaning |
|---|---|
| 1 | Starting |
| 2 | The devices are scanned |
| 3 | There is no SD Card Board |
| 4 | No card came up |
| 5 | No card's volume mounts |
| 6 | The volume is mounted |
| 7 | The start up program couldn't be run |
| 8 | The start up program ran and exited |
| 9 | No memory board gave enough main memory |
| 10 | The boot loader found no usable `OS.SYS`: the boot result says why (1 not found, 2 the wrong size, 3 not read, 4 no entry, 5 a satellite found no boot block) |
| 11 | The boot loader has jumped to `OS.SYS` |
| 12 | The kernel found no usable `OS2.SYS`: the boot result says why, as for 10 |
| 13 | A kernel stack grew past its room |
| 14 | A kernel call slept on the file stack |
| 15 | A satellite's kernel (MPU1 or MPU2 on Mainboard Full) is up |
| 16 | The kernel found no usable `OS3.SYS`: the boot result says why (1 not found, 2 not a module, 3 no room, 4 a missing export, 5 a bad relocation) |

States 3 to 6, 9 and 10 can come from either stage, and 7, 8 and 12 to 16 only from the kernel.
