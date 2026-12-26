# Memory Management

The HCP65 has two kinds of memory.  The processor board's 512KB of MPU RAM is the kernel's: its code,
its data, the drivers and the remap table.  Main memory is the memory boards', up to 16MB, and it is
what programs run in.  Both are counted in banks of 64KB, the W65C816's.  [Memory Map](memory-map.md) is
where everything is.

## Main memory's banks

At start up the kernel finds the memory boards and gives each a window of main memory
([Devices and Main Memory](devices.md#main-memory)).  It then has a table of main memory's 256
physical banks, each one of:

| Kind | What |
|---|---|
| Absent | No chip answers it.  Physical bank 0 is always taken as absent: a remap entry of 0 means "not mapped". |
| Tables | The four banks of the [maths tables](runtime/w65c816.md#maths-tables), which every process shares. |
| The kernel's heap | Banks the kernel's main memory heap has taken. |
| For processes | The rest: each either given to a process or free. |
| Low | Window 0's lower 2MB, banks `$01`–`$1F`, with a memory board there: only ever a program's heap ([below](#low-banks)). |
| The copier's | One bank, taken only when there are low banks. |
| Seldom code | The banks [OS3.SYS](boot.md#os3sys) is in: the highest free ones when it loads, after the kernel's heap took its first ([`KERNAL_BANK_SELDOM`]). |
| A satellite's | On the Full Mainboard, banks MPU0 has given to MPU1's or MPU2's pool, for that processor's processes and heap ([`KERNAL_BANK_SATELLITE`]). |

The kernel keeps a count of the banks for processes and of those free, and the bank below which none
is free, so giving a bank out doesn't search the whole table.  Processes are given banks from the
bottom of main memory up, the lowest free first; the kernel's heap takes them from the top down.
With one Memory Board (window 1, `$400000`–`$7FFFFF`) the tables are banks `$40`–`$43`, the kernel's
heap starts at `$7F`, the seldom code is below it (`$7D`–`$7E`: it is more than 64KB, 104,442 bytes in Release on
2026-12-24), and processes have the banks from `$44` up.  Those are physical banks: a process sees the tables at
`$FB0000` whichever they are.

**One bank is always kept free.**  No process is given main memory's last free bank: the kernel's
heap may need it.  A mapping that would take it fails with [`KERNAL_RESULT_NO_MEMORY`].

## Low banks

A memory board in window 0 has 4MB, but kernel mode reaches only its upper 2MB: below `$200000` it
sees MPU RAM, the ROM and the devices.  User mode reaches all of it, through a process's remap
page.  So window 0's physical banks `$01`–`$1F` are *low banks*: they are only ever a program's
heap, and only once every other bank but the one kept free has been given, so a program whose
memory fits never has one.  Bank 0 is never given.  [`KernalMemoryInfo`] counts them apart from
the others (`uiLowBanks` and `uiFreeLowBanks`).

The kernel reaches a low bank through its *copier*: a few bytes of code in a main memory bank of its
own, run in user mode with a remap page of its own (process ID `$FB`).  The copier's bank 0 is that
bank, and its bank 1 is the low bank.  It moves one run with `mvn`, between a 32KB bounce buffer in
its bank and the low bank, then goes back to the kernel with a `COP`.

So a call that reads or writes a program's memory in low banks ([`KernalCopyToUser`],
[`KernalCopyFromUser`], a file read or write, a path) does it a run at a time through the bounce
buffer.  The SD card is read into the bounce buffer first, as the SD Card Board's DMA can't reach a
low bank either.

The copier runs only inside a call, never from an interrupt (no interrupt handler touches a program's
memory), with interrupts on.  It isn't a process: the kernel tells a debugger its process ID, and
the debugger neither stops nor steps in it.

What it costs (measured 2026-12-04): a call's small result written into a low bank
takes about 1,900 cycles more than into other memory (19,400 against 17,500), and a 32KB file read
into low banks 21% more (mostly `mvn`'s 7 cycles a byte).  Without a memory board in window 0 there
are no low banks and no copier, and nothing changes.

The Video Board's and the Sound Board's drivers read a program's images and samples where they are,
and from low banks through the bounce buffer ([`KernalUserToBounce`]): a run of pixels or samples
at a time, a run-coded image's codes 64 bytes at a time, and a scaled image's row whole, so a row
of an image drawn scaled from low banks can't be wider than 32KB.

## Kernel's memory

The kernel has two heaps.

**MPU RAM's heap** is bank 6, `$060000`–`$06FFFF`, below the remap table: the kernel's own [`malloc`]
(Libc65's, over that one bank), which is always there.  [`KernalMemoryInfo`] gives its size and how
much of it is used.  The drivers the kernel loads go in MPU RAM from the end of its own data up to it, and the
remap table is bank 7.  Only the pages of process IDs `$F0` to `$FF` are kept for the table: below them, from
`$070000`, is the kernel's late code ([OS2.SYS](boot.md#os2sys)).

**The main memory heap** is for what must be in main memory: what a board reads or writes there (the
SD Card Board's DMA, the Blitter Board's copies), and what a driver keeps that is too big for MPU
RAM (the Video Board's driver's font).  Drivers have it as [`KernalMainMalloc`]`(bytes, oneBank)` and
[`KernalMainFree`].  It is BaseLib's [`CBankMallocator`]: when it hasn't room it takes free banks from
the top of main memory, and when a bank has nothing in it any more it gives it back, but for one it
keeps as a spare.  What is asked for with [`KERNAL_MAIN_ONE_BANK`] is all in one bank, for a board or
a 16 bit index that doesn't count past one; anything else may cross banks, and more than a bank is
a run of neighbouring banks.

## A process's memory

Each process sees its own 16MB: in user mode every bank of an address is looked up in the process's
256 byte page of the remap table ([Bank remapping](memory-map.md#bank-remapping)).  A process is given:

| Banks | What it is given |
|---|---|
| `$00` | A bank of its own: its stack, its direct page, the kernel's vectors and two canaries ([A process's bank 0](memory-map.md#a-processs-bank-0)) |
| `$01` up | The banks its code and data are in, at the addresses they were linked at |
| From `$20`, or the bank after its code and data if that is higher, to `$FA` | Its heap, as it asks for it, and `UserHeapSize` of it at once if the program has that symbol; and the [shared blocks](#shared-memory) it maps |
| `$FB`–`$FE` | The maths tables: the same physical banks in every process |
| `$FF` | A bank of its own, with the heap block at `$FF0300` and the program's command line at `$FF0400` ([`SKernalCommandLine`]) |

The kernel reads the executable's sections straight from the SD card into the process's banks.  A
section anywhere else (in bank 0, or from `$FB0000`, the tables') is refused, [`KERNAL_RESULT_BAD_ADDRESS`],
before anything is mapped: the linker's `-limit` normally stops a program that big being made at all.
The heap starts at the first bank after the highest section, or at `$200000` if that is higher, so most
programs' heaps start where they always did; the heap block says where.  A program whose code and data
leave no room before the tables for its `UserHeapSize` is [`KERNAL_RESULT_NO_MEMORY`].
Banks aren't cleared before a process has them; a program's start up clears its own `bss`.

### Heap

Libc65's [`malloc`] (on the W65C816, BaseLib's [`CBankMallocator`]) runs the heap inside the program.
Every bank of the heap is a region of its own, so no block crosses a bank.  Small blocks come from
the banks at the bottom of the heap.  A block too big for a bank (from [`malloc32`], or [`malloc`]'s
largest sizes) is whole neighbouring banks from the top, rounded up to 64KB.  [`free`] and [`realloc`]
take both kinds.

The heap is mapped as it is used.  At its first [`malloc`], Libc65 reads the heap block the kernel
wrote at `$FF0300` ([`SKernalHeapInfo`]: what was mapped at load; the `HEAP` marker; and the heap's
first byte and the byte past its last), and from then on:

- a bank is mapped ([`KernalMapBanks`]) the first time the heap puts a block in it;
- a bank is given back ([`KernalUnmapBanks`]) when its last block is freed, but one empty bank is kept
  for what comes next;
- the maths tables' banks are never used;
- [`malloc`] returns NULL when main memory has no free bank left but the one the kernel keeps.

Only taking or giving back a bank is a kernel call; every other allocation is as fast as anywhere
else.  A program run without the kernel (on the compiler's test machine, which has no heap block) has its
whole heap there from the start.

### Mapping and unmapping

[`KernalMapBanks`]`(bank, count)` gives the program `count` banks of its heap from `bank`, the address
of the first one's first byte:

- every bank must be the heap's: from its first bank (the heap block's start) to `$FAFFFF`, or the call is
  [`KERNAL_RESULT_BAD_ADDRESS`];
- it maps all of them or none: if that would leave main memory with no free bank,
  [`KERNAL_RESULT_NO_MEMORY`], and nothing changes;
- a bank the program already has is left as it is;
- each new bank is the lowest free physical bank, so a program's banks needn't be next to each
  other in main memory.

[`KernalUnmapBanks`]`(bank, count)` takes back those of the banks the program has and leaves the rest.

On the emulator at 20MHz mapping one bank takes about 3,500 processor cycles from the `COP` to the
program running again, and unmapping one about the same; each bank more in the same call adds about
800 cycles to a mapping and 150 to an unmapping.

### Shared memory

Programs running together can share memory in whole banks: a block of banks of main memory that each of them maps
at banks of its own heap.  A program's [threads](design/kernal.md#threads) share all of its memory already; a
block is for separate programs, such as a program and the helpers it starts.

| Call | What it does |
|---|---|
| [`KernalShareBanks`]`(bank, count, &id)` | A new block of `count` banks, cleared, mapped from `bank`; its ID, 1 to [`KERNAL_MAX_SHARED_BLOCKS`] (8), in `id`. |
| [`KernalMapShared`]`(id, bank)` | Maps block `id` from `bank`. |
| [`KernalUnmapShared`]`(bank)` | Unmaps the block mapped from `bank`. |

- Each program chooses where it maps a block, so a block may be at different addresses in different programs:
  what is kept in it holds offsets from its start, not pointers.
- The banks must be heap banks the program hasn't mapped, or the call is [`KERNAL_RESULT_BAD_ADDRESS`]; a program
  maps a block once.  Choose banks the heap won't grow into, the highest below `$FB0000` say: the heap's
  [`KernalMapBanks`] refuses a bank a block is mapped at, so [`malloc`] would stop there.
- A program gives a block's ID to the programs it starts, in their arguments for instance.  Any program with the ID
  can map it, on any processor of the Full Mainboard: a block is the machine's, not one processor's.
- The kernel frees a block when the last program mapping it unmaps it or ends.  [`KernalMapShared`] on a freed
  block, or an ID that was never given, is [`KERNAL_RESULT_NOT_FOUND`].
- A block's banks are main memory the kernel reaches (never [low banks](#low-banks)), and never main memory's last
  free bank, which the kernel keeps: [`KERNAL_RESULT_NO_MEMORY`] when there isn't room, or 8 blocks are shared.
- Nothing locks a block.  Shared data needs structures with one writer for each part (a ring buffer with one writer
  and one reader, say), and on the Full Mainboard, whose processors share main memory, nothing that relies on a
  read-modify-write instruction being atomic: another processor can write between its read and its write.

## When a process ends

Every physical bank the process had goes back (its low banks too), the shared blocks it mapped are unmapped (and
freed if it was the last to map them), and its page of the remap table is cleared.  Its
device handles are closed (and the boards let go), the screen goes back to the console if it had
the picture, and the kernel drops its [images](screen.md#images)' handles; the images themselves
were in its heap, so they went with it.  The process ID is free for the next.

## Mistakes

The kernel catches two common ones on any machine, with the [canaries](memory-map.md#a-processs-bank-0) in a
process's bank 0: a write through a NULL pointer, and a stack that grows past its room.  Each kernel
call looks at them (about 200 cycles of the call); a changed one ends the program, and
[`KernalExecute`] returns [`KERNAL_RESULT_NULL_WRITE`] or [`KERNAL_RESULT_STACK_OVERFLOW`] to the program
that ran it.  They are noticed at the next call, not when they happen.

A write through a pointer into a bank the program hasn't is caught on a machine with the Bad Access board, which the
emulator has and the real machine doesn't yet.  The board interrupts at the end of the write
([Bad Access](registers.md#1-bad-access)), the kernel ends the program within an instruction or so,
and [`KernalExecute`] returns [`KERNAL_RESULT_BAD_ACCESS`].  A program that has turned interrupts off is
ended at its next kernel call or the end of its turn.  A read isn't noticed.

Without the board nothing notices.  The bank's remap entry is 0, which is physical bank 0: no
process's and not the kernel's (unless a Memory Board has window 0 there is nothing there at all), so
such a write harms no one but the program that makes it, which reads back whatever the bus has.

What nothing catches is a heap block used after it was freed while the program still has its bank:
the heap may have given it to something else.

## On the emulator

In the emulator's fill mode every bank the kernel gives a process is filled with the fill byte
first, so a program that reads memory it never wrote sees the same byte each time, and a debugger
can tell what hasn't been written.  The kernel tells the emulator of each bank it gives, through
the debug port, for this.
