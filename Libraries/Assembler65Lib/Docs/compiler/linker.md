# Linker and Outputs

Both processors' assemblers write the same object format ([`CAsm65Object`]), and one linker
([`CAsm65Linker`]) links them.  Sections, symbols, relocations, COMDAT, libraries, removing unused
sections and lazy loading are described in [Objects and Linking](../65c64/linking.md); they work the
same for the W65C816.  An object's bytes as a file are on
[Object File Format](reference/object-format.md).

## What a compiled unit gives the linker

Each unit is one object.  Each function, global, static local and string literal is a section of
its own, named after its label (`text._Sum__FPKij`, `data._gaiValues`, `rodata.Str0`), so the
linker can leave out whatever nothing uses.  The compiler turns on removing unused sections for
every program.

- Functions and globals with external linkage are `.global`; static ones are local to the object.
- Inline and template functions, vtables, thunks and the routines the compiler writes into a unit
  (`R_Pure`, the 65C64's `R_DivideSigned`) are written by every unit that uses them, each in a
  COMDAT section, and the linker keeps one copy.
- A global that needs a constructor has an entry in an `init` section, and one that needs a
  destructor an entry in a `fini` section.  Those sections are associated with the global's data,
  so a global nothing uses is not made at all, even if its constructor does something else.
  `__attribute__((used))` keeps it.

Libc65 and the W65C816's runtime routines (`R816_...`) are linked as libraries: only the units a
program needs are linked.

## Linker's symbols

The linker places sections by kind (`text`, `rodata`, `init`, `fini`, `tinit`, `data`, `bss` then
`tdata`) and defines `__<kind>_start` and `__<kind>_end` for each kind, and `__end` after the last.
The start up uses them to clear the bss and walk the init and fini tables.  `tinit` is the table of
routines that make a thread's `thread_local` objects, and `tdata` the `thread_local` data, which is
zeros as bss is.

## Banks

With a bank size ([`CAsm65Linker::SetBankSize`], `$10000` for the W65C816):

- A section no bigger than a bank never crosses the end of one.
- Only sections placed at an address (`.section name, at address`) may be in bank 0, which is for
  the stack, the direct page, the vectors and their stubs.
- 16 bit addresses are relocated *in bank*: the linker writes a label's low 16 bits, and it is an
  error unless the label is in the bank of the instruction using it (the assembler takes the data
  bank to be the program bank).
- `Label >> 16` and `Label & $FFFF` are relocations of their own, for a label's bank and offset.

## Missing names

By default a name nothing defines is an error that says which object used it.  With
[`CAsm65Linker::SetStubMissing`] it becomes the address of a stub that stops the processor (`stp` on
the W65C816): the compiler's tests link this way so they can run a program that uses something they
don't provide.  When a W65C816 program stops unexpectedly, look for `(linker stubs)` in the linker's
map first; the map is `<program>.map`, written beside the program.

A program that calls a runtime routine (`R816_...`) that Libc65 doesn't define fails to link, rather
than the call being turned into a stop.

## Outputs

A build writes one of four kinds of file, or only compiles.  Which one, and how, is said in the
`HCP65Link` group of the program's project, in its `.vcxproj`; the examples below are from HCP65's
own projects.

### Executable

A program a loader places: the HCP65 kernal loads its start up program and the programs it runs.  It
is an object file holding one section for each linked segment at its address, nothing relocated, an
empty bss section (`__bss_start` to `__tdata_end`: the tdata after bss is zeros too) for the loader
to clear, and absolute symbols: the entry point, and the symbols the configuration gives (`Symbols`,
`Name=Value` separated by semicolons), which the loader or the program reads.  This is the MOD
player's:

```xml
<HCP65Link>
	<Executable>modplay.exe</Executable>
	<Entry>UserStart</Entry>
	<Limit>0x200000</Limit>
	<Symbols>UserHeapSize=0x180000</Symbols>
</HCP65Link>
```

### Image

A file of a fixed size, loaded whole: a ROM, or the kernal the boot loader reads into MPU RAM.  Each
segment goes where its region says (`Regions`, `Start-End@Offset` separated by semicolons), and
bytes nothing goes in are the fill (erased flash is `$FF`).  A segment not wholly inside one region
is an error, and so is a region that reaches past the image's `Size`.  This is the HCP65's boot
loader ROM, which runs from MPU RAM bank 4:

```xml
<HCP65Link>
	<Image>Boot.rom</Image>
	<Limit>0x60000</Limit>
	<Size>0x80000</Size>
	<Fill>0xFF</Fill>
	<Load>0x0</Load>
	<Text>0x40000</Text>
	<Regions>0xFF00-0x10000@0xFF00;0x40000-0x60000@0x40000</Regions>
</HCP65Link>
```

`Load` is where the IDE's debugger writes the image into the emulator.  `Text`, if given, is where
the linker starts placing code (otherwise `$10000`), for an image that runs from somewhere else.
The kernal, `OS.SYS`, is an image too; it is put on an SD card's image by a card file that names it
(`BootCard.hcp65card`, read by HCP65-IDE's [`CBuildCard`]), from which the boot loader reads it.

### Module

A relocatable link a loader can put anywhere in one bank: an HCP65 kernal driver.  It holds one
section, from the start of its text to the end of its data, with its size taking in its bss.  Its
relocations are the fixups the loader applies when it moves the module: a place inside the module,
or an *import*, a name nothing in the module defines that the loader finds among the kernal's
exports.  Its symbols are the entry point and the bounds of its init table.

This is the UART Board's driver:

```xml
<HCP65Link>
	<Module>UART.DRV</Module>
	<Entry>_KernalCreateDriver</Entry>
	<Limit>0x20000</Limit>
</HCP65Link>
```

### Coprocessor

A program for a processor with an address space of its own: one of the HCP65 Coprocessor Board's
W65C816s, which sees only its own 1MB.  It is written as an executable is, a section at each
segment's address and bss as a section of no bytes, with the entry as its only symbol: the addresses
are the coprocessor's own, so whatever loads it writes each section where it says.  Here `Limit` is
the size of the address space, and a section placed past it with `at` (a vector) is an error.

This is Raster65Lib's pixel program:

```xml
<HCP65Link>
	<Coprocessor>r65pix.cop</Coprocessor>
	<Entry>CoprocStart</Entry>
	<Limit>0x100000</Limit>
</HCP65Link>
```

`Limit`, on all four, is where everything the linker places must end: nothing is placed at or above
it.

## Debug info

A program built by `hcp65build` has its debug info beside it (`hello.exe.debug`): its line table,
which gives the source line of each address and a fingerprint of each function; and its debug
records, which give each function's frame and variables, and the globals and their types.  The
compiler writes them into each unit's assembly as directives, and the linker puts each object's at
the addresses it placed them, leaving out the records of anything it doesn't place and keeping one
of each type.  The HCP65 IDE's debugger and the emulators' profilers read it.  The directives, how
the linker gathers them and the file's format are on [Debug Records](reference/debug.md).
