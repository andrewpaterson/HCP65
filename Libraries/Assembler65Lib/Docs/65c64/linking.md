# Objects and Linking

<!-- cpp
#include "Assembler65Lib/Asm65C64Assembler.h"
#include "Assembler65Lib/Asm65Object.h"
#include "Assembler65Lib/Asm65Linker.h"
#include "Assembler65Lib/Asm65Library.h"
char*				szSource;
CAsm65Library	cLibrary;
-->

A program of more than one source file is assembled into *objects* and joined by the *linker*.
An object ([`CAsm65Object`]) holds one source file's sections, symbols and relocations.  The
linker ([`CAsm65Linker`]) places the sections at addresses, resolves the symbols between objects
and writes the bytes.

The same object format and linker serve the W65C816 assembler.

## Assembling an object

In an object there is no `.org`: code and data go into named sections, and the linker decides
where each one ends up.

```asm
	.section text
	.global Main
	.extern Square

Main:
	cpy A, 7
	jsr Square
	cpy [Result], A
	ret

	.section data
Result:
	.long 0
```

| Directive | Meaning |
|---|---|
| `.section name {, option}…` | Assemble what follows into this section |
| `.global name, …` | The name is visible to other objects |
| `.weak name, …` | As `.global`, but a global definition in another object wins.  An undefined weak name is 0. |
| `.extern name, …` | The name is defined by another object |

`.extern` is optional: any name that's used but not defined is an external.  `.org` is only
allowed in absolute mode, and these four directives only in an object.

## Sections

An object starts in the section `text`.  A section's name starts with its kind, and anything
after a dot makes it a section of its own: `text.Helper` is a text section apart from `text`.

| Kind | Holds |
|---|---|
| `text` | Code |
| `rodata` | Constant data |
| `init` | Addresses of functions to call before the program starts |
| `fini` | Addresses of functions to call after it ends |
| `tinit` | Addresses of functions each new thread calls before its entry, to make its `thread_local` objects |
| `data` | Data |
| `bss` | Data that starts as zeros.  It has a size but no bytes, so it takes only labels, `.space` and `.align`. |
| `tdata` | `thread_local` data, each thread's own copy: zeros, as `bss` is, with no bytes, after it |

The linker places the kinds in that order, each after the one before, starting with `text` at
`$10000`.  A section is aligned to the largest `.align` in it, and to 2 bytes once it holds an
instruction.

| Option | Meaning |
|---|---|
| `at address` | Place the section at this address.  The linker places these first and the others flow around them. |
| `keep` | Never remove the section as unused |
| `comdat` | The section is one copy of something several objects may define (see [COMDAT](#comdat)) |
| `comdat group` | The same, naming the group |
| `associated section` | The section is used only when the section it names is used |
| `resident` | With [lazy loading](#lazy-loading), the section stays in memory |

```asm
	.section text.Vectors, at $FFFFFFFC, keep
	.long Reset

	.section text
Reset:
	stp

	.section bss.Buffer
Buffer:
	.space 256
```

## Addresses in an object

Inside an object a label is an offset in its section, not yet an address.  That limits what an
expression can do with one:

- A value can be a constant, or one label plus or minus a constant.
- Two labels in the same section subtract to a constant: `End - Start`.
- Any other use of a label (multiplying it, shifting it, combining labels of two sections, an
  embedded value) is an error.

Where a label is assembled:

| Used as | Size |
|---|---|
| An immediate or an absolute address | 32 bits.  A suffix (`:16`, `:s16`, `:8` … `:64`) gives another width and the linker checks the value fits. |
| A branch, `bra` or `brsr` target in the same section | An ordinary offset |
| A branch, `bra` or `brsr` target in another section or object | A 32 bit relative offset |
| `.byte`, `.word`, `.long` or `.quad` | The directive's width |

So in an object `cpy A, [Table]` is always the three word absolute form, unless it's written
`cpy A, [Table:16]`.

## Relocations

Each place that holds a label gets a relocation.  The linker writes the target's address plus
an addend into a field of 1 to 8 bytes, little endian.  A relative relocation subtracts the
field's own address.

Labels local to an object are relocated by section.  External, `.global` and `.weak` names are
relocated by name, so the definition another object gives (or the kept COMDAT copy) is the one
used.

## Symbols

- A global defined twice is an error.
- A global replaces a weak definition, and the first weak definition wins over a later one.
- A name nothing defines is an error.

The linker defines these names itself, unless an object defines them:

| Name | Value |
|---|---|
| `__text_start`, `__text_end` | The start and end of the text sections |
| `__rodata_start`, `__rodata_end` | The start and end of the rodata sections |
| `__init_start`, `__init_end` | The start and end of the init table |
| `__fini_start`, `__fini_end` | The start and end of the fini table |
| `__tinit_start`, `__tinit_end` | The start and end of the tinit table |
| `__data_start`, `__data_end` | The start and end of the data sections |
| `__bss_start`, `__bss_end` | The start and end of the bss sections |
| `__tdata_start`, `__tdata_end` | The start and end of the tdata sections: a start-up clears from `__bss_start` to here |
| `__end` | The end of the program |

## Start up

Each `init` section holds `.long` addresses of functions to call before the program's main
function, and each `fini` section functions to call after it.  The linker places them in link
order between `__init_start` and `__init_end` (and `__fini_start` and `__fini_end`).  The start
up code calls the init table forwards and the fini table backwards.

```asm
	.section text
MakeTable:
	ret

	.section init.MakeTable
	.long MakeTable
```

## Removing unused sections

The linker can leave out the sections nothing uses.  It starts from the sections that must
stay (`keep` sections, and `init` and `fini` sections that aren't associated) and follows their
relocations to every section they reach, and on from those.  Everything else is removed.

An `associated` section is used when the section it names is used.  That is how a global's
`init` entry goes when nothing uses the global:

```asm
	.section data.gTable
gTable:
	.space 64

	.section text.MakeTable
MakeTable:
	ret

	.section init.MakeTable, associated data.gTable
	.long MakeTable
```

Give each function and each global a section of its own for the most to be removed.  A name
that only removed sections need isn't missing, and a library's object is linked only for a name
that a used section needs.

## COMDAT

A `comdat` section is one copy of something that several objects may each define, like an
inline function.  The linker keeps the group's sections from the first object that has them and
drops the others, with their symbols.

```asm
	.section text.Inline, comdat
	.global Inline
Inline:
	ret
```

Refer to a COMDAT section's labels by a global name.  Code that reaches a dropped copy through
a local label is an error.

## Libraries

A library ([`CAsm65Library`]) is a set of objects.  The linker links a library's object only when
it defines a name that's needed, where objects added directly are always linked.

## Late code

A program can load part of its code itself once it has started, as the HCP65 kernal loads
`\OS\OS2.SYS` after it has mounted the SD card.  [`CAsm65Linker::SetLate`] gives that code's
region and [`CAsm65Linker::AddLateEntry`] the functions the program calls only once it is loaded.
It needs unused sections removed, and a program that isn't lazy.

- What runs first is what the roots of removing unused sections reach (`keep` sections; every
  linked `init` and `fini` entry, even one associated with a global only late code uses;
  `KeepSymbol`'s names), without following a reference to a late entry.  Those
  sections are placed as before.
- Every other used text section is late: placed in order from the region's start, each kept in
  a bank, as many as fit.  One that doesn't fit is placed with the early code: what can run late
  can run early.  Data, `rodata`, `init`, `fini` and `bss` are never late.
- Late code calls early code and uses early data directly.  Early code reaches late code only
  through a late entry, so nothing runs late code before the program has loaded it.
- The linker defines `__late_start` and `__late_end`, where the late code is.
- A late entry's name covers its register entries too, as a seldom entry's does (below).
- It is an error for a late entry to be reached some other way (a label in its section, say,
  or inlined into early code: declare it `__attribute__((noinline))`), and for one that isn't
  defined.

## Seldom code

A W65C816 program can keep the code it seldom runs in a module of its own, which it loads
anywhere once it has started, as the HCP65 kernal keeps `\OS\OS3.SYS` in main memory.
[`CAsm65Linker::SetSeldom`] makes one and [`CAsm65Linker::AddSeldomEntry`] names the functions
the rest of the program reaches it through.  It needs unused sections removed, banks
([`CAsm65Linker::SetBankSize`]: the 65C64 has none), and a program that isn't lazy or
relocatable.  It goes with late code or without it.

- Seldom code is the used text and `rodata` that nothing reaches except through a seldom
  entry.  Code that a seldom entry and a late entry both reach is late; code that a seldom
  entry and early code both reach is early.  Data, `init`, `fini` and `bss` are never seldom,
  nor a section placed at an address.  Nor is `rodata` that a place outside the module points
  at (data only seldom code reads, holding a string's address, say), nor what that `rodata`
  points at in turn: only code has trampolines.
- The module is linked from address 0: text then `rodata`, in order, each kept in a bank.  It
  may be more than a bank.  The loader puts it at the start of a bank, so its sections keep
  their banks.
- Seldom code calls the rest of the program and uses its data directly, at the addresses they
  are linked at.  A reference from seldom code to a place outside it can't be relative, nor in
  the instruction's own bank: the module moves.
- The rest of the program reaches a place in the module (a call, a function pointer, a vtable
  entry) through a trampoline, a `jml` whose operand is the place's offset in the module.  The
  trampolines are early code, from `__seldom_trampolines` to `__seldom_trampolines_end`, 4 bytes
  each.  The loader adds the module's address to each operand.  Calls, jumps and branches inside
  the module stay direct, and so does the address of a label inside a function (a switch's jump
  table).  A function's address taken inside the module (a function pointer, a vtable entry) is
  its trampoline too, so it is the same wherever it is taken.  A function is a place in text
  reached through a global name, or the start of a text section.
- [`CAsm65Module::MakeSeldom`] writes the module as an object with one section, `module`, and
  a relocation for each of its own places (a target section of 0, the place's offset as the
  addend), as a driver's module is written.  The loader applies them as a driver's.
- A seldom entry's name covers its register entries too: `_KernalCallProgram` is also
  `_KernalCallProgram.ax`, the entry the compiler's callers use when they pass arguments in
  registers, and each has its own trampoline.
- [`CAsm65Linker::AddSeldomForbidden`] names code that must never reach seldom code, such as an
  interrupt handler that runs while the module's memory may be shut off.  The linker follows
  everything it reaches, and the link fails if that includes seldom code, naming the sections
  on the way.  It follows sections, not functions: hand-written assembly whose section holds an
  interrupt handler and the way into other code (a kernal call's dispatch, say) reaches all of
  it.  Give each its own section, and keep (`keep`) a section that must stay early.
- The map lists the seldom sections and symbols at their offsets in the module, and a seldom
  symbol with a trampoline at its trampoline.  The module's line table and debug records are
  [`CAsm65Linker::GetSeldomDebugInfo`]'s, at its offsets.
- It is an error for a seldom entry to be reached another way (declare it
  `__attribute__((noinline))`), and for one that isn't defined.

## Lazy loading

The linker can make a program whose code is loaded from a drive as it is first called.  Each
text section becomes a *unit*, kept on the drive.  Data, `rodata`, `init` and `fini` sections,
`resident` sections and the objects added as resident stay in memory from the start: the
*core*.

- Every reference to a unit from outside it (a call, a function pointer, a vtable) goes to a
  small resident trampoline: `jmp [slot]`.
- The slot first points at code that loads the unit.  The loader (`R_LazyLoad`, written by the
  linker) reads the unit's sectors into memory after the core, applies its relocations, points
  the slot at the code and jumps to it.
- Later calls go through the slot straight to the code.  A unit is never unloaded.
- References inside a unit stay direct.

The loader sets A, B, X and Y to 32 bits and keeps their values.  Code that is called with wider
registers must be resident.  A load that fails stops the processor with A = -1 and
`R_LazyError` set to 1 (no room) or 2 (the drive failed).

## Using the linker from C++

```cpp
CAsm65C64Assembler	cAssembler;
CAsm65Object		cObject;
CAsm65Linker		cLinker;

cObject.Init("main");
cAssembler.Init();
cAssembler.AssembleObject(szSource, &cObject);
cAssembler.Kill();

cLinker.Init();
cLinker.AddObject(&cObject);		//Always linked, in order.
cLinker.AddLibrary(&cLibrary);		//Members linked only when needed.
if (cLinker.Link())
{
	cLinker.GetOutput();		//Segments of bytes at addresses, as from absolute mode.
	cLinker.GetMap();		//Sections, removed and dropped sections, symbols.
}
cLinker.GetErrors();			//"object:line:column: message 'detail'" lines.
cLinker.Kill();
cObject.Kill();
```

| Setting | Meaning |
|---|---|
| `SetAddress(kind, address)` | Where a kind of section starts (text is at `$10000` otherwise) |
| `SetLimit(address)` | Ending past this address is an error |
| `SetRemoveUnused(true)` | Remove unused sections |
| `SetStubMissing(true)` | A name nothing defines becomes the address of one `stp`, not an error |
| `SetLazy(codeEnd, sectorSize, firstSector)` | Lazy loading: units load below `codeEnd` from the drive's sectors |
| `SetBankSize(size)` | Keep sections from crossing a bank (for the W65C816) |

An object is saved and loaded with [`CAsm65Object::Write`] and `Read`, and a library with
[`CAsm65Library::Write`] and `Read`.  What is in the files, byte by byte, is on
[Object File Format](../compiler/reference/object-format.md).
