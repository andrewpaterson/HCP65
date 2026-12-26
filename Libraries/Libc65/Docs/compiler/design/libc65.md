# Libc65 Design

Libc65's soft float and string routines are hand written assembly, with the C++ kept as the reference.  Its maths tables
are loaded from the HCP65's SD card, so its runtime comes in one version that reads them and one that doesn't.  Its heap
is BaseLib's allocator.  Why each is built so, what was measured on the way, and what was tried and dropped, is for
whoever changes them.

[Libc65](../libc65.md) says what the C library has and [W65C816 Runtime](../../hcp65/runtime/w65c816.md) what the
compiler's runtime routines do.  The compiler's side is in [W65C816 Back End Design](w65c816.md) (the runtime's calling
conventions, `int` and [`size_t`] widths), [65C64 Back End Design](65c64.md) and [IR and Optimiser Design](ir.md).  The
allocators themselves are BaseLib's ([Memory](../../libraries/baselib/memory.md)).

## C++ for reference, assembly for speed

Every unit that is hand written in assembly keeps its C++ as the reference: the C++ compiles natively, and the tests
run the same cases through the assembly on the emulators and through the C++ on the host and compare the results bit
for bit.  The C++ compiles to nothing where the assembly replaces it:

| C++ | Left out when | Replaced by |
|---|---|---|
| [`softfloat.cpp`] | `__65C64__`, or `__W65C816_ASSEMBLY__` | [`softfloat65C64.asm`], [`softfloatW65C816.asm`] |
| [`string.cpp`] (all but [`strstr`]) | `__65C64__` or `__W65C816__` | [`string65C64.asm`], [`stringW65C816.asm`] and [`stringW65C816_16.asm`] |
| [`math.cpp`]'s bit functions ([`floor`], [`fmod`] ...) | `__W65C816_ASSEMBLY__` | [`softfloatW65C816.asm`] |
| BaseLib's FAT units' reading (`FatVolume.cpp` and `FatFile.cpp` function by function) | `__W65C816_ASSEMBLY__` | [`BaseLib/FatVolumeW65C816.asm`] and its neighbours ([FAT File System](../../libraries/baselib/fat.md#w65c816s-assembly)); the write path stays C++ |

On the W65C816 a unit's assembly is the file beside it named `XW65C816.asm`, which [`CCPP65Builder::AddAssemblyUnit`]
adds next to `X.cpp`; the target then defines `__W65C816_ASSEMBLY__`.  [`CCPPCompileOptions::SetAssemblyUnits`] false
builds the C++ instead (`TEST_PROJECT65_CPP=1` in TestBaseLib65), so the C++ can be measured and checked on the target
too.  [`strstr`] stays C++ on both processors, written on [`memchr`] and [`memcmp`] so it runs at their speed.

The W65C816's Libc65 units are listed by the target ([`CCPPTargetW65C816::GetLibc65Units`]), its runtime units by
[`CCPPTargetW65C816::GetRuntimeUnits`] and its tables by [`CCPPTargetW65C816::GetMathTableUnits`].  The 65C64's are
listed by [`CCPPTarget65C64::GetLibc65Units`]: the same units with its own `string65C64.asm`, `softfloat65C64.asm` and
`atomic65C64.asm`, and no runtime or table units, as each unit writes the signed divides it calls.  Its heap is
BaseLib's [`CTrueMallocator`], so a 65C64 program that allocates links BaseLib, as a W65C816 one does for
[`CBankMallocator`].  TestLibc65 still names the units each of its tests links.  Every unit is linked as a library and
every routine is in a section of its own, so a program carries only what it calls.  On the 65C64 no routine jumps or
branches into another section: a lazily loaded section is only ever entered by a call, with the registers 32 bits wide.

## Soft float on the 65C64

The soft float is IEEE 754 singles and doubles in 65C64 assembly, written for speed, with the C++ kept as the
reference.  [`softfloat65C64.asm`] has every `SoftFloat` and `SoftDouble` function, bit exact with
[`softfloat.cpp`], and works with whole significands in the 64 bit registers:

- A float product is one `mul` (24 bit significands make 48 bits) and a quotient one `#!text div`.  A sum is exact: the
  smaller significand is shifted only out of the larger's spare low bits, and a sticky bit keeps what goes.
- A double product is four 32 bit `mul`s (the top 64 bits of the 106 bit product, and whether the rest is 0).  A
  double quotient is one `#!text div` with the dividend's top half in B: a B that isn't 0 when `#!text div` starts is
  defined as the top of the dividend, below A; the divide went from 206 to 105 cycles.
- A square root starts from a seed table (`rodata.SoftFloatSqrtTable`) and takes Newton steps by `#!text div`, then a
  multiply to correct the last bit.
- Every routine that rounds shares one section with `RoundPack` (and `DRoundPack` for doubles), so they reach it
  and the special cases with short branches; the hot routines have its usual path in line.  A branch 2 to 8 bytes on
  is one word, further two words taken or not, so rare cases (special values, overflow) are a short branch over a
  `bra` to them.

The result, for normal operands on the simulator, is 19 to 218 cycles a call, 13 to 127 times the compiled C++'s speed
(the table is at the top of [`softfloat65C64.asm`]).

## Soft float on the W65C816

The W65C816's soft float is [`softfloatW65C816.asm`].  With no 32 bit registers it follows [`softfloat.cpp`]'s steps,
its 64 bit integers as four words in the direct page: each operand is unpacked to a sign, a class, the exponent of its
lowest bit and a 64 bit significand, and the two sides are 14 bytes apart so one routine given X works on either.
Against the compiled C++ it took TestSupportLib65 on the W65C816 from 54.2G cycles to 41.0G (TestSound 5.59G to 1.67G,
2026-10-30).

What makes it fast:

- **The frame is on a page.**  Each function points D at locals rounded down to a page, so every direct page access
  is a cycle cheaper, for up to 255 bytes more stack.
- **Multiply by table rows.**  For each byte b of one significand a 24 bit pointer is made to MathMult's row for b
  (`MathMult + b * 512`); the other significand's bytes index it, and the products are added straight into the
  128 bit product.  For two normal 7 byte double significands only the columns that can reach the kept bits are
  multiplied; the low columns are added only when bits 42 to 49 of the product are all 1s, which a carry from below
  could change (the pairs in [`TestLibc65/TestLibc65SoftFloat.cpp`] prove that fallback).
- **Divide a byte at a time.**  Radix 256 long division: each quotient byte is estimated from the remainder's top two
  bytes and the reciprocal of the divisor's top 16 bits from INVERT's upper half (`MathInvertHigh`), as
  `q = t2 + ((t1 + t2 * r1 + 104) >> 8)`.  The estimate is right 80% of the time and otherwise one out, corrected by
  adding or taking the divisor back once; a fuller estimate right 99.86% of the time cost about 85 cycles a step more
  than the corrections it saved.
- **Rounding where the top bit is known.**  `RoundDoubleAt` and `RoundFloat31` (a float's top bit at 31: the kept
  bits are the top 3 bytes, with no shift) are used instead of the general `RoundPack`.
- **Raw fast paths**: compares from the raw bits, float to double and back for normal values, multiplies and divides
  by powers of two, and the integer conversions.
- **The bit functions of `math.h`** ([`fabs`], [`sqrt`], [`trunc`], [`floor`], [`ceil`], [`round`], [`frexp`],
  [`ldexp`], [`modf`], [`fmod`], with their `f` and `l` forms; [`frexp`], [`ldexp`] and [`modf`] have no `l` form, and
  their `f` ones are C++ over the `double` ones) are in the same file on the W65C816, bit exact with [`math.cpp`]'s.

Cycles a call (2026-10-31, TestLibc65's averages, about 350 of each being the test's loop):

| Operation | Before the tables | With them |
|---|---|---|
| Double multiply | 3365 | 2278 |
| Double divide | 5159 | 2998 |
| Double square root | 6218 | 5118 |
| Float multiply | 1520 | 1354 |
| Float divide | 2055 | 1826 |

The compiler calls the frame operand entries (`name.dp`), which take the operands' places in the caller's frame in X
and Y ([W65C816 Back End Design](w65c816.md#runtimes-conventions)).  Tried and not taken: a float square root by
Newton steps (no better than the bit loop), and [`fmod`] a byte at a time.

## String routines

The string functions are optimised assembly, as the soft float is.

**65C64.**  [`string65C64.asm`] has all of `string.h` but [`strstr`], each one or two of the processor's repeating
block and vector instructions: `vcpy` copies 8 bytes a step, `vcmp` compares 8 bytes a step until two differ,
`btst` finds a string's zero and `bcmp` a byte, `bcpy` fills.  For 1000 bytes [`memcpy`] is 1184 cycles against the
compiled C++'s 15093, [`strcmp`] 3212 against 60081; TestStandardLib65 went from 294 s to 205 s.  The compiler also
copies a constant [`memcpy`] of up to 64 bytes in place ([`CPP65_INLINE_MEMCPY`], [`CCPPBuiltins::IsInlineMemcpy`]).

**W65C816.**  The moves use `mvn` and `mvp`, 7 cycles a byte.  Their source and destination banks are operand bytes
of the instruction.

So each move puts its `mvn` or `mvp` and an `rtl` on the stack and runs them there, about 80 cycles a move more than
writing the banks into the routine's own code.  A program's threads share that code: a thread switched away between the
write and the move's end would come back to another thread's banks (threads.exe's ThreadsCopy tests it).  Nothing
changes the code, so the routines are reentrant and hold no interrupts off.

The moves were measured in the Lib65 suites on the W65C816:

- The stack's move: 0.03% to 0.3% more cycles than holding I set round a move written into the code, 256 bytes at a
  time.
- Copying a word at a time through the long pointers: 0.4% to 2.4% more cycles than holding I set, so
  slower than the stack's move.
- Copying a word at a time for moves under 8 bytes and the stack's move for the rest: 0.01% to 0.03% faster than the
  stack's move alone, but it made the kernal's image too big.

A move stops at the end of the source's or the destination's bank, since X and Y wrap there, and the next goes on
from there.  There are two files, because [`size_t`] is 16 bits ([W65C816 Back End
Design](w65c816.md#widths-int-size-and-lsize)):

- [`stringW65C816_16.asm`] has [`memcpy`], [`memmove`], [`memset`], [`memcmp`] and [`strlen`] with 16 bit
  counts: what C and BaseLib's natural arrays call.
- [`stringW65C816.asm`] has the 32 suffixed ones ([`memcpy32`] ...) and the other string functions; [`memchr`],
  [`strncpy`], [`strncat`] and [`strncmp`] are 16 bit entries into their 32 bit bodies.

Most of BaseLib's copies are a few bytes, for which the block move's frame and set up would cost about 600 cycles:
up to 32 bytes are copied by words instead (about 105 cycles for 4).  [`memset`] within one bank stores the value's
word 16 bytes at a time with no frame; otherwise it stores the first byte and moves the rest up from one below it.
The same files have BaseLib's [`MemSwp`] and its bit array finders ([`FindFirstSetBit`] ...), which share their
tables and code.

## Maths tables and runtime

`MathTables` has 17 of Garth Wilson's 16 bit maths tables (Intel HEX, 2112KB in all).  The formats of the ones that
matter here, checked against every entry:

| Table | Size | Entry |
|---|---|---|
| MULT | 128KB | word `[a << 8 \| b] = a * b` for bytes a and b |
| SQUARE | 256KB | long `[i] = i * i` |
| INVERT | 256KB | long `[i] = round(2^32 / i)`; `[0]` and `[1]` are `$FFFFFFFF` |
| ATAN | 64KB + 2 | word `[i] = round(atan(i / $8000) * 65536 / 2pi)` |
| LOG2 | 128KB | word `[i] = round(log2(i) * 4096)`; `[0]` is ATAN's last word, Garth's shared word, kept |

A table is linked only if it is used.  [`CIntelHex`] is in BaseLib, and the assembler's `.inchex` reads the files with
it.  There is only 512KB of ROM for everything, so the trig and log tables stay in the file system and are not linked.

**Multiply.**  [`MathTables/MathMult.asm`] starts MULT on a bank, so bit 7 of a picks the bank and
`(a & $7F) << 9 | b << 1` is a 16 bit index.  A 16 bit product is three lookups (only the low bytes of the cross
products count), a 32 bit one up to ten, skipping zero bytes.  The fastest method in 6502.org's thread on fast
multiplication is the same 128KB product table.  The table multiply, the faster divide loops (below) and the runtime's
operands in the caller's scratch bytes together took TestBaseLib65 on the W65C816 from 46.715G cycles to 44.887G (-3.9%,
2026-10-29).

**Divide.**  The integer divides read no table; INVERT is the soft float's alone.  They are unrolled loops, with the
quotient bit kept in the carry and rotated in, and steps chosen by the divisor's size.

A divide by a reciprocal from a 128KB slice of INVERT, then one correction, was built and is slower everywhere: 177
cycles against 110 for 16 / 16 bits, and 358 against 274 for 16 / 8.  The reciprocals have only 17 bits, so a single
pass over a 32 bit dividend is out by up to about 5500, and two 16 bit halves need about 12 lookups each.

Reciprocal tables were measured again for 32 / 16 bit divides and for byte divisors (2026-11-06), and the unrolled
loops were as fast or faster.  A 32 bit divide by an unbounded constant as a multiply (`R816_UMulWide32`) took 566 or
1210 cycles against the divide's 450 to 480, so it isn't one.

**Tables out of ROM.**  The HCP65's tables don't go in ROM: the kernal loads them from the SD card (`\OS\Math\MULT.BIN`
and `INVERT.BIN`) into main memory when the first program linked with [`User/UserMathTables.asm`] starts and asks for
them ([`KernalLoadMathTables`]), and maps them into every process at the same address.  The kernal, its drivers and the
start up program run before the tables are there, so the runtime is in three files (`Common`, `MathTables`, `MathSafe`),
chosen by [`CCPP65Builder::SetMathTables`] (`MathTables` `false` in a project's `HCP65Compile` group).  Only INVERT's
upper half is loaded: nothing reads the lower half (the boot test passes with it all `$CC`), so the tables are four
banks and [`MathTables/MathInvert.asm`] makes the halves two sections, `MathInvert` and `MathInvertHigh`, so a test
program that links the tables links only the half it uses.

Every divide leaves its remainder at D + 5, so `x / d` and `x % d` are one call; the 16 and 32 bit divides take unrolled
steps chosen by the divisor; a 16 bit multiply in a loop is the table lookup in place.  Together these took
TestStandardLib65 on the W65C816 from 31.340G to 31.121G and TestBaseLib65 from 19.735G to 19.503G (2026-11-06).
`TEST_IR816_RUNTIME_CYCLES=1` makes TestIR816BackendRuntimeRoutines print each routine's cycles.

## Heap

[`malloc`] is BaseLib's [`CTrueMallocator`] on the 65C64 and [`CBankMallocator`] over it on the W65C816.  Both are in
BaseLib and use nothing else from it, so [`stdlib.cpp`] includes [`BaseLib/TrueMallocator.h`] and a program that links
Libc65 without the BaseLib project adds their units itself: `BaseLib/TrueMallocator.cpp`, and on the W65C816
`BaseLib/BankMallocator.cpp`, as TestLibc65 does.  [`CCPPTargetW65C816::GetLibc65Units`] doesn't list those; it does
list [`stdlibW65C816.asm`], Libc65's kernal calls.

- The heap is made at the first [`malloc`], not by a global's constructor: another global's constructor may
  allocate first.
- `__HeapInit` and the allocation calls are `noinline`, one copy each: the kernal, which is in ROM, shares them
  with Libc65's start up.
- On the W65C816 a heap under the HCP65 kernal (its heap block at `00FF:0300` has the marker) asks for banks as it
  needs them and gives them back as they empty, by COP 13 (`__HeapSystemCall`, so Libc65 doesn't need HCP65/User), and
  reserves the maths tables' banks.  Elsewhere all of the heap is there from the start, capped at
  [`BANK_MALLOCATOR_MAX_BANKS`] banks.

[Memory](../../libraries/baselib/memory.md) has how the allocators work and what [`CTrueMallocator`] saved
TestStandardLib65.

A coprocessor program ([`CCPP65Builder::SetCoprocessor`]) is compiled with `__HCP65_COPROCESSOR__`, which leaves
[`stdlib.cpp`]'s kernal calls out (the heap's banks, [`__Break`]'s), and [`stdlibW65C816.asm`]
isn't linked.  So a coprocessor program has the freestanding part of Libc65 (the runtime, strings, maths and the
heap) and no stdio.  What else calls the kernal (stdio's device calls, the host file calls) is then a name nothing
defines, which the link reports with the unit that wants it: a program that prints fails to link rather than trapping
at run time.  Its heap is given all its memory at once by
HCP65/Coprocessor's start up through `__HeapInit`, as the emulators' is.

## Not done

- The trig and log tables aren't used: [`math.cpp`] computes those functions.  Reading them into RAM at run
  time by a library call was the plan if they were wanted.
- Lazy loading of code on the W65C816 is a separate project: a fetch routine for each machine, out of ROM
  on a machine without a drive, through the FAT code on one with an SD card.  The 65C64's lazy loader
  doesn't work on the W65C816.
- Tables linked at a RAM address, stored in a ROM image and copied by the start up: superseded on the HCP65 by
  loading from the SD card, and part of the real machine still open in [W65C816 Back End Design](w65c816.md#not-done).
- A 64 / 32 bit divide in two 32 bit stages (`R816_UDiv64` takes about 8500 cycles): not hot in any profile.
- [`CTrueMallocator`] standing alone, so that Libc65 links it without the rest of BaseLib, is still to be confirmed
  ([Memory](../../libraries/baselib/memory.md#ctruemallocator)).
