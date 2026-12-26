# Kernel Calls

A program asks the kernel for everything it can't do itself: running another program or a thread, reading and
writing files, more memory, the boards in the device sockets and the screen.  Each of these is a
kernel call, made with the W65C816's `COP` instruction.  The calls are declared in
`HCP65/User/HCP65User.h`, and a program links HCP65/User's files for the ones it uses.

## How a call is made

A kernel call is `COP n`, with A holding the address of the call's arguments.  `n`, the
instruction's signature byte, says which call it is.

| `COP` | Call | Arguments |
|---|---|---|
| 0 | Exit | The exit code in A (`UserStart.asm`: returning from `main` makes it) |
| 1 | Put value | A word |
| 2 | Execute | A path, the arguments and where the exit code goes |
| 3 | Not used (was the argument, before the command line) | |
| 4 | File size | A path |
| 5 | File load | A path, where to and the most to read |
| 11 | File read | A path, an offset, where to and how many |
| 12 | Device call | A block ([`SKernalDeviceCall`]) |
| 13 | System call | A block ([`SKernalSystemCall`]) |
| 14 | Screen call | A block ([`SKernalScreenCall`]) |
| 15 | Break | What to do: 0 ends the program, 1 goes on unless a debugger watches.  A failed check (Libc65's `__Break`, BaseLib's `BREAK()`) tells a debugger where, then ends the program with exit code -1; with 1 and no debugger watching it returns 0 and the program goes on (TestLib's, so a run counts its failures) |
| 16 | File call | A block ([`SKernalFileCall`]) |
| 17 | Not a program's: the kernel's copier says it has copied | |
| 18 | Program call | A block ([`SKernalProgramCall`]) |
| 19 | Thread call | A block ([`SKernalThreadCall`]) |
| 20 | Yield | None |
| 21 | Wait on an address | The word's address, the value it must hold and the ticks |
| 22 | Wake an address | The word's address and how many to wake |

Calls 6 to 10 were the sound board's, before it had a driver; they are no longer used.

HCP65/User does this for a program: each call is a C function (`UserCalls.asm` for the simple ones,
`UserFiles.cpp`, `UserDevices.cpp`, `UserScreen.cpp`, `UserPrograms.cpp` and `UserThreads.cpp` for the ones made of
a block).  The function's arguments are pushed in order on the program's stack, A is set to where the first of them
is, and the `COP` is made; the result comes back in A, or A (low word) and X (high word) for a long.
The block calls take one block in the program's memory, which the kernel reads and writes the
answers into: one `COP` number covers many calls of a kind.

### What the kernel does with a call

`COP` is an interrupt, so it takes the processor into kernel mode
([Memory Map](memory-map.md#interrupts-from-user-mode)).  The kernel saves the program's registers,
runs the call on its own stack, and returns to the program with `RTI` with the result in its
registers.  A call runs with interrupts off, but where it waits (for a board, for a key, for the
screen's vertical blank) it lets them in while it does.

Before anything else, each call looks at the program's
[canaries](memory-map.md#a-processs-bank-0): if the program has written over either, the call
ends it instead ([`KERNAL_RESULT_STACK_OVERFLOW`] or [`KERNAL_RESULT_NULL_WRITE`] for the program that
ran it).  So does one that finds the program has [read or written a bank it hasn't](memory.md#mistakes)
([`KERNAL_RESULT_BAD_ACCESS`]).

A call is given addresses in the program's memory, as the program sees it.  The kernel reads and
writes them through the program's page of the remap table, a bank at a time, so what it is given can
be anywhere the program has memory, across banks too.  An address in a bank the program hasn't is
refused ([`KERNAL_RESULT_BAD_ADDRESS`], or [`KERNAL_DEVICE_BAD_ARGUMENT`] for the device and screen
calls): a call can't reach another program's memory or the kernel's.

On the emulator at the board's 20MHz the shortest call takes about 3,100 processor cycles from the
`COP` to the program running again.  Most of that is getting into the kernel and back out; a call
that reads a file or waits for a board takes as long as that does.

### Results

The program, file and memory calls return a `KERNAL_RESULT_*`:

| Result | Value | What |
|---|---|---|
| [`KERNAL_RESULT_SUCCESS`] | 0 | |
| [`KERNAL_RESULT_NOT_FOUND`] | 1 | No such file (or directory), or no such shared block; [`KernalEndThread`] from main |
| [`KERNAL_RESULT_BAD_FILE`] | 2 | Not an executable, or a file that couldn't be read or written |
| [`KERNAL_RESULT_NO_MEMORY`] | 3 | Not the memory: for a program to run, a bank to map, a shared block, or a thread's stack |
| [`KERNAL_RESULT_NO_ENTRY`] | 4 | An executable without `UserStart` |
| [`KERNAL_RESULT_EXITED`] | 5 | [`KernalExecute`]: the program ran and exited |
| [`KERNAL_RESULT_NO_PROCESS`] | 6 | [`KernalExecute`], [`KernalStartProgram`], [`KernalStartThread`]: 13 programs and threads are running |
| [`KERNAL_RESULT_BAD_ADDRESS`] | 7 | Memory the program hasn't, or an executable with code in bank 0 or the maths tables' banks |
| [`KERNAL_RESULT_END`] | 8 | [`KernalDirectoryEntry`]: there are no more entries |
| [`KERNAL_RESULT_STACK_OVERFLOW`] | 9 | [`KernalExecute`]: the program's stack grew past its room |
| [`KERNAL_RESULT_NULL_WRITE`] | 10 | [`KernalExecute`]: the program wrote through a NULL pointer |
| [`KERNAL_RESULT_NO_HANDLE`] | 11 | [`KernalFileOpen`]: the kernel has no file handles left |
| [`KERNAL_RESULT_BAD_HANDLE`] | 12 | Not a file handle of this program's |
| [`KERNAL_RESULT_NOT_EMPTY`] | 13 | [`KernalRemoveDirectory`]: the directory has files or directories in it |
| [`KERNAL_RESULT_ENDED`] | 14 | [`KernalWaitForProgram`], [`KernalSleep`], [`KernalWaitForThread`], [`KernalWaitOnAddress`]: the caller was asked to end while it waited; [`KernalStartThread`]: the program is being ended |
| [`KERNAL_RESULT_RUNNING`] | 15 | [`KernalWaitForProgram`], [`KernalWaitForThread`]: it hasn't ended yet; [`KernalWaitOnAddress`]: no wake came in time |
| [`KERNAL_RESULT_NOT_CHILD`] | 16 | [`KernalWaitForProgram`]: not a program the caller started (or it was already waited for); [`KernalWaitForThread`], [`KernalLetGoThread`]: not another of the program's threads (or it was let go, or waited for already) |
| [`KERNAL_RESULT_NOT_FOREGROUND`] | 17 | [`KernalGiveConsole`]: the caller hasn't the console to give |
| [`KERNAL_RESULT_NO_PROCESSOR`] | 18 | [`KernalStartProgram`]: the processor it names isn't up, or didn't answer |
| [`KERNAL_RESULT_NO_CLOCK`] | 19 | [`KernalGetTime`], [`KernalSetTime`]: the machine has no clock, or it isn't set |
| [`KERNAL_RESULT_BAD_TIME`] | 20 | [`KernalSetTime`], [`KernalSetZone`]: a time or zone the clock doesn't keep |
| [`KERNAL_RESULT_IN_USE`] | 21 | [`KernalUnmount`], [`KernalFormat`]: a file on the card is open; a call on a file, or running one: [it is open](#open-files) |
| [`KERNAL_RESULT_BAD_ARGUMENTS`] | 22 | [`KernalExecute`], [`KernalStartProgram`]: the arguments are 128 bytes long or more, or aren't in the caller's memory |
| [`KERNAL_RESULT_BAD_ACCESS`] | 23 | [`KernalExecute`]: the program read or wrote a bank it hasn't, on a machine with the Bad Access board |

The device and screen calls return a `KERNAL_DEVICE_*`:

| Result | Value | What |
|---|---|---|
| [`KERNAL_DEVICE_SUCCESS`] | 0 | |
| [`KERNAL_DEVICE_NOT_SUPPORTED`] | 1 | The board's driver doesn't do that |
| [`KERNAL_DEVICE_BAD_UNIT`] | 2 | The board hasn't that unit |
| [`KERNAL_DEVICE_IN_USE`] | 3 | Another program has the board (or the unit, or the screen) |
| [`KERNAL_DEVICE_NOT_OPEN`] | 4 | A screen call that needs the picture, from a program that hasn't it |
| [`KERNAL_DEVICE_BAD_ARGUMENT`] | 5 | |
| [`KERNAL_DEVICE_FAILED`] | 6 | The board didn't do it |
| [`KERNAL_DEVICE_TIMEOUT`] | 7 | [`KernalDeviceWait`]: what it waited for didn't happen in time |
| [`KERNAL_DEVICE_NOT_FOUND`] | 8 | No such board, no driver for it, or no board at that index (a scaled blit's Graphics Board) |
| [`KERNAL_DEVICE_NO_HANDLES`] | 9 | The kernel has no handles left (device handles, or images) |
| [`KERNAL_DEVICE_BAD_HANDLE`] | 10 | Not a handle of this program's |
| [`KERNAL_DEVICE_NO_MEMORY`] | 11 | [`SFTImageMake`]: not the memory for the image |

## Programs

A program is an executable on the SD card, made by the linker
([Building Programs](../compiler/building.md)).  The first is the start up program
([Starting Up](boot.md)); the shell runs the rest ([Console and Shell](console.md)).

| Call | What it does |
|---|---|
| `KernalExecute(path, arguments, &exitCode)` | Runs the executable at `path` as a new program, with `arguments` as its command line, and waits for it to end; it has the console while it runs if the caller had it.  [`KERNAL_RESULT_EXITED`] with its exit code ([`KERNAL_ENDED_EXIT_CODE`] if it was ended), or why it couldn't run ([`KERNAL_RESULT_BAD_ARGUMENTS`] for arguments 128 bytes long or more). |
| [`KernalStartProgram`]`(path, arguments, flags, &program)` | Starts the executable at `path` as a new program in the background, and goes on.  [`KERNAL_START_SHARE`]: what it writes to the console is shown.  On Mainboard Full a program on MPU0 starts it on the least busy processor (2 for each program that runs, 1 for each that sleeps; MPU0 if they are as busy), or on the one [`KERNAL_START_ON`]`(n)` names, where it stays; a program on MPU1 or MPU2 starts it on its own. |
| [`KernalWaitForProgram`]`(program, ticks, &exitCode)` | Waits up to `ticks` ([`KERNAL_WAIT_FOREVER`]) for a program the caller started to end, and forgets it: its result as [`KernalExecute`]'s, or [`KERNAL_RESULT_RUNNING`]. |
| [`KernalEndProgram`]`(program)` | Asks a program to end: it ends at its next kernel call or turn, and a call it is waiting in gives up. |
| [`KernalNextProgram`]`(after, &info)` | The running programs, highest ID first, MPU0's, then MPU1's and MPU2's: each one's ID, parent, state, whether it has the console, and path. |
| [`KernalSleep`]`(ticks)` | Sleeps for `ticks` of the timer (256 a second) while other programs run. |
| [`KernalGiveConsole`]`(program)` | Gives the console to another program, on any processor; it comes back when that program ends. |
| [`KernalProgramID()`] | The program's own ID. |
| [`KernalGetTicks()`] | The timer's ticks (256 a second, [`KERNAL_TICKS_PER_SECOND`]) since the program's processor started. |
| [`KernalGetClockRate()`] | The program's processor's clock in Hz, which the kernel measured against the timer as it started, to the nearest kHz.  A VIA's PHI2 is half of it. |
| Exit | Returning from `main`, or [`exit`] (Libc65), with the exit code. |
| `KernalPutValue(value)` | Gives the kernel a word it keeps in its status, for tests to read. |

A program's command line is its path and the arguments its parent gave ([`KernalExecute`],
[`KernalStartProgram`]):

- the start up program's are what follows its path on `\OS\STARTUP.TXT`'s first line;
- `INIT.EXE`'s run setting passes what follows the path on its line;
- the shell passes what follows the program's name, as typed.

The kernel writes them at [`KERNAL_COMMAND_LINE_ADDRESS`] (`$FF0400`, [`SKernalCommandLine`]) as it loads the
program.  `UserStart` has Libc65 split them before calling `main(int argc, char** argv)`: `argv[0]` is the path, and
the words follow, split at spaces and tabs, double quotes keeping spaces in a word and taken off
(`"\OS\My File.DRG"` is one).  A `main` declared with no parameters is called the same way and ignores them.

Arguments are shorter than [`KERNAL_COMMAND_LINE_SIZE`] (128 bytes, with their end); longer ones are refused, never
cut.  A program that took a number before the command line reads it with [`KernalArgumentNumber`], and gives one
with [`KernalNumberArguments`].

Up to 13 programs and [threads](#threads) run side by side, each program a process with its own memory
([Memory Management](memory.md)) and ID:
the start up program is `$FF`, and the next takes the highest ID free, from `$FE` down to `$F2` (`$FB` is the
kernel's copier's).  They take turns of five timer ticks (20ms), and one waiting in a kernel call (a key, a
device, [`KernalSleep`], another program) lets the others run until what it waits for happens; the program with the
console runs first when an interrupt it waits for comes.

On Mainboard Full each processor runs up to 13, and a program's ID has its processor's number above
[`KERNAL_PROGRAM_PROCESSOR_SHIFT`] (`$01FF` is MPU1's first): [`KernalWaitForProgram`], [`KernalEndProgram`],
[`KernalNextProgram`], [`KernalGiveConsole`] and [`KernalProgramID()`] take or give such IDs, and MPU0's programs keep
theirs.  The console and the screen are MPU0's: a program on MPU1 or MPU2 writes, reads, waits for a key and draws
as one on MPU0 does, its calls carried to MPU0, and has the console when it is given it.

One program has the console (its keyboard and text): the start up program, and a program run with [`KernalExecute`]
while it runs.  A started program runs in the background: it reads nothing, and a wait for input lasts until it is
given the console ([`KernalGiveConsole`]); what it writes is dropped unless it was started with
[`KERNAL_START_SHARE`].  A program that ends before the programs it started leaves them running, now the kernel's
(their parent 0 in [`KernalNextProgram`]'s list), and they are forgotten as they end.  When the start up program ends,
every program does.
The shell's `&`, `jobs`, `fg` and `kill` use these calls ([Console and Shell](console.md)).

The kernel loads the executable into banks of the new process's own, maps its heap, writes its
command line in its bank `$FF`, and starts it at `UserStart` in user mode.  When it
ends, everything it had goes back: its memory, its device handles (and the boards it had open), the
screen if it had the picture, and its images.  The emulator's debugger is told of each process
starting and ending.

## Threads

A program can run more than one thread: each runs a function of the program's beside the others, as programs run
beside each other, taking turns.  A program's threads share all of its memory, bank 0 too, so a pointer to one
thread's local works in another, and its handles, files and boards.

| Call | What it does |
|---|---|
| [`KernalStartThread`]`(entry, argument, stackSize, &thread)` | Starts a thread running `entry(argument)` (a `void* (*)(void*)`) on a stack of `stackSize` bytes, rounded up to 256 (0 gives [`KERNAL_THREAD_STACK_SIZE`], 16KB); its ID goes in `thread`.  [`KERNAL_RESULT_NO_PROCESS`] when 13 programs and threads are running, [`KERNAL_RESULT_NO_MEMORY`] when bank 0 has no room for the stack. |
| [`KernalWaitForThread`]`(thread, ticks, &result)` | Waits up to `ticks` ([`KERNAL_WAIT_FOREVER`]) for another of the program's threads to end, and forgets it: what its entry returned, or gave [`KernalEndThread`], in `result`; or [`KERNAL_RESULT_RUNNING`]. |
| [`KernalLetGoThread`]`(thread)` | Nothing will wait for the thread: it is forgotten as it ends. |
| [`KernalEndThread`]`(result)` | Ends the calling thread, as returning from its entry does.  Main isn't a thread: there it returns [`KERNAL_RESULT_NOT_FOUND`]. |
| [`KernalYield()`] | Gives the rest of the turn to the next program or thread. |
| [`KernalThreadID()`] | The calling thread's ID; main's is the program's ([`KernalProgramID()`]). |
| [`KernalWaitOnAddress`]`(&word, value, ticks)` | Sleeps until another of the program's threads wakes `word`, for up to `ticks`, but only if `word` still holds `value`. |
| [`KernalWakeAddress`]`(&word, count)` | Wakes up to `count` of the program's threads waiting on `word`, and says how many it woke. |

A thread takes one of the 13 places programs have.  Its stack is a part of the program's bank 0: main's stack from
`$EFFF` down, the threads' from `$0200` up, each with a canary at its bottom
([A process's bank 0](memory-map.md#a-processs-bank-0)).  The kernel keeps 1KB below main's stack pointer free when
it places a thread's stack.  A stack grown past its canary ends the program, as main's does.

Each thread has its own copy of the program's `thread_local` variables, at the bottom of its room below the canary.
They are cleared, then made as main's were, before its entry runs, and destroyed as it ends
([Start-up and Exit](../compiler/reference/startup.md#each-threads-own)).  A static local reached by a second thread
while the first is making it waits until it is made
([Objects at Run Time](../compiler/reference/objects.md#static-local-guards)).

A program that starts threads defines `__HCP65_THREADS__`
([Building Programs](../compiler/building.md#projects-hcp65-settings)), so Libc65's [`malloc`], stdio and the
rest lock what the threads share ([Libc65](../compiler/libc65.md#threads)).  BaseLib's [`CNativeThread`] asks for
3KB (`KERNAL_THREADS_STACK_SIZE`) unless its `Start` is given a size.

Returning from `main`, [`exit`] from any thread, and [`KernalEndProgram`] (the shell's `kill`) end every thread of
the program; a thread returning from its entry ends only itself.  The program's memory, handles and files are freed
when its last thread has gone, and its parent then sees it end with main's exit code.

Two threads changing the same data need a lock.  A lock is a word taken with an atomic exchange (Libc65's
`<atomic>`), and only a thread that finds it taken calls the kernel: it waits on the word with
[`KernalWaitOnAddress`], and the thread letting the lock go wakes it with [`KernalWakeAddress`].  The kernel reads the
word itself before it sleeps, with nothing running between its look and the sleep, so no wake is lost; the word may
be in any of the program's memory, a low bank of the heap too.  Code that sets I (`SEI`) isn't switched away from by
the timer for up to a whole turn more ([`KERNAL_PROGRAM_TURN_TICKS`], 5 ticks), so a few instructions with I set are
atomic against the program's other threads, as they are against interrupts; a thread that leaves I set longer is
switched away from anyway, so the machine's other programs still run.

## Time

The mainboard's real time clock keeps the date and time in UTC, on its battery
([Kernal](design/kernal.md#real-time-clock)).

| Call | What it does |
|---|---|
| [`KernalGetTime`]`(&time)` | The time, UTC seconds since 1970 (a 64 bit [`time_t`]).  1980-01-01 00:00:00 and [`KERNAL_RESULT_NO_CLOCK`] when the machine has no clock, its battery was flat, or it holds no date. |
| [`KernalSetTime`]`(time)` | Sets the clock, which counts on from it.  [`KERNAL_RESULT_BAD_TIME`] outside 2000 to 2199. |
| [`KernalGetZone`]`(&minutes)` | The minutes local time is ahead of UTC. |
| [`KernalSetZone`]`(minutes)` | Sets them, [`KERNAL_ZONE_MIN`] to [`KERNAL_ZONE_MAX`] (UTC-12:00 to UTC+14:00).  The kernel keeps them until a reset; the shell keeps them in `\OS\CLOCK.TXT` and gives them to the kernel as it starts. |

Libc65's [`time`] is [`KernalGetTime`]'s time, and its [`localtime`] adds the zone and [`mktime`] takes it away
([The C Library](../compiler/libc65.md#input-and-output)).  A program on MPU1 or MPU2 reaches MPU0's clock, its calls
carried there.  The shell's `date` shows and sets them ([Console and Shell](console.md)).

## Files

Every SD card is a FAT volume.  A path is from the root, with backslashes (`\OS\INIT.EXE`); names are FAT's, so case
doesn't matter.  They are in Latin-1, as the console is, so an accented letter is one byte and a PC reads the same
name; its case doesn't matter either.  The root is the card the machine started from, the system card.  Each other
card is a directory of the root, listed after the root's own entries: `\SDn` for the card in socket `n` of the first
SD Card Board, `\SDb.n` for socket `n` of a later board `b` (`\SD1.1`), and the system card's own socket has no
name.  A card is mounted the first time a path reaches it, so a card put in while the machine runs is found then;
listing the root doesn't mount one, and lists a card without a volume until a path into it finds none;
[`KernalUnmount`] lets it go to be taken out.  A file can't be renamed from one card to another: copy it.  The calls
by path and the system calls take paths of up to 260 characters (FAT's longest); [`KernalExecute`]'s path is up to
127.

| Call | What it does |
|---|---|
| `KernalFileSize(path)` | The file's size in bytes, or [`KERNAL_FILE_NOT_FOUND`] (`$FFFFFFFF`). |
| `KernalFileLoad(path, dest, maxSize)` | Reads the file to `dest`, up to `maxSize` bytes.  [`KERNAL_RESULT_SUCCESS`] if it read the whole file. |
| `KernalFileRead(path, offset, dest, size)` | Reads `#!text size` bytes of the file from `offset`.  [`KERNAL_RESULT_BAD_FILE`] if the file hasn't them all. |
| `KernalFileWrite(path, source, size)` | Writes the file whole: made if it isn't there, emptied first if it is. |
| `KernalFileDelete(path)` | Deletes the file.  [`KERNAL_RESULT_NOT_FOUND`] if there is none, [`KERNAL_RESULT_BAD_FILE`] if it is a directory. |
| `KernalDirectoryEntry(path, index, &entry)` | The `index`th entry (from 0, without `.` and `..`) of the directory: its name, size, attributes (`KERNAL_FILE_*`), and when it was made and last written, as FAT keeps them (local time; [`KERNAL_FILE_YEAR`] and the rest take them apart, and 1980-01-01 00:00 is a file written with no clock set).  [`KERNAL_RESULT_END`] after the last. |
| `KernalMakeDirectory(path)` | Makes the directory. |
| `KernalUnmount(path)` | Lets the card `path` names (`\SDn` or `\SDb.n`) go, so it can be taken out: what the kernel had of it is written first.  [`KERNAL_RESULT_IN_USE`] while a file on it is open, [`KERNAL_RESULT_NOT_FOUND`] if it isn't a card, [`KERNAL_RESULT_BAD_FILE`] if what the kernel had couldn't be written (the card is let go all the same).  A path that reaches the card mounts it again. |
| `KernalVolumeInfo(path, index, &info)` | The volume `path` is on, or with `path` [`NULL`] the `index`th volume (the system card's, then each card's, mounting the cards that came up): its card's name (`SD1`, or none for the system card), FAT label, cluster size, clusters, free clusters and FAT16 or FAT32 ([`SKernalVolumeInfo`]).  The free clusters are counted from the FAT the first time after the card is mounted, then kept as files are written and deleted.  [`KERNAL_RESULT_END`] after the last volume, [`KERNAL_RESULT_NOT_FOUND`] if `path` names a card that isn't there, [`KERNAL_RESULT_BAD_FILE`] if the FAT couldn't be read. |
| `KernalFormat(path, label)` | Formats the card `path` names (`\SDn` or `\SDb.n`) as FAT32 (FAT16 if it is under 32.5MB), labelled `label` (up to 11 characters a short name can have, but no full stop, kept in capitals; or [`NULL`]), and mounts it: what was on it is gone.  [`KERNAL_RESULT_NOT_FOUND`] if it isn't a card (the system card has no such name) or the socket is empty, [`KERNAL_RESULT_IN_USE`] while a file on it is open, [`KERNAL_RESULT_BAD_FILE`] for a label FAT can't have, a card too small for FAT or one that couldn't be written. |

Reading a whole file at once wants the memory for it: [`KernalFileSize`], then [`malloc`] that much and
[`KernalFileLoad`].  [`KernalFileRead`] reads a part of one, so a program can take a big file a piece at
a time.  The last seven calls are system calls (`COP 13`, [`SKernalSystemCall`]).

[`KernalLoadMathTables()`] is a system call too: the kernel loads the
[maths tables](runtime/w65c816.md#maths-tables) from `\OS\Math` to `$FB0000`, where every process
has them, unless it has loaded them since it started.  A program linked with them (`UserMathTables.asm`)
calls it as it starts, before its globals are made, and goes on if it fails; INIT calls it to say why.
The kernel flushes the volumes after each call that changes a card, so what a call wrote is on the
card when it returns.

### Open files

A program can open a file and read, write and seek in it a piece at a time, as C's files and
BaseLib's do: the file calls (`COP 16`, [`SKernalFileCall`]).  Libc65's host files are made of them
under the kernel ([C library](../compiler/libc65.md)).

| Call | What it does |
|---|---|
| `KernalFileOpen(path, mode, &handle)` | Opens the file and gives a handle.  The mode is [`KERNAL_FILE_READ`] (always allowed), [`KERNAL_FILE_WRITE`], [`KERNAL_FILE_CREATE`] (made if it isn't there), [`KERNAL_FILE_TRUNCATE`] (emptied, with [`KERNAL_FILE_WRITE`]) and [`KERNAL_FILE_APPEND`] (every write goes at the end), or'ed together.  The position starts at 0. |
| `KernalFileClose(handle)` | Writes what is waiting and closes it. |
| `KernalFileReadHandle(handle, dest, length, &done)` | Reads up to `length` bytes from the position; `done` is how many there were (0 at the end). |
| `KernalFileWriteHandle(handle, source, length, &done)` | Writes `length` bytes at the position (at the end with [`KERNAL_FILE_APPEND`]), making the file longer if it goes past its end. |
| `KernalFileSeek(handle, offset, origin)` | Moves the position to `offset` from [`KERNAL_SEEK_SET`] (the start), [`KERNAL_SEEK_CURRENT`] or [`KERNAL_SEEK_END`]; the offset may be negative from the last two.  A position before the start is refused, and so is one past 4GB (a position is 32 bits, as a FAT file's is): the file stays where it was.  One past the end is kept, and the next write fills the gap with zeros first (a read there reads nothing), as C's files do. |
| `KernalFileTell(handle, &position)` | The position. |
| `KernalFileGetSize(handle, &size)` | The file's size. |
| `KernalFileTruncate(handle, size)` | Makes the file `#!text size` bytes: cut, or made longer with zeros.  The position stays. |
| `KernalFileFlush(handle)` | Writes what is waiting to the card. |
| `KernalFileRename(old, new)` | Renames or moves a file or directory. |
| `KernalRemoveDirectory(path)` | Removes an empty directory ([`KERNAL_RESULT_NOT_EMPTY`] if it isn't, [`KERNAL_RESULT_NOT_FOUND`] if there is none, [`KERNAL_RESULT_BAD_FILE`] if it is a file). |
| `KernalFileTouch(path)` | Makes an empty file, or empties the one there. |
| `KernalFileFind(path, &found, &size)` | Whether `path` is a file or a directory ([`KERNAL_FIND_FILE`], [`KERNAL_FIND_DIRECTORY`] or [`KERNAL_FIND_NONE`]), and a file's size.  `\` is the root directory. |
| `KernalProgramPath(dest, size)` | The path the program was run from, `\FILETEST\FILETEST.EXE`: Libc65 starts a program's current directory at its folder. |

The kernel has 64 file handles for all the programs together, and a handle is only good in the
program that opened it.  Each open file has its cluster's buffer (4KB on a 512MB card, 16KB on a
32GB one) in the kernel's main memory heap, not its 64KB heap in MPU RAM.  When a program ends, the kernel
closes the files it left open.

A file can be open any number of times for reading, or once for writing, by all the programs together.
Anything else is refused with [`KERNAL_RESULT_IN_USE`]: opening a file to write it (or to create or
empty it) while it is open, opening it at all while it is open for writing, and reading, loading or
running it by its path then.  An open file can't be written by its path, emptied, renamed or deleted.
[`KernalFileSize`] and [`KernalFileFind`] still answer, with the size on the card, which is the size
when the file was last flushed.

## Memory

| Call | What it does |
|---|---|
| `KernalMemoryInfo(&info)` | Main memory's banks: all of them; those programs can have; those no program has; and the [low banks](memory.md#low-banks) and those of them free.  Also the size and use of the kernel's own heap. |
| `KernalMapBanks(bank, count)` | Gives the program `count` banks of its heap from `bank`, all or none. |
| `KernalUnmapBanks(bank, count)` | Takes back those of them it has. |
| [`KernalShareBanks`]`(bank, count, &id)` | A new [shared block](memory.md#shared-memory) of `count` banks, cleared, mapped from `bank`, and its ID. |
| [`KernalMapShared`]`(id, bank)` | Maps, from `bank`, a shared block another program made. |
| [`KernalUnmapShared`]`(bank)` | Unmaps the shared block mapped from `bank`; the last unmap frees it. |

Libc65's [`malloc`] makes the mapping calls itself as its heap grows and shrinks, so a program seldom
does.  [Memory Management](memory.md) says how a program's memory is arranged and what the calls
do.  They are system calls too.

## Devices

The boards in the device sockets, through their drivers: [`KernalDeviceInfo`], [`KernalDeviceIsOpen`],
[`KernalDeviceOpen`], [`KernalDeviceAllocate`], [`KernalDeviceClose`], [`KernalDeviceRead`], [`KernalDeviceWrite`],
[`KernalDeviceControl`] and [`KernalDeviceWait`] ([Devices and Main Memory](devices.md#using-a-board-from-a-program)).
A program opens a unit of a board, or has so many allocated (any that nobody has, all or none), and
gets a handle for each, which the other calls take; the kernel has 32
handles for all the programs together, on each processor.  Waits are in ticks, 256 to a second.  On
Mainboard Full a board on another processor is opened with that processor's number in the index's
high byte ([`KERNAL_DEVICE_ON`]), and the handle has it too.

Every program has the console's two handles, 0 for what is typed and 1 for text, without opening
them ([Console and Shell](console.md#console)).

## Screen

The picture the computer shows, which the kernel draws on the Video Board: setting a mode; the
frames; palettes; writing and reading pixels; blits of SFTs and images; images' handles; and the
mouse pointer ([Screen](screen.md)).  [Sprites](sprites.md) is how to draw a moving picture with them.

HCP65/User's `HCP65SFT.h` has what isn't a call but works with them: finding an image or a palette in
an SFT container, the palette of the colours an SFT pixel is, a palette's hash, and making an image
from an SFT ([`SFTImageMake`], which allocates and unpacks it, then gives the kernel a handle to it).
