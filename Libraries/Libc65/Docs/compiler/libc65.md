# Libc65

Libc65 (`HCP65/Libraries/Libc65`) is the C library both processors' programs use: the standard
headers and their functions; soft float and the maths library; and the W65C816's runtime routines.
Most of it is C++ compiled with the program; the parts where speed matters are hand written
assembly for each processor, with the C++ kept as the reference.

The compiler gives Libc65 to the preprocessor as a system include directory, and a build links its
units as a library, so a program only gets the functions it uses.  `stdlib.cpp` uses BaseLib's
`TrueMallocator.h`, so `CommonLibraries/Libraries` must be an include directory too.

How the compiler's code calls the runtime routines (soft float, the W65C816's multiplies, divides
and shifts, and the memory and string functions), and where their arguments and results are, is on
[Runtime Routines](reference/runtime.md).

## Headers

<!-- tests TestLibc65StdioLargeReadWrite -->

| Header | Has |
|---|---|
| `stdint.h`, `inttypes.h`, `stddef.h`, `limits.h`, `stdbool.h` | The types and limits for each processor.  The fixed width types are `int` where `int` is that wide ([`int16_t`] on the W65C816, [`int32_t`] on the 65C64; [`int32_t`] is `long` on the W65C816); [`size_t`] is `unsigned int` (16 bits on the W65C816, [`SIZE_MAX`] 65535) and [`ptrdiff_t`] a pointer wide (`int` on the 65C64, `long` on the W65C816). |
| `float.h` | The limits of `float` (IEEE single) and `double` (IEEE double); `long double` is `double`.  [`FLT_ROUNDS`] is 1 (to nearest) and [`FLT_EVAL_METHOD`] 0 (each operation in its own type). |
| `iso646.h` | Nothing: `and`, `or`, `not` and the rest are C++ keywords. |
| `stdalign.h` | [`__alignas_is_defined`]; `alignas` and `alignof` are C++ keywords. |
| `stdarg.h` | [`va_list`] and [`va_arg`], walking up the stack from the last named parameter. |
| `string.h`, `memory.h` | The string and memory functions.  On the W65C816 they take 16 bit counts ([`size_t`]), and [`memcpy32`], [`memmove32`], [`memset32`], [`memcmp32`], [`memchr32`] and [`strlen32`] take 32 bit ones. |
| `stdlib.h`, `malloc.h` | [`malloc`] and [`free`], conversions ([`strtol`], [`strtod`] ...), [`rand`], [`qsort`], [`atexit`], [`exit`].  On the W65C816 [`malloc32`], [`calloc32`] and [`realloc32`] take 32 bit sizes. |
| `stdio.h` | The [`printf`] family, [`stdin`] ([`getchar`], [`fgets`], [`fgetc`] and [`fread`] read the [console's input](../65c64/emulator.md#memory-and-devices); [`EOF`] when it ends), [`stdout`] and [`stderr`], and files.  [`fread`] and [`fwrite`] read and write size times count bytes though that is more than a [`size_t`] holds; on the W65C816 [`fread32`] and [`fwrite32`] take a size or a count of more than 65535 (into or from a [`malloc32`] block; `#!case TestLibc65StdioLargeReadWrite`). |
| `math.h` | The maths library (below). |
| `ctype.h` | The classifications, [`tolower`] and [`toupper`]. |
| `time.h` | [`time`], the calendar and [`clock`] ([Time](#time)). |
| `signal.h`, `errno.h`, `assert.h` | [`signal`] and [`raise`]; [`errno`] and its codes; [`assert`]. |
| `new` | `operator new` and `delete`, and placement `new`. |
| `libc65lock.h` | The locks Libc65 holds in a program with [threads](#threads). |
| `host.h` | Files by handle and path: the host computer's file system from a program running on an emulator, or the SD card's under the HCP65 kernal. |

Its C++ headers are the language support library's, from `<cstddef>`, `<limits>` and `<new>` to
`<exception>`, `<typeinfo>`, `<type_traits>` and `<atomic>`, and `<utility>`'s `std::move`,
`std::forward`, `std::declval` and `std::swap`: [Language Support Library](reference/library.md)
says what each has.  There is no other C++ standard library.

## Strings and characters

<!-- tests TestLibc65StringFunctions TestLibc65String32 TestCPP816AssemblyLargeCounts TestLibc65CtypeAll -->

The string functions are C's (`#!case TestLibc65StringFunctions`):

- The comparisons compare bytes as `unsigned char`.
- [`memset`] and [`memchr`] take their value as an `unsigned char`.
- [`strncpy`] pads with zeros to its count, and doesn't end a string it fills.
- [`strncat`] always ends one.

On the W65C816 the 32 suffixed functions work on blocks of 64KB and more, across banks, and
[`calloc32`] and [`realloc32`] keep up with them (`#!case TestLibc65String32`).

A program that includes BaseLib's [`BaseLib/PrimitiveTypes.h`] on the W65C816 has overloads of
[`memcpy`], [`memmove`], [`memset`], [`memcmp`], [`memchr`], [`malloc`], [`calloc`], [`realloc`],
[`fread`] and [`fwrite`] that choose by the count's type.  A count wider than a [`size_t`] (a `long`,
a `long long`) calls the 32 suffixed function, and one no wider calls the plain one
(`#!case TestCPP816AssemblyLargeCounts`).

`ctype.h`'s classifications, [`tolower`] and [`toupper`] are the C locale's for [`EOF`] and every
`unsigned char`: a byte above `$7F` is in none of the classes and isn't changed
(`#!case TestLibc65CtypeAll`).

## Conversions, sorting and random numbers

<!-- tests TestLibc65StdlibStrtol TestLibc65StdlibStrtoul TestLibc65StdlibStrtolRange TestLibc65StdlibGetenv
TestLibc65StdlibRand TestLibc65StdlibQsort TestLibc65StdlibQsortInsertion -->

[`strtol`] and [`strtoul`] skip white space, take a sign, and take `0x` or `0X` in base 16; in base
0 the prefix chooses (`0` octal, `0x` hexadecimal).  The end is after the last digit used (after the
`0` of a `0x` with no digit after it), or the string's start when there is none.  A value out of
range is [`LONG_MAX`] or [`LONG_MIN`] ([`ULONG_MAX`] for [`strtoul`]), and [`strtoul`] negates a negative
number as an `unsigned long`, so `-1` is [`ULONG_MAX`] (`#!case TestLibc65StdlibStrtol`,
`#!case TestLibc65StdlibStrtoul`).  A value out of range sets [`errno`] to [`ERANGE`], from
[`strtol`], [`strtoul`], [`strtoll`] and [`strtoull`] alike; one in range leaves it as it was
(`#!case TestLibc65StdlibStrtolRange`).  [`atoi`] and [`atol`] convert in base 10 the same way
(`#!case TestLibc65StdlibAllocation`).

There is no environment: [`getenv`] gives NULL for every name (`#!case TestLibc65StdlibGetenv`).

[`rand`] is the C standard's example generator, with 32 bits of state on both processors; its seed
is 1 until [`srand`] sets another, and [`RAND_MAX`] is 32767 (`#!case TestLibc65StdlibRand`).
[`qsort`] sorts elements of any size by the comparison it is given, and leaves an array of none or
one as it is (`#!case TestLibc65StdlibQsort`).  It is an insertion sort, swapping neighbours: it
needs no memory but the array, and is stable (elements that compare equal keep their order), but
its time grows as the square of the count.  A reversed array of 10 is 45 comparisons, a sorted one
9 (`#!case TestLibc65StdlibQsortInsertion`).

## Signals

<!-- tests TestLibc65StdlibSignal TestLibc65StdlibSignalNumbers -->

[`signal`] sets a signal's handler (signals 1 to 15) and returns the one before.  [`raise`] calls
the handler once, setting it back to [`SIG_DFL`] first; it does nothing for [`SIG_IGN`], and a signal
left at [`SIG_DFL`] stops the program with [`EXIT_FAILURE`], as [`abort`] does.  A signal number out of
range (0, a negative number, or 16 and up) gives [`SIG_ERR`] from [`signal`] and -1 from [`raise`]
(`#!case TestLibc65StdlibSignalNumbers`).  [`errno`] is a global, 0 when the program starts
(`#!case TestLibc65StdlibSignal`).

## What it is written in

<!-- tests TestCPP816AssemblyStringEntries TestCPP816AssemblyMemcpySizes
TestCPP816AssemblyLargeBitFinders TestLibc65StringFills TestLibc65StringBanks TestLibc65String16 TestLibc65StringStrstrLong
TestLibc65StringRandomCases -->

| Unit | Written in |
|---|---|
| `string.cpp` | C++.  On the W65C816, `stringW65C816_16.asm` ([`memcpy`], [`memmove`], [`memset`], [`memcmp`], [`strlen`], with 16 bit counts) and `stringW65C816.asm` (the 32 suffixed ones and the other string functions; [`memchr`], [`strncpy`], [`strncat`] and [`strncmp`] are 16 bit entries into their 32 bit bodies) replace all but [`strstr`]; the moves use `mvn` and `mvp`.  On the 65C64, `string65C64.asm` replaces the same functions, using its block and vector instructions. |
| `softfloat.cpp` | C++, the bit exact reference.  `softfloatW65C816.asm` and `softfloat65C64.asm` replace it on each processor, so the C++ compiles to nothing there. |
| `stdlib.cpp`, `stdio.cpp`, `math.cpp`, `ctype.cpp`, `time.cpp`, `new.cpp`, `signal.cpp`, `host.cpp` | C++. |
| `IRW65C816Runtime-*.asm` | The W65C816's multiply, divide, shift and BCD routines (see [W65C816 Runtime](../hcp65/runtime/w65c816.md)). |
| `MathTables/` | Garth Wilson's maths tables; the W65C816's multiplies use `MULT`. |

The W65C816's string assembly has a register entry for each function, named by the compiler's rule
for its declaration (see [Runtime Routines](reference/runtime.md#memory-and-string-functions)), and
a stack entry for a call through a pointer (`#!case TestCPP816AssemblyStringEntries`).  On the
W65C816:

- [`memcpy`] copies any size between any addresses, through either entry
  (`#!case TestCPP816AssemblyMemcpySizes`).
- [`memset`] fills any length at any alignment, leaving the bytes round it alone
  (`#!case TestLibc65StringFills`).
- The block moves stop at a bank's end and go on in the next, so [`memcpy`], [`memmove`] and
  [`memset`] work across 64KB boundaries, [`memmove`] overlapping either way
  (`#!case TestLibc65StringBanks`, `#!case TestLibc65String16`).
- [`strlen`] counts at most 65535 characters: a longer string's length is 65535, and [`strlen32`]
  gives all of it (`#!case TestLibc65String16`).

`stringW65C816.asm` also has BaseLib's [`MemSwp32`], [`FindFirstSetBitLarge`], [`FindFirstClearBitLarge`],
[`FindLastSetBitLarge`] and [`FindLastClearBitLarge`] (`#!case TestCPP816AssemblyLargeBitFinders`),
and `stringW65C816_16.asm` has BaseLib's [`MemSwp`] and the bit finders with 16 bit counts ([`FindFirstSetBit`],
[`FindFirstClearBit`], [`FindLastSetBit`] and [`FindLastClearBit`]).

[`strstr`] is the C++ on both processors, built on the other functions.  On the W65C816 it uses
[`strlen32`], [`memchr32`] and [`memcmp32`], so it searches all of a string of more than 65535
characters (`#!case TestLibc65StringStrstrLong`).  Each processor's assembly gives the host C
library's results on random cases of every length, alignment and overlap; on empty strings; and on
bytes above `$7F` (`#!case TestLibc65StringRandomCases`).

## Memory

<!-- tests TestLibc65StdlibAllocation TestLibc65StdlibAllocationOverflow
TestLibc65StdlibFragmentation TestLibc65StdlibBanks TestLibc65StdlibAllocationAligned -->

[`malloc`] and [`free`] are BaseLib's [`CTrueMallocator`], a two level segregated fit allocator: they take the same time
however many blocks there are, and a freed block is joined to the free blocks either side.  On the emulators the heap is
`0008:0000` to `000F:FFFF`, or above the program from `0020:0000` when there is more than 2MB of memory, or from
`0100:0000`, past the devices' page, when there is more than 16MB.

A block from [`malloc`] is aligned to 8 bytes, whatever its size (`#!case TestLibc65StdlibAllocationAligned`).
[`calloc`] clears its block, [`realloc`] keeps what fits, `realloc(NULL, n)` is `malloc(n)` and `free(NULL)` does
nothing (`#!case TestLibc65StdlibAllocation`).  A size that doesn't fit a [`size_t`] once it is rounded up and given its
header, or a count times a size that doesn't, gets NULL rather than a small block; on the W65C816 [`calloc`]'s count
times size must fit 16 bits (`#!case TestLibc65StdlibAllocationOverflow`).  A block freed and allocated again a little
bigger each time, or the same size 2000 times, never runs the 512KB heap out (`#!case TestLibc65StdlibFragmentation`).

On the W65C816 the heap is by banks (BaseLib's [`CBankMallocator`]): each 64KB bank is a region of
its own, so no block crosses a bank.

- Small blocks come from the banks at the bottom of the heap, each block within a bank, filling the
  banks from the bottom up.  A bank goes back when its last block is freed, but one empty bank is
  kept for what comes next.
- What doesn't fit a bank (from [`malloc32`], or [`malloc`]'s largest sizes) takes whole adjacent
  banks from the top, rounded up to 64KB.  [`malloc`] of 65535 bytes has a bank of its own.  Once
  the small blocks are freed, one block can have all of the heap's banks, the spare bank among them.
- [`free`] and [`realloc`] take either kind.  [`realloc32`] moves a small block to whole banks, and
  keeps a large one where it is while it grows within its banks; [`realloc`] to a small size moves
  it back into a bank (`#!case TestLibc65StdlibBanks`).

A program the HCP65 kernal runs has its heap from `0020:0000`, or from the bank after the program if
it is bigger, up to `00FA:FFFF`, below the maths tables' banks at `00FB:0000`.  The kernal maps a
bank of it into the program when [`malloc`] first needs it, and takes it back when it empties, so a
program has only the memory it is using, up to all that is free; [`malloc`] returns NULL when main
memory runs out.  Only taking or giving back a bank calls the kernal: the other allocations are as
fast as anywhere else.  The `UserHeapSize` symbol is how much of the heap is mapped before the program
starts, if it wants it there from the start.

A program for an HCP65 Coprocessor Board's W65C816 (a [coprocessor program](linker.md#coprocessor))
has no kernal: its heap is all of its memory from the end of the program to `000E:FFFF`, there from the
start (HCP65/Coprocessor's start up gives it to [`malloc`]), and `000F:0000` up is left out of it.

## Input and output

<!-- tests TestLibc65StdioConsoleInput TestLibc65StdioSetvbuf TestLibc65StdioSscanf -->

[`stdout`] and [`stderr`] go to the console device.  Under the HCP65 kernal (the W65C816; Libc65 knows
it by the kernal's heap block) they go to the kernal's console instead, its standard output, a line at
a time: one kernal call a line, when it ends, when 128 bytes are waiting, at [`fflush`] and when the
program ends; [`stdin`] reads the kernal's standard input, waiting for what is typed.

The console is the one interactive device ([intro.execution] p8 leaves what one is to the
implementation): a prompt written to it is out before the program waits for input.  On an emulator
each byte written to it is out at once, and under the kernal the line waiting is written before
[`stdin`] is read.

On an emulator [`stdin`] reads the console's input.  [`fgets`] stops after a newline, which it
keeps, at its size less one, or at the input's end; then [`feof`] is set and [`getchar`] gives [`EOF`]
and [`fgets`] NULL, as the first read does when there is no input
(`#!case TestLibc65StdioConsoleInput`).

[`sscanf`] and [`vsscanf`] read a string: the conversions `d`, `i`, `u`, `o`, `x`, `c`, `s`, `[`, `n` and `%`, and
`e`, `f` and `g` through [`strtod`], each with `*`, a width and the lengths `hh`, `h`, `l`, `ll`, `j`, `z`, `t` and
`L`.  There is no `p` and no wide character, and no `scanf` or `fscanf`: a program reads a line with [`fgets`] and
scans it.  

A `0x` with no digit after it is read as 0, and the `x` is used up, as glibc's [`sscanf`] does; [`strtol`] leaves the
`x`.  An `e` with no digit after it, and its sign, are used up too, and the number is what came before them; [`strtod`]
leaves the `e`.  A `c` with a width takes what there is when the string ends first, as glibc does.  The result is the
count of values stored, or [`EOF`] when the string ends before the first conversion (`#!case TestLibc65StdioSscanf`).

`host.h`'s files (BaseLib's on the 65s) are the host's, through the host file device: a program running
on an emulator reads and writes files on the computer running it.  Under the HCP65 kernal they are the
SD card's, through the kernal's [file calls](../hcp65/kernel-calls.md#open-files) and its system calls
for deleting, making and listing.

A position is 64 bits on an emulator and 32 under the kernal, where a FAT file ends at 4GB.  There
[`HostSeek`] refuses a position past 4GB or before the start and leaves the file where it was, and
[`HostTruncate`] refuses a size past 4GB.  An offset from where the file is or from its end that is
too long for the kernal's signed 32 bits is made an offset from the start first.

Paths are written with `/`, as BaseLib's on the 65s are, and given to the kernal with its `\`.  A
program's current directory is the folder it was run from (`/TESTBASE` for `\TESTBASE\TESTBASE.EXE`),
which a relative path starts from; `.` and `..` are resolved before the kernal sees the path.

- [`HostRemoveDir`] removes a directory with what it holds, a file and a directory at a time.  It
  doesn't remove the program's own folder, one it is in or the card's root, as the host device won't
  either.
- [`HostMakeDir`] makes one directory, not its parents.
- [`HostDelete`] of a file that isn't there succeeds, and so does [`HostRemoveDir`] of a directory
  that isn't, as BaseLib's [`CFileUtil::Delete`] and [`CFileUtil::RemoveDir`] do on the host.

Under the HCP65 kernal a file [`fopen`] opened is written 512 bytes at a time.  What [`fwrite`], [`fputc`] and
[`fprintf`] give it waits in a buffer, which is written to the file when it is full, before the file is read, sought,
told, flushed or closed, and when the program ends.  Without the buffer each [`fputc`] would be a kernal call of its
own.

[`setvbuf`], before the file is written to, sets another size, a buffer of the caller's, line
buffering (written at each newline too) or none ([`_IONBF`]); [`setbuf`] is [`setvbuf`] with
[`BUFSIZ`].  They are refused for the console, which writes a line at a time, and for a mode that
isn't one of the three.  `host.h`'s calls aren't buffered, nor is a file on an emulator, where
[`setvbuf`] only checks its mode (`#!case TestLibc65StdioSetvbuf`).

[`printf`] is not correctly rounded past about 15 significant digits for floating point, and
[`strtod`] is within an ulp or so.

## Ending a program

[`exit`] runs what returning from `main` runs, then [`_Exit`], which stops with the status in A.  That is the
`thread_local` objects' destructors, the [`atexit`] functions (at most 32) and the other objects' destructors, in the
reverse of the order they were registered or made.  [`abort`] is `_Exit(EXIT_FAILURE)`.  [Start-up and
Exit](reference/startup.md#ending-the-program) has the whole of it.

## Time

<!-- tests TestLibc65TimeGmtime TestLibc65TimeMktimeNormalise TestLibc65TimeOutOfRange TestLibc65TimeClockRegisters
TestLibc65TimeStrftime TestLibc65TimeStrftimeEdges -->

In a program under the HCP65 kernal [`time`] is the mainboard's real time clock's, UTC, and [`localtime`] adds the
kernal's zone and [`mktime`] takes it away ([Kernel Calls](../hcp65/kernel-calls.md#time)).  Elsewhere (a bare
machine, the simulator, a coprocessor) [`time`] is 0 and the zone is 0.

The kernal moves only the clock's BCD registers.  `time.cpp` converts them and checks that they are a date, in the
program, where there is room (in [`__TimeKernalGet`] and [`__TimeKernalSet`], which HCP65/User's [`KernalGetTime`] and
[`KernalSetTime`] are).  If they aren't a date, or there is no clock, the time is 1980-01-01.

The registers hold a date from 2000-01-01 to 2199-12-31 23:59:59, with a day the month has (2100 has no 29th of
February).  Setting the clock to anything else is refused before the kernal is asked
(`#!case TestLibc65TimeClockRegisters`).  [`time`] and [`localtime`] are weak: the kernal has its own, which don't ask
it.

[`clock`] is the kernal's timer's ticks (256 a second, [`KernalGetTicks`]) in milliseconds, and -1 where there is no
kernal.  BaseLib's [`GetDebugTickCount`] and [`GetDebugMicroseconds`] are made from the same ticks
([`__TimeKernalTicks`]), and are 0 with no kernal.

[`gmtime`], [`localtime`] and [`mktime`] work in integers only:

- A [`time_t`] is a `long long`, 64 bits, so dates go on past 2038.  [`gmtime`] and [`localtime`] give the same fields
  for every time from year 1 to 9999, 2100 not a leap year, and [`mktime`] gives the time back
  (`#!case TestLibc65TimeGmtime`).
- [`gmtime`] makes one 64 bit divide, by the seconds in a day, and works in 32 bits from there.
- [`gmtime`] gives NULL for a time more than 11,000,000 days (about 30,000 years) either side of 1970, whose year
  wouldn't fit the W65C816's 16 bit `int`, and [`mktime`] gives -1 for one (`#!case TestLibc65TimeOutOfRange`).
- [`mktime`] brings fields outside their ranges into them and sets `tm_wday` and `tm_yday`
  (`#!case TestLibc65TimeMktimeNormalise`).

[`strftime`] has every conversion of C's, in the "C" locale: `%c` is `Thu Jan  1 00:00:00 1970`, `%x` `01/01/70`, and
`%E` and `%O` change nothing (`#!case TestLibc65TimeStrftime`).  `%z` is the kernal's zone, `+0200`, and `%Z` is
nothing, as the zone has no name.  A text that doesn't fit gives 0 (`#!case TestLibc65TimeStrftimeEdges`).
[`difftime`] is the seconds between two times, a `double`.

## Floating point

<!-- tests TestLibc65SoftFloatArithmetic TestLibc65SoftFloatConversions TestLibc65SoftFloatDouble
TestLibc65SoftFloatOperators -->

Neither processor has floating point instructions.  The compiler turns `float` and `double`
arithmetic, comparisons and conversions into calls of the soft float routines:

```text
SoftFloatAdd  SoftFloatSubtract  SoftFloatMultiply  SoftFloatDivide	(and SoftDouble...)
SoftFloatCompare			-1, 0, 1, or 2 when a NaN is involved
SoftFloatFromInt  ...Unsigned  ...LongLong  ...UnsignedLongLong
SoftFloatToInt    ...Unsigned  ...LongLong  ...UnsignedLongLong	(towards zero)
SoftFloatToDouble  SoftDoubleToFloat  SoftFloatSqrt  SoftDoubleSqrt
```

Where each routine's operands and result are is on
[Runtime Routines](reference/runtime.md#floating-point).

- Rounding is to nearest, ties to even, with subnormals, infinities and NaNs.
- NaNs behave as SSE's (and so MSVC's) do: an invalid operation gives the default NaN
  (`0xFFC00000` for a float), a NaN operand comes back quietened, and converting a NaN or an out of
  range value to an integer gives the most negative integer.
- Negation and tests against zero are written in line.
- Constant expressions are worked out by the compiler as the processor would, each float result
  rounded to float.

So `-7.9f` converts to -7, the `long` 16777217 to the `float` 16777216, `4000000000.0f` to an
`unsigned long` exactly, and a `double` too large for a `float` to infinity, whose difference from
itself is a NaN equal to nothing (`#!case TestLibc65SoftFloatOperators`).

`softfloat.cpp` was checked bit for bit against SSE on millions of values, and each processor's
assembly against `softfloat.cpp`.  TestLibc65 checks every routine of each processor's assembly
against `softfloat.cpp` compiled on the host, bit for bit: every pair of special values (zeros,
infinities, quiet and signalling NaNs, subnormals, the limits and values round the integer limits),
and 3000 random operands a routine (`#!case TestLibc65SoftFloatArithmetic`,
`#!case TestLibc65SoftFloatConversions`, `#!case TestLibc65SoftFloatDouble`).

How fast each processor's assembly is, is in [Libc65's design](design/libc65.md#soft-float-on-the-65c64).  On the
W65C816 the compiler calls `softfloatW65C816.asm`'s *frame operand* entries: the operands stay in the caller's frame and
their places are passed in X and Y, so nothing is pushed or removed.

## Maths library

<!-- tests TestLibc65SoftFloatMath TestLibc65SoftFloatMathFloatForms TestLibc65SoftFloatMathMinMax TestLibc65SoftFloatMathClassify -->

`math.h` has [`fabs`], [`sqrt`], [`trunc`], [`floor`], [`ceil`], [`round`], [`fmod`], [`ldexp`], [`frexp`] and [`modf`]
(exact), and [`exp`], [`log`], [`log10`], [`pow`], [`sin`], [`cos`], [`tan`], [`atan`], [`asin`], [`acos`] and
[`atan2`], each with its `f` form but [`log10`].  The `l` forms are those of [`fabs`], [`sqrt`], [`floor`], [`ceil`],
[`trunc`], [`round`], [`fmod`], [`pow`], [`log`], [`log10`], [`exp`], [`fmin`] and [`fmax`].  It also has [`hypot`],
[`lround`] and [`llround`] with their `f` forms, and the macros [`HUGE_VAL`], [`HUGE_VALF`], [`INFINITY`], [`NAN`] and
[`M_PI`].

The methods are fdlibm's, improved: tables and double-double
arithmetic to 106 bits, and Payne-Hanek reduction for large trigonometric arguments.

Checked against glibc's `long double` functions on a million arguments each, every function is
within 1 ulp, and correctly rounded for all but 0.02% to 3.5% of arguments ([`sin`], [`cos`] and
[`tan`] are the 3% to 3.5%).  The constants were worked out exactly with Python integers and
fractions, not copied.

On the W65C816 the exact functions, with their `f` and `l` forms, are `softfloatW65C816.asm`'s.  On both processors they
give `math.cpp`'s results bit for bit, and a `float` one ([`floorf`], [`fmodf`] ...) is its `double` function's result
rounded to `float` (`#!case TestLibc65SoftFloatMath`).  [`ldexpf`], [`frexpf`] and [`modff`] are C++ on both processors,
over the `double` functions: each is exact in `double`, so the one rounding is to `float`, as the host's are, bit for
bit (`#!case TestLibc65SoftFloatMathFloatForms`).  [`ldexp`], [`frexp`] and [`modf`] have no `l` forms.

[`fmin`] and [`fmax`], with their `f` and `l` forms, give the lesser and the greater of two numbers: the other
argument when one is a NaN, and of the two zeros the negative one is the lesser
(`#!case TestLibc65SoftFloatMathMinMax`).

[`isnan`], [`isinf`] and [`isfinite`] take a `float` or a `double` on both processors
(`#!case TestLibc65SoftFloatMathClassify`).

## Coprocessor programs

A coprocessor program may use the compiler's runtime; [`string.h`](#headers); [`math.h`](#maths-library); and
[`malloc`], [`free`] and the rest of the heap.

Its multiplies and its `float` and `double` read the maths tables as a program's do.  A program that uses them is built
with them and lists HCP65/Coprocessor's `CoprocMathTables.asm`, which gives them the same addresses.  The Coprocessor
Board's driver copies the tables into the coprocessor's memory when it loads the program (a coprocessor's 1MB repeats,
so `$FB0000` is its `$0B:0000`).  Its code, data and heap then end below them.

It can't use [`stdio.h`](#input-and-output), `host.h` or anything else that calls the kernal.  It is built with
`__HCP65_COPROCESSOR__` defined in every unit and without Libc65's kernal calls, so a program that calls
[`printf`] doesn't link, and the link names the unit that wanted the kernal (`stdio.cpp: Undefined symbol
'___StdioDeviceCall.ax'`, and its file calls' `___HostFileCall.ax`).

There, a failed [`assert`] aborts (unless `NDEBUG` is defined), which fails the job the host gave it; elsewhere
[`assert`] does nothing yet.

## Reentrancy

<!-- tests TestLibc65ReentrantInterrupts -->

A function may be reentered, called by an interrupt handler while the program is in it, if it
keeps nothing in memory of its own between calls and doesn't change its own code.  C++14 leaves
which library functions may be to the implementation ([reentrancy]).  In Libc65 these may:

| Header | Reentrant |
|---|---|
| `string.h`, `memory.h` | Every function.  On the W65C816 [`memcpy`], [`memmove`] and [`memset`] run their `mvn` and `mvp` from the stack, not from code they change. |
| `ctype.h`, `math.h` | Every function. |
| `stdlib.h` | [`abs`], [`div`] and their `long` and `long long` forms; [`qsort`] and [`bsearch`] when the compare function is; [`strtol`], [`strtod`], [`atoi`] and the other conversions, but for [`errno`], which they set when a number is out of range. |
| `stdio.h` | [`sprintf`], [`snprintf`], [`vsprintf`] and [`vsnprintf`]; [`sscanf`] and [`vsscanf`], but for [`errno`], which a floating conversion out of range sets. |
| `<atomic>` | Every operation. |
| The runtime | The soft float routines and the compiler's runtime routines, so `float` and `double` arithmetic and, on the W65C816, multiplying, dividing, shifting and copying objects (`#!text R816_CopyBytes`, not [`memcpy`]). |

These aren't: [`malloc`], [`free`], [`calloc`], [`realloc`] and their 32 forms, so `new` and
`delete` too; [`rand`] and [`srand`]; [`atexit`], [`exit`] and the other ways of ending a
program; every function of a [`FILE`], so [`printf`] and the console's, and `host.h`'s; [`gmtime`],
[`localtime`] and [`mktime`], which share one `struct tm`; [`signal`] and [`raise`]; and throwing
and catching an exception.  A program may call them from a handler only when it knows the code
the handler interrupts isn't in any of them.

A handler written in assembly calls a reentrant function as [Calling
Conventions](reference/calling.md#interrupts) says, saving what a call may change.  On the
W65C816 the runtime routines work in their caller's direct page, so a handler that calls one
itself, not through a C++ function, first points D at a frame of its own.

The test's handlers run a C++ function that calls many of them and checks each answer: [`sprintf`],
[`strtol`], [`strlen`], [`strchr`], [`strcpy`], [`memcmp`], [`memcpy`], [`memmove`], [`memset`],
[`toupper`], [`div`], [`abs`], [`qsort`], `float` and `double` arithmetic, `long` multiplying and
dividing, and a 90 byte object's copy.  Meanwhile the program calls them all again and again and
checks its own answers.  The interrupt line is raised again a few instructions after each handler
returns, over a thousand times, and neither is ever wrong on either processor
(`#!case TestLibc65ReentrantInterrupts`).

## Threads

A program the HCP65 kernal runs can start threads ([`KernalStartThread`]).  Built with the threads
define, `__HCP65_THREADS__` ([Building Programs](building.md#projects-hcp65-settings) says how
a program asks for it), Libc65 is safe to call from all of them at once:

- [`errno`] and the exceptions' own state (what is in flight and what is being handled, so
  [`std::uncaught_exception`]) are each thread's, `thread_local`.  A thread's exception is caught by
  its own handlers while others are thrown and caught.
- [`malloc`], [`free`], [`calloc`] and [`realloc`] (so `new` and `delete`), the exceptions'
  pool and an `exception_ptr`'s count, every function of a [`FILE`] and the console's, `host.h`'s
  paths, and [`atexit`] each hold a lock around what the threads share.  A [`printf`] or
  [`fputs`] holds its file's lock throughout, so its text isn't mixed with another thread's.
  Reading the console ([`stdin`]) has a lock of its own: a thread waiting for what is typed doesn't
  stop the others writing.
- The program's exit list is pushed with interrupts held off, by [`atexit`] and by the compiled code
  for a static local with a destructor ([Objects at Run Time](reference/objects.md#static-local-guards)).

A lock (`libc65lock.h`) is a word taken with interrupts held off, which the kernal doesn't switch
threads in; a thread finding it held by another sleeps on it with the kernal's wait on an address,
and the thread holding it may take it again, as stdio's functions call each other.  It costs a
call and a few instructions when no other thread holds it.  Without the define the locks are
nothing and the state is the program's, so the kernal, Boot, the coprocessors' programs and
programs without threads are as they were.  [`rand`], [`gmtime`] and [`localtime`] are still the
program's: they aren't locked.

## Testing

`HCP65/Tests/TestLibc65` compiles Libc65's tests for each processor and runs them on the emulators:
the string, `ctype.h`, conversion, allocation, input and output, signal, time, soft float and exact
maths functions, against the C standard's answers or the same calls natively, and the headers' sizes
and limits, `stdarg.h`, the exceptions' runtime routines, the freestanding headers and reentrancy
under interrupts.  TestCppCompiler65Lib checks the W65C816 string assembly's entries.
