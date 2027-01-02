# Object File Format

An object is what the assembler makes of one unit: its sections' bytes, its symbols, and the places in
the bytes that wait for an address.  The linker joins objects into a program.  This page gives the
format of an object as a file, byte by byte, which is enough to write a program that reads or writes
one.  What sections, symbols and relocations mean to a program is on
[Objects and Linking](../../65c64/linking.md).

Both processors' assemblers write this format ([`CAsm65Object`]), and nothing in it but the debug
records says which processor an object is for.

## Where objects come from

The compiler writes a unit as assembly text, and the assembler makes an object of that text.  A
hand-written `.asm` file is assembled the same way.  The `.lst` [listings](listings.md) aren't part of
this: they are copies of the assembly for a person and the IDE to read, and no build assembles them.  They are
complete, though: assembling a listing gives the unit's object.

`hcp65build` writes each unit's object to a file, named after its source
(`Chars-0123456789ABCDEF.o65`), in a folder beside the program, and links it from there.  The next build
uses the files of units that haven't changed.  A library's units are also copied to a folder beside the
library, for other programs' builds ([Building Programs](../building.md)).  What a link writes are objects too:

| File | Is an object with |
|---|---|
| An [executable](../linker.md#executable) (`.exe`) | The name `Executable`; a `data` section for each linked segment (`segment0`, `segment1` ...) and one `bss` section, all placed at their addresses; the entry and the configuration's symbols, all absolute; no relocations. |
| A [coprocessor program](../linker.md#coprocessor) (`.cop`) | As an executable, its entry the only symbol. |
| A [module](../linker.md#module) (`.DRV`, and the kernal's `OS3.SYS`) | The name `Module`; one section, `module`; relocations for its loader to apply. |

An [image](../linker.md#image), such as `OS.SYS` or a ROM, is plain bytes and not an object.  Nor is
the kernal's late code, `OS2.SYS`.

[`CAsm65Object::Write`] and [`CAsm65Object::Read`] write and read an object as a file.

## What is linked at run time

`hcp65build` links a program's units completely, so little is left for run time:

- **Executables and coprocessor programs** need no linking.  Every address in them is final: the loader
  puts each section at its address, clears the bss and starts the entry.  A program calls the kernal with
  the `cop` instruction and a number, so it holds no kernal addresses.
- **Drivers** are linked up to where they will be loaded, which isn't known until then.  Their units are
  already one section.  The kernal applies the [relocations](#relocations): for a place in the driver it
  adds the driver's address, and for an import it finds the name among its exports
  ([`KernalFindExport`]).  A name it doesn't export fails the load.
- **The kernal's seldom code**, `OS3.SYS`, is relocated as a driver is, and has no imports.  The rest of
  the kernal calls it through trampolines, which the kernal points at it once it is loaded
  ([Seldom code](../../65c64/linking.md#seldom-code)).

There are no shared libraries: a program has its own copy of the Libc65 units it uses.

The linker can also leave a 65C64 program's functions on a drive, each loaded the first time it is called
through a table of trampolines ([Lazy loading](../../65c64/linking.md#lazy-loading)).  The names are still
resolved by the link, and only addresses inside what is loaded are left to the loader.  What is on the
drive isn't in the object format: each text section is its bytes, then the fixups to apply to them.  A
program that drives the compiler from C++ asks for it with [`CCPP65Builder::SetLazy`]; `hcp65build` has no
setting for it.

## Numbers and strings

Numbers are little-endian and nothing is aligned.  On this page:

| Type | Is |
|---|---|
| int8, int32, int64 | A number of 1, 4 or 8 bytes, signed where the text gives it a negative value. |
| bool | A byte, 0 or 1. |
| string | The fields below, as [`CChars`] writes one. |

| Field of a string | Type | Value |
|---|---|---|
| Allocator name's length | int32 | 4 |
| Allocator name | 4 bytes | `Sys` and a zero, or `Nul` and a zero for an empty string |
| Element size | int32 | 1 |
| Length | int32 | How many characters follow, the zero at the end counted.  0 for an empty string. |
| Growth | int32 | How the string's memory grew when it was written.  A reader ignores it. |
| Characters | bytes | The text and its zero.  An empty string has none, not even the zero. |

So `text` is 25 bytes, and an empty string is 20:

```text
04 00 00 00  53 79 73 00  01 00 00 00  05 00 00 00  04 00 00 00  74 65 78 74 00    "text"
04 00 00 00  4E 75 6C 00  01 00 00 00  00 00 00 00  01 00 00 00                    ""
```

## Chunk file

An object is a BaseLib chunk file ([Chunk and Pack Files](../../libraries/baselib/pack-files.md)): named
chunks inside one outer chunk, with an index to find them by.

| Part | Where |
|---|---|
| File header | At 0, 40 bytes |
| Outer chunk's header | At 40, 48 bytes |
| The chunks, each a 48 byte header then its data | From 88, one straight after another |
| Index of the chunks | Where the outer chunk's header says |
| Names of the chunks | Where the file header says, to the end of the file |

The file header ([`SChunkFileHeader`]):

| Offset | Type | Value |
|---|---|---|
| 0 | int32 | User ID: 0 |
| 4 | int32 | Padding: 0xEEEEEEEE |
| 8 | int64 | Where the names are in the file |
| 16 | 16 bytes | MD5 hash of the names: zeros, as an object is written without hashes |
| 32 | int32 | Magic number: 0xB4D85F9A |
| 36 | int32 | Padding: 0xEEEEEEEE |

A chunk's header ([`CChunkHeader`]):

| Offset | Type | Value |
|---|---|---|
| 0 | int32 | Number of the chunk's name; 0xFFFFFFFF for the outer chunk |
| 4 | int32 | Padding: 0xEEEEEEEE |
| 8 | int64 | Size of the chunk's data, its header not counted |
| 16 | int64 | Where the chunk's index is in the file; -1 if it has no chunks inside it, as only the outer one does |
| 24 | 16 bytes | MD5 hash of the data: zeros |
| 40 | int32 | Magic number: 0xB4D85F9A |
| 44 | int32 | Padding: 0xEEEEEEEE |

The index starts with five values of 4 bytes each: 4, the length of the allocator name; the name, `Sys`
and a zero; 24, the size of an entry; the number of entries; and a growth, to be ignored.  An entry for
each chunk follows ([`SChunkIndex`]):

| Offset | Type | Value |
|---|---|---|
| 0 | int32 | Number of the chunk's name |
| 4 | int32 | Padding: 0xEEEEEEEE |
| 8 | int64 | Size of the chunk's data |
| 16 | int64 | Where the chunk's data is in the file, just after its header |

The names are a map from each name to its number:

| Field | Type | Value |
|---|---|---|
| Case sensitive | bool | 1 |
| Allocator name's length, and name | int32, 4 bytes | 4, `Sys` and a zero |
| Three of the map's own settings | 3 int32 | To be ignored |
| Another | bool | To be ignored |
| Element size | int32 | 4 |
| Number of names | int32 | |
| Growth | int32 | To be ignored |

Then, for each name, in alphabetical order: the name's length with its zero (int32), 4 (int32, the size
of a number), the name and its zero, and its number (int32).

## Chunks of an object

An object's chunks are written in this order, and a reader finds each by its name:

| Chunk | Holds |
|---|---|
| `Header` | What the file is, its version and the object's name |
| `Sections` | The sections and their bytes |
| `Symbols` | The names the object defines and uses |
| `Relocations` | The fields the linker, or a module's loader, fills in |
| `Sources` | Source lines and function fingerprints |
| `DebugHeader`, `Functions`, `Variables`, `Globals`, `Types`, `Members`, `Saved`, `Ranges`, `Inlines` | The [debug records](#debug-records) |

A chunk of a list starts with how many entries it has, an int32.  Entries refer to each other by their
place in their list, counted from 0.

### Header

| Field | Type | Value |
|---|---|---|
| Magic | string | `Asm65Object` ([`ASM65_OBJECT_MAGIC`]) |
| Version | int32 | 6 ([`ASM65_OBJECT_VERSION`]) |
| Name | string | The object's name, which the linker gives in its errors and its map |

A reader takes only its own version.  Older objects aren't converted: every build assembles its objects
again.

### Sections

The number of sections, then each one ([`SAsm65Section`]):

| Field | Type | Value |
|---|---|---|
| Name | string | `text`, `data.gTable` ... |
| Group | string | The COMDAT group, or empty.  `comdat` with no group given writes the section's own name. |
| Kind | int32 | See below |
| Alignment | int32 | A power of two, 1 or more |
| Size | int32 | How many bytes the section takes in memory |
| Associated | int32 | The section it is associated with, or -1 |
| Keep | bool | 1 if it is never removed as unused |
| Resident | bool | 1 if it is never loaded lazily |
| At | bool | 1 if it is placed at the address in the next field |
| Address | int32 | Where it is placed; 0 if the linker chooses |
| Number of bytes | int32 | How many bytes follow, no more than the size |
| Bytes | bytes | The section's contents |

| Kind | Is | Kind | Is |
|---|---|---|---|
| 0 | `text` | 4 | `data` |
| 1 | `rodata` | 5 | `bss` |
| 2 | `init` | 6 | `tinit` |
| 3 | `fini` | 7 | `tdata` |

The numbers ([`EAsm65SectionKind`]) aren't the order the linker places the kinds in, which is on
[Objects and Linking](../../65c64/linking.md#sections).

A `bss` or `tdata` section has a size and no bytes.  A module's section has fewer bytes than its size:
the rest is its bss, which its loader clears.

### Symbols

The number of symbols, then each one ([`SAsm65ObjectSymbol`]):

| Field | Type | Value |
|---|---|---|
| Name | string | No two symbols of an object have the same name |
| Section | int32 | The section it is in; -1 if it is absolute; -2 if the object uses the name and doesn't define it |
| Value | int64 | Its offset in the section; its value if it is absolute; 0 if it is undefined |
| Binding | int32 | 0 local, 1 global, 2 weak ([`EAsm65Binding`]) |

An assembled object has all its labels and constants here, the local ones too, for the linker's map.  An
undefined name is global, or weak if the source says `.weak`.  In a module the undefined symbols are its
imports, which the loader finds among the kernal's exports.

### Relocations

The number of relocations, then each one ([`SAsm65Relocation`]), 36 bytes:

| Offset | Field | Type | Value |
|---|---|---|---|
| 0 | Section | int32 | The section the field is in |
| 4 | Offset | int32 | Where the field starts in the section |
| 8 | Target section | int32 | The section whose address is wanted, or -1 for a symbol |
| 12 | Target symbol | int32 | The symbol whose address is wanted, if the target section is -1 |
| 16 | Addend | int64 | Added to the target's address |
| 24 | Size | int8 | The field's size in bytes, 1 to 8 |
| 25 | Signed | bool | 1 if the field holds a signed number |
| 26 | Relative | bool | 1 if the field holds a distance from itself |
| 27 | Form | int8 | See below |
| 28 | Line | int32 | The line of assembly it came from, for the linker's errors; 0 in a module |
| 32 | Column | int32 | The column |

| Form | Writes |
|---|---|
| 0 | The value |
| 1 | The value >> 16: an address's bank |
| 2 | The value & 0xFFFF: its offset in the bank |
| 3 | The value & 0xFFFF, and it is an error if the value isn't in the field's own bank |

The W65C816 uses forms 1 to 3 ([`EAsm65RelocationForm`]).  A field is filled in these steps:

1. Add the addend to the target's address: the target section's, or the symbol's.
2. If the relocation is relative, subtract the field's own address.
3. Apply the form.
4. Check that the result fits the field, as a signed number if the relocation is signed and as an
   unsigned one if it isn't.  The linker gives an error if it doesn't.
5. Write it, little-endian, over what the section's bytes have there.  Those bytes aren't added in.

A relative field's addend already takes off the distance from the field to the next instruction, which
the processor measures a branch from.

### Sources

Three lists, each with its own count:

| List | Each entry |
|---|---|
| Source files | The file's name, a string |
| Source lines | Section, offset in it, source file, line (each int32): where the code for a line starts ([`SAsm65SourceLine`]).  Lines count from 1. |
| Fingerprints | Label (string), hash (int32), and when the unit was compiled, in seconds since 1970 (int64) ([`SAsm65Fingerprint`]) |

They come from the `.line` and `.fingerprint` directives, or, for hand-written assembly, from the lines
that write bytes.  They are empty in an object assembled without a line table, and in what a link writes:
a program's are in its `.debug` file.

### Debug records

The last nine chunks are the unit's debug records ([`CAsmDebugRecords`]).  Their fields are those of the
chunks with the same names in a [debug file](debug.md#debug-file).  Two things differ in an object:

- A place is a section of the object and an offset in it, as it has no address yet.
- The processor in `DebugHeader` is 0 when the unit has no debug records.

The chunks are always written, with counts of 0 when there is nothing to record, and
[`CAsm65Object::Read`] fails without them.  The HCP65 kernal's reader is the same class compiled without
debug records, and stops after `Sources`.

## Example

This 65C64 source is assembled into an object named `file` by `TestAsm65ObjectFile`, which writes the
object and reads it back:

```text
	.global Start
	.weak Hook
Start:
	cpy A, [Data]
	jsr Helper
	bras z, Hook
	stp
	.section data
Data:
	.long Start, Data + 4
	.section bss
	.space 16
	.section text.Hook, comdat Hooks
Hook:
	ret
```

Its sections:

| | Name | Group | Kind | Alignment | Size | Number of bytes |
|---|---|---|---|---|---|---|
| 0 | `text` | | 0 | 2 | 20 | 20 |
| 1 | `data` | | 4 | 1 | 8 | 8 |
| 2 | `bss` | | 5 | 1 | 16 | 0 |
| 3 | `text.Hook` | `Hooks` | 0 | 2 | 2 | 2 |

Its symbols:

| | Name | Section | Value | Binding |
|---|---|---|---|---|
| 0 | `Helper` | -2 | 0 | 1 |
| 1 | `Hook` | 3 | 0 | 2 |
| 2 | `Start` | 0 | 0 | 1 |
| 3 | `Data` | 1 | 0 | 0 |

Its relocations, all of form 0 and 4 bytes:

| | Field at | Target | Addend | Signed, relative | From |
|---|---|---|---|---|---|
| 0 | Section 0 + 2 | Section 1 | 0 | 0, 0 | `[Data]` |
| 1 | Section 0 + 8 | Symbol 0 | 0 | 0, 0 | `jsr Helper` |
| 2 | Section 0 + 14 | Symbol 1 | -4 | 1, 1 | `bras z, Hook` |
| 3 | Section 1 + 0 | Symbol 2 | 0 | 0, 0 | `.long Start` |
| 4 | Section 1 + 4 | Section 1 | 4 | 0, 0 | `Data + 4` |

`Data` is local, so it is relocated by its section.  `Start`, `Hook` and `Helper` can be another
object's, so they are relocated by name.

The file starts:

```text
0000  00 00 00 00  EE EE EE EE  A3 07 00 00 00 00 00 00    File header: the names are at 0x7A3
0010  16 zeros                                             No hash
0020  9A 5F D8 B4  EE EE EE EE                             Magic number

0028  FF FF FF FF  EE EE EE EE  E7 05 00 00 00 00 00 00    Outer chunk: 0x5E7 bytes of data
0038  3F 06 00 00 00 00 00 00                              Its index is at 0x63F
0040  16 zeros
0050  9A 5F D8 B4  EE EE EE EE

0058  01 00 00 00  EE EE EE EE  3D 00 00 00 00 00 00 00    Name 1, Header: 0x3D bytes of data
0068  FF FF FF FF FF FF FF FF                              No index
0070  16 zeros
0080  9A 5F D8 B4  EE EE EE EE
0088  04 00 00 00  53 79 73 00  01 00 00 00  0C 00 00 00   "Asm65Object"
0098  08 00 00 00  41 73 6D 36 35 4F 62 6A 65 63 74 00
00A8  06 00 00 00                                          Version 6
00AC  04 00 00 00  53 79 73 00  01 00 00 00  05 00 00 00   "file"
00BC  04 00 00 00  66 69 6C 65 00

00C5  02 00 00 00  EE EE EE EE  4C 01 00 00 00 00 00 00    Name 2, Sections
```

## What a reader checks

[`CAsm65Object::Read`] refuses a file, and returns false, if any of these isn't so:

- The file header and each chunk read have the magic number, and every chunk read is there.
- The magic name and the version are right.
- A section's kind is one of the eight, its alignment is a power of two, it has no more bytes than its
  size, and the section it is associated with exists.
- A symbol's name isn't already taken, its binding is one of the three, and its section exists or is -1
  or -2.
- A relocation's field is 1 to 8 bytes and wholly inside its section's bytes, its form is one of the four
  and its target exists.
- A source line's section and file exist.
- The debug records are whole, and what they refer to exists.

No hash is checked, as none is written.

A loader that can't hold a whole program in memory calls [`CAsm65Object::SetSkipSectionBytes`] first.
Reading then leaves each section's bytes in the file, and gives where they are and how many
([`SAsm65Section::iBytesPosition`], [`SAsm65Section::uiNumBytes`]).  The HCP65 kernal loads programs and
drivers this way.

A program's link reads only what it needs of each object's file ([`CAsm65Object::UseFile`]): the
`Symbols` chunk of them all, and the rest only of the objects it links
([Objects in files](../design/assembler.md#objects-in-files)).

## Libraries

A library ([`CAsm65Library`]) is a pack file
([Chunk and Pack Files](../../libraries/baselib/pack-files.md#pack-files)) with these files in it:

| File | Holds |
|---|---|
| `Library` | The string `Asm65Library`, the version, 1 (int32), the library's name (string), and the number of objects (int32) |
| `Objects/0`, `Objects/1` ... | Each object, as this page describes |

Builds make their libraries in memory: only the tests write one to a file.
