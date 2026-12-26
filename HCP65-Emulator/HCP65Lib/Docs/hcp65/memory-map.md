# Memory Map

The W65C816 has a 24 bit address bus: 256 banks of 64KB, 16MB in all.  What those addresses reach
depends on whether the processor is in kernel mode or user mode.

## Kernel mode and user mode

The processor board counts how deeply it is nested in interrupts (*HCP65 Kernal Mode* sheet).

- The count goes up by one each time the processor fetches an interrupt vector: IRQ, NMI, BRK, COP,
  ABORT or RESET.
- It goes down by one each time an `RTI` (opcode `$40`) is executed.
- A count of **zero is user mode**.  Any count **above zero is kernel mode**.

Reset clears the count, and fetching the reset vector counts it up to one, so the processor starts
in kernel mode.  The kernel starts a user process by returning to it with `RTI`.

The count can be read and written through the [Interrupt Depth](registers.md#9-interrupt-depth)
register.

## Kernel mode

In kernel mode the bottom 2MB holds the processor board's own memory and the devices, and main
memory starts at 2MB (*HCP65 MPU Address Decode* sheet).

| Address | Size | What |
|---|---|---|
| `$000000`–`$07FFFF` | 512KB | MPU RAM |
| `$080000`–`$0FFFFF` | 512KB | MPU ROM |
| `$100000`–`$107FFF` | 32KB | [On-board registers](registers.md) (device slot 0) |
| `$108000`–`$13FFFF` | 7 × 32KB | [Devices 1–7](devices.md#device-sockets) |
| `$140000`–`$17FFFF` | 256KB | Nothing |
| `$180000`–`$1FFFFF` | 4 × 128KB | [Devices 16–19](devices.md#device-sockets) |
| `$200000`–`$FFFFFF` | 14MB | [Main memory](devices.md#main-memory) |

The kernel cannot reach the first 2MB of main memory; that part is only reachable from user mode.

The MPU RAM is an AS7C34096 static RAM.  The MPU ROM is an SST39LF040 flash chip whose write line is
connected, so it can be reprogrammed in place using the flash chip's command sequences.

### RAM and ROM swap at boot

The processor starts in emulation mode, and its reset vector is read from the top of bank 0.  For
that to come from ROM, the RAM and ROM chip selects start out swapped:

| | Before the first switch to native mode | After it |
|---|---|---|
| `$000000`–`$07FFFF` | MPU ROM | MPU RAM |
| `$080000`–`$0FFFFF` | MPU RAM | MPU ROM |

A latch on the *W65C816 Breakout* sheet is set when the processor's E output first goes low (the
first `XCE` into native mode) and is only cleared by reset.  So the boot loader in the ROM switches
to native mode, then copies itself from the ROM into RAM and carries on running there
([Starting Up](boot.md)).

The [NMI timer](registers.md#6-timer-speed-select) is also held stopped until this latch is set.

## User mode

In user mode there are no devices, no MPU RAM and no MPU ROM: every address goes to
[main memory](devices.md#main-memory), all 16MB of it.

### Bank remapping

Each user process sees its own banks.  On every access the processor board replaces the bank
byte (address bits A16–A23) with a byte looked up in a table in MPU RAM:

```
physical bank = MPU RAM [ $070000 + ProcessID × $100 + bank ]
```

The table is the top 64KB of MPU RAM: one 256 byte page per process, one byte per bank.  The
[Process ID](registers.md#8-process-id) register picks the page.  For example, if process 5's
page holds `$42` at offset 0, then process 5's bank 0 is physical bank `$42` of main memory.
The kernel uses only the pages of process IDs `$F0` to `$FF`, and keeps code in the rest of the
bank ([OS2.SYS](boot.md#os2sys)).

A 0 means the process hasn't that bank.  An access to it goes to physical bank 0, which is no process's, and
the Bad Access board, where it is fitted, tells the kernel of a write there ([Bad Access](registers.md#1-bad-access)).

The lookup happens in the first half of each bus cycle, while PHI2 is low.  No remapping is done in
kernel mode; the kernel sees physical addresses.

### Interrupts from user mode

An interrupt taken in user mode does all of its stack work in user mode, on the process's own stack
in its own bank 0.  The processor pushes the program bank, the return address and the status first;
only the vector pull (VPB low) counts the [kernel mode count](#kernel-mode-and-user-mode) up.  `RTI`
counts it back down as soon as its opcode is fetched, so its pulls come back from the same stack.

The count is decoded straight away, but the rest of the processor board takes kernel mode from a
latch that changes at the end of each cycle.  So the vector's first byte is still read in user mode,
from the process's own bank 0, and only its second byte comes from the kernel's bank 0.  For that
reason **every process's bank 0 holds the same vectors as the kernel's**: when the kernel loads a
program it copies `$FFE0`–`$FFFF` of its bank 0 into the process's bank 0.  A process's stack ends
below them, at `$EFFF`.

A program can overwrite its own copy of the vectors, since its bank 0 is its own memory.  That only
breaks the program that does it: the next interrupt it takes goes wrong, and no other process is
affected.

Until the kernel has moved the stack pointer to a kernel stack, it still holds the process's address,
and in kernel mode that would be the kernel's bank 0.  So the kernel leaves bank 0 the process's
([Bank 0 Claimed](registers.md#4-bank-0-claimed)) until then, and lets it go again before
it loads the process's stack pointer to return: anything pushed in between lands on the process's
own stack.  Instructions are still fetched from the kernel's bank 0.

### A process's bank 0

| Address | What |
|---|---|
| `$0000`–`$0007` | The NULL canary |
| `$0100`–`$01FF` | The direct page the program starts with |
| `$0200`–`$0207` | The stack canary |
| `$0208`–`$EFFF` | The stack, from `$EFFF` down; a program's threads' rooms from `$0200` up, each its `thread_local` data, a canary, then its stack |
| `$F000`–`$F003` | The running thread's `thread_local` data's distance from the program's linked copy, 0 for main, written by the kernel as it switches to a thread |
| `$FFE0`–`$FFFF` | The copy of the kernel's vectors |

The kernel writes the two canaries, eight bytes of a pattern, when it loads the program, and looks
at them at each kernel call the program makes:

- A NULL pointer's reads and writes land at the bottom of the bank, so a write through one changes
  the first canary.  The direct page starts above the NULL canary so that nothing a program does on
  purpose touches it.
- A stack that grows past its room writes over the second canary before anything else.

Either way the kernel ends the program at its next call.  [`KernalExecute`] returns
[`KERNAL_RESULT_NULL_WRITE`] or [`KERNAL_RESULT_STACK_OVERFLOW`] (with an exit code of 0) instead of
[`KERNAL_RESULT_EXITED`]; the NULL canary is looked at first, so with both changed it is a NULL write.

It doesn't say which instruction did it, only that it happened since the program's last call.  A
write past a canary that misses its eight bytes, or a NULL pointer's read, isn't noticed.  The check
costs about 200 cycles of each call, which takes about 2,900 without it.

A program with [threads](kernel-calls.md#threads) has their stacks in the same bank 0, each of the size it was
started with, placed from `$0200` up in the first room free, never within 1KB of main's stack pointer.  Each has a
stack canary at its bottom, and main's moves to just above the highest thread's stack while threads run, so a stack
grown into the one below it ends the program as main's grown past `$0200` does.

### A program's memory

A program's banks, as it sees them:

| Banks | What |
|---|---|
| `$00` | Its bank 0: the stack, the direct page and the canaries (above) |
| `$01` up | Its code and data, put there by the kernel from its executable |
| From `$20`, or the bank after its code and data, to `$FA` | Its heap, mapped as it asks for it |
| `$FB`–`$FE` | The maths tables, when it is built with them |
| `$FF` | The heap block, at `$FF0300`, and the program's command line, at `$FF0400` ([`SKernalCommandLine`]) |

The heap block ([`SKernalHeapInfo`] in `HCP65User.h`) says where the heap is: the end of what was
mapped before the program started (its `UserHeapSize`); the `HEAP` marker; and the heap's first
byte and the byte past its last.  Libc65's [`malloc`] reads it and maps and unmaps the heap's banks
itself ([Memory Management](memory.md#heap)), so a program rarely calls these:

| Call | What it does |
|---|---|
| `KernalMapBanks(bank, count)` | Gives the program `count` banks of the heap from the one at `bank` (the address of its first byte), all or none.  Banks it already has are left as they are. |
| `KernalUnmapBanks(bank, count)` | Takes back those of the `count` banks from `bank` that the program has. |
| `KernalMemoryInfo(&info)` | Main memory's banks ([`SKernalMemoryInfo`]): all of them; those programs can have; those no program has; the [low banks](memory.md#low-banks) and those of them free; and the kernel's own heap's size and use. |

[`KERNAL_RESULT_BAD_ADDRESS`] is a bank that isn't the heap's.  [`KERNAL_RESULT_NO_MEMORY`] is a
mapping that would take main memory's last free bank: the kernel keeps one for its own heap, which
takes banks from the top of main memory as processes take them from the bottom.  A bank isn't
cleared before a program has it.  Every bank a program has goes back when it ends.

On the emulator at the board's 20MHz a call to map one bank takes about 3,500 processor cycles from
the `COP` to the program running again, and one to unmap it about the same.  Each bank more in the
same call adds about 800 cycles to a mapping and 150 to an unmapping.
