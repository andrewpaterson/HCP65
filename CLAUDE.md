# HCP65

The HCP65 home computer (a W65C816 machine) and the 65C64 processor proposal: hardware, kernal, programs,
emulators, the assembler and C library, and the project's website.  It needs CommonLibraries checked out
beside it (`../CommonLibraries`); programs are built with HCP65-IDE's `hcp65build`.

## Layout

- `Kicad/`: the boards.  `Datasheets/`: third-party datasheets, not part of the documentation.
- `X65C64-Proposal/`: the 65C64.  `65C64 Instruction Architecture.xlsx` is the source of truth; the website's
  65C64 pages are derived from it.  Edit it with LibreOffice (headless UNO for scripted edits), changes in red.
- `Kernal/`, `Boot/`, `Shell/`, `ModPlay/` and the other top-level program folders: HCP65 programs, each a
  Visual Studio solution whose project says how it is compiled and linked for the HCP65 (its `HCP65Compile` and
  `HCP65Link` groups), with its shared run configurations in a `.run` folder beside it.  `Kernal/` also has
  `HCP65DebugMessage.h`, how the kernal tells the emulator something.
- `User/`: what a program on the main processor is built on (its start-up and kernal calls, the boards'
  registers); `Coprocessor/`: what a coprocessor program is built on.  Neither is a project: a program's project
  lists the files it uses, and includes them as `User/HCP65User.h`.
- `Cards/`: the card files, one for each SD card image the programs are debugged on, listing what is on it.
- `Libraries/`: Assembler65Lib (assembler and linker for the 65C64 and W65C816, implementing CommonLibraries'
  AssemblerLib's interfaces, and the processors' descriptions for the debug records), CppCompiler65Lib (the C++
  compiler's 65C64 and W65C816 back ends, targets and program builder; CommonLibraries' CppCompilerLib is the rest),
  Libc65 (the C library and runtime), DeviceRomLib,
  WinHCP65Lib (WindowLib's back end for the HCP65: windows on the Video Board, input from the PS2 Board), Raster65Lib
  (a skinned, textured mesh drawn by the Coprocessor Board).
- `Tests/`: TestAssembler65Lib, TestLibc65, TestCppCompiler65Lib (the compiler's tests that compile and run 65 code),
  the Lib65 suites TestBaseLib65, TestStandardLib65, TestSupportLib65 and TestWindowLib65 (CommonLibraries'
  TestBaseLib's, TestStandardLib's, TestSupportLib's and TestWindowLib's tests compiled for the 65C64 and W65C816),
  TestEmulatorDebugLib,
  TestBaseLibHCP65 (CommonLibraries' TestBaseLib as one HCP65 program, TESTBASE.EXE, from TestBaseLib's files where
  they are: a test file added to TestBaseLib is added to its project too; TestHCP65Lib runs it in two groups, BaseLib0
  and 1, each `-part p/2` of its calls), TestStandardLibHCP65 (TestStandardLib's
  likewise, TESTSTD.EXE, with `__HCP65_THREADS__`: its thread tests run on the kernal's threads; TestHCP65Lib runs it
  in five groups: StandardLib1 to 3, each `-part p/4` of its calls, and StandardLib0 and 4, the first quarter's halves,
  `-part 0/8` and `4/8`).
  `Sweep.py` is the whole Windows test sweep, as one: CommonLibraries' suites and HCP65's, HCP65-IDE's, LogiCim's,
  HCP65-Sculpt's and SFT65's solutions (CommonLibraries' `Tests/Sweep.py`, whose code it runs, sweeps only CommonLibraries', for a
  CommonLibraries checked out alone; never both at once); `CompilerProof.py` and
  `CompilerMeasure.py` prove and measure the compiler on the 65 suites.
- `HCP65-Emulator/` (the HCP65Emulator app, HCP65Lib, TestHCP65Lib), `X65C64-Emulator/`, `HCP65-Tester/`.
- `Website/`: the documentation site (MkDocs Material).

## Documentation

- Pages live beside the code they describe, in each project's `Docs` folder, laid out as the site's paths and
  listed as items of the project: `X65C64-Proposal/Docs` (the 65C64's architecture and instructions, beside the
  spreadsheet), `Libraries/Assembler65Lib/Docs`, `Libraries/CppCompiler65Lib/Docs` (the compiler's 65 back ends:
  their code, the peephole passes, the assembly written, the runtime routines), `Libraries/Libc65/Docs`,
  `Kernal/Docs`, `Boot/Docs`, `Shell/Docs`, `HCP65-Emulator/HCP65Lib/Docs` (the hardware),
  `HCP65-Emulator/HCP65Emulator/Docs`.  Other repositories' projects have theirs (the compiler's front end and IR in
  CommonLibraries' CppCompilerLib, the IDE's in HCP65-IDE).
  `Website/docs` keeps only the home page, the overviews and the stylesheet.
- `Website/` builds the site: `mkdocs.yml`'s `extra.sources` lists every `Docs` folder, `web.py build`
  gathers them, runs the generators and checks, then a strict build; `web.py` builds and serves it.  The IDE's
  pictures are drawn by `../HCP65-IDE/HCP65IDE/Checks/IDEImages.py`: missing ones on every build, all of them with
  `web.py --ide-images`.
  `Website/Website.sln` is the site as a Visual Studio project.  `Website/DocsPlan.txt` is the plan for the
  documentation.  A new page goes in its project's `Docs` folder and `.vcxproj` (the build checks it is in
  exactly one project); a new `Docs` folder goes in `extra.sources`.
- Name code in a page with a reference: [`CTextArea`], [`CTextArea::ReplaceRanges`], [`CShape::Init(int)`] or
  [`BaseLib/Chars.h`].  The site build links it to its line on GitHub and fails on one that names nothing; a plain
  `CTextArea` naming a real class is a warning.  A span that isn't C++ but looks it is written `#!text abs`.  A macro
  is a reference by its name, [`MESH_UNWRAP_PAGE`], linking to its `#define`; one only the configuration or the
  compiler defines has no `#define`, so is written plain.
- A page names a file of its own folder, the one its `Docs` folder is in, by its path in that folder: on
  ProceduralLib's pages [`SolidFlat.h`] and `TexturePlan.txt`, never [`ProceduralLib/SolidFlat.h`].  The site build
  fails on a reference that names a file of the page's own folder with more than that, and a name that files in
  several folders end with is the page's own folder's.
- A ```` ```cpp ```` block in a page compiles (the site build checks it, `hcp65index -examples`, as the project the
  page is an item of compiles): a hidden comment under the page's title, `<!-- cpp`, then the `#include`s and the
  declarations its examples use without declaring, then `-->`, goes before each block; a block of statements is
  compiled in a function.  ```` ```{.cpp .no-check} ```` is for one that shows an edit, not an API.
  References resolve against the symbol table `hcp65index` (HCP65-IDE, built in `../build/HCP65IDERelease`) makes
  of the solutions in `mkdocs.yml`'s `extra.solutions`; it is kept in `Website/.symbols` until a repository's HEAD
  changes (about two minutes to make again), and `web.py index` remakes it.  `extra.repositories` says
  where each repository is on GitHub (`Website/tools/code_references.py`, `symbol_table.py`).
- 65C64 pages: `opcode-encoding.md` and the instruction tables are generated from the spreadsheet by `web.py`
  (`Website/tools/instruction_tables.py` writes `X65C64-Proposal/Generated`, as
  `X65C64-Proposal/InstructionTables.yml` says; the pages include the tables by snippet, and
  `Generated/Instructions.txt` is every instruction's codes).  A table's wording is changed in the spreadsheet, in
  red; a new table or row in `InstructionTables.yml`.  `operands.md`'s modes and `registers.md`'s registers and status
  bits are checked against the sheets drawn as diagrams.  TestAssembler65Lib assembles every ```` ```asm ```` block
  in the site's `65c64` pages (```` ```text ```` for syntax), and checks the assembler's and the simulator's
  instructions against `Generated/Instructions.txt`.
- A page names a KiCad part or net as `` `#!kicad IC9` `` or `` `#!kicad ~Main Access` ``, on the board a hidden
  `<!-- kicad Main Memory Channel -->` names once, or `` `#!kicad Audio Clock:~WR_B` `` for another board; the site
  build checks it against the board's schematic (`Website/tools/kicad_references.py`, through `DeviceROM --names`).
- `devices.md`'s boards table and each board's register table are made from the boards' descriptions
  (`Website/tools/device_tables.py`, writing `DeviceROM/Generated`; the boards are `DeviceROM/MakeImages.ps1`'s list):
  change a board's description or schematic, not the table.  It needs the DeviceROM program built
  (`cmake -S DeviceROM -B ../build/DeviceROMRelease -DCMAKE_BUILD_TYPE=Release -DBASELIB_64=ON`).
- `memory-map.md`'s kernel mode and swap tables and `registers.md`'s addresses are checked against the HCP65 MPU
  Address Decode board, simulated by `LogiCim --decode` (`Website/tools/check_decode.py`); a row that differs fails
  the site build.  It needs LogiCim built (`cmake -S ../LogiCim/LogiCim -B ../build/LogiCimRelease
  -DCMAKE_BUILD_TYPE=Release`).
- Design pages (how it is built and why, its decisions and what isn't done) are in the `hcp65/design` folders:
  `Kernal/Docs` (the kernal, interrupts), `HCP65-Emulator/HCP65Lib/Docs` (their index, the hardware),
  `HCP65-Emulator/HCP65Emulator/Docs` (the emulator), `HCP65-Tester/HCP65Tester/Docs` (the board tester),
  `Libraries/WinHCP65Lib/Docs` (windows on the HCP65), `Libraries/Raster65Lib/Docs` (drawing a mesh on the
  coprocessors).
- A design page's main classes name it in their headers, one line above the class, `//Design page: Docs/...`
  (`DocsPlan.txt` G1); a new design page adds it to its own.
- A class's description, `Name.md` beside `Name.h` (a `##` section a class, a `###` section a member), is made into
  its class page on the website; `Website/DocsPlan.txt` J8 is their standard.  Only the classes the user names as
  stable are described, but for CommonLibraries' BaseLib, whose every class is (`classes_finished` in
  `Website/mkdocs.yml`).  Before writing or changing a member's description, read its body, then ask the index for the
  uses of what it touches, the fields it writes and the members it calls or is called by (`hcp65index -usages
  <members> <solution.sln>`; `../HCP65-IDE/HCP65IDE/HCP65IDE/Docs/ide/analysis.md`, "Finding what a member's
  description depends on"), and read those bodies too, as far as the effect the text will describe.  Each verb says
  what the member's own body does (sets, adds, returns, frees); an effect elsewhere is named as the code that has it
  ("CMaps::Blit draws it").  A claim the code doesn't settle is marked as unsettled, not written as fact.  Write each
  section as sentences a reader new to the class can follow: a function's starts with a verb saying what its body does
  ("Initialises the map and marks it active", never "The map, active"), though one that only answers a question may
  start with what it returns ("Whether ...", "How many ..."), and no section leaves its reader to work out what a word
  stands for from another section (J9).
- A design page is written as a class's description is (J9): plain sentences a reader new to its subject can follow,
  each verb saying what the code it names does, and a claim the code doesn't settle marked as unsettled.  Its
  paragraphs are short, one idea each and at most about eight lines; things alike (modifiers, checks, cases) go in a
  list, and a subject with several ideas gets a heading of its own.
  It has no Decisions section: a decision is said where its subject is, as what the code does and why (the user:
  "it reads really strangely", 2026-12-20).  Nor does it say who chose what or when ("I asked for", "my ruling",
  "the user's choice", "(decided 2026-12-04)"); something chosen but not yet confirmed is listed in Not done.
- Notes beside code: `Libraries/Assembler65Lib/Assembler65C64Syntax.txt`, `AssemblerW65C816Syntax.txt`,
  `W65C816Names.txt`; `Kernal/KernalInterrupts.txt` (finished, kept as the record the code cites).

## Building and testing

- Programs: `hcp65build` (built with HCP65-IDE, at `../build/HCP65IDERelease/hcp65build`), for example
  `hcp65build Kernal/HCP65Kernal.sln -config "Release|HCP65C816"`.  See the site's `compiler/building.md`
  (`../HCP65-IDE/HCP65Build/Docs`) and `compiler/testing.md` (`../CommonLibraries/Libraries/CppCompilerLib/Docs`).
- Test suites build with CMake as in CommonLibraries (`cmake -S Tests/TestAssembler65Lib -B
  ../build/TestAssembler65Lib64 -DBASELIB_64=ON`, then `cmake --build` and `ctest --test-dir`).
  TestAssembler65Lib reads `Website/mkdocs.yml` and the `Docs` folders it lists.  TestCppCompiler65Lib runs its files
  as processes side by side with `python3 ../CommonLibraries/Tests/RunParallel.py Tests/TestCppCompiler65Lib -jobs 12`
  (`-exe` names the binary; the totals are added up into one `Log.txt`), Release x64 only; run it from a private copy
  of the repositories, at the checkouts' depth beside CommonLibraries, when another session may be running it.  Run
  TestLibc65 and the Lib65 suites from their folders (`Tests/TestLibc65/TestLibc65`, as `ctest` does), else they
  can't find CommonLibraries' libraries and test projects.  TestHCP65Lib reads
  `Kicad/Computer`, the program folders, `Libraries` and `../CommonLibraries` by their relative paths (a private copy
  needs them linked at the same paths); `TEST_HCP65_KERNAL_ONLY=<Boot|UART|VIA|Coprocessor|CoprocDebug|CoprocShare|PS2|Mouse|Pointer|PointerDrawn|PointerFull|PointerFollow|Window|DRGView|Shell|Clock|Cards|Console|Blitter|Copies|SharedCopies|LCD|Video|NoMainMemory|
  Exceptions|Large|Print|Program|Multitask|Threads|StandardLib0-4|BaseLib0-1|Full|FullDebug|Files|Codabase|LowBanks|LowBoards|LowDebug|LowWatch|LowCost|Walk|Profile>` runs one of its kernal tests,
  `TEST_HCP65_COPIES` names the file `Copies` writes its counts of the kernal's copies to (without it the group does nothing; `TEST_HCP65_COPIES_THREE` gives MPU1 and MPU2 a board too),
  `TEST_HCP65_TIMES` prints each one's time and how much of it was building, and `TEST_HCP65_CLOCK`, `TEST_HCP65_RUN_CYCLES` and
  `TEST_MODPLAY_SECONDS` time `modplay.exe` (the other switches are read in `TestHCP65Kernal.cpp` and the boards' `TestHCP65Kernal<Board>.cpp`).
  The whole of it runs side by side with `python3 ../CommonLibraries/Tests/RunParallel.py HCP65-Emulator/TestHCP65Lib
  -exe HCP65-Emulator/x64/Release/TestHCP65Lib.exe -jobs 8`: the kernal tests' groups are its parts, each part writing
  in `Output/<part>` and the parts sharing one build cache.  A kernal test group must make every card and file it uses
  (it may run without the others), which the build cache makes cheap.
- A new test of the compiler (a test function TestCppCompiler65Lib's or TestLibc65's files run, a conformance case,
  or one of CommonLibraries' TestCppCompilerLib) needs a home on a page before the site builds: its name in the
  `<!-- tests ... -->` comment of the section that writes it up, with a sentence and `` `#!case Name` `` there.  Check
  before committing with `cd Website && .venv/bin/python tools/check_test_coverage.py` (a fraction of a second;
  `-left` lists them).

## Rules for the code

- Before searching the text for where a C++ symbol is defined, what uses, calls or overrides it, a class's bases and
  derived classes, or the pages that name it, ask the running IDE's index with the `hcp65` tools (`find_symbol`,
  `find_definition`, `find_usages`, `find_pages`, `find_hierarchy`, `find_callers`;
  `../HCP65-IDE/HCP65IDE/HCP65IDE/Docs/ide/claude-tab.md`, "Asking the index").  It has unsaved edits, and tells one
  class's `Init` from another's.  A search is still right for what isn't a name: comments, strings, build files,
  assembly, code an `#if` leaves out.  With no IDE open on the code, or no such tools in the session, run `hcp65index
  -usages` or search.
- Before declaring a class or struct that holds other things (a list, a pool, a cache, a buffer kept) or hands out
  memory, look for one that exists: read the facilities page
  (`../CommonLibraries/Libraries/BaseLib/Docs/libraries/facilities.md`) and Collection Choice
  (`baselib/choosing.md` beside it), and run `hcp65index -classes <words> [-holds pointer,count,self] <solution.sln>`
  (HCP65-IDE's `hcp65index`; `../HCP65-IDE/HCP65IDE/HCP65IDE/Docs/ide/analysis.md`, "Finding a class that already
  exists").  If a new one is written all the same, its commit message says what was looked for and why what was found
  wouldn't do (CommonLibraries' `ExistingFacilitiesPlan.txt` step 3).
- Each commit starts the Analyse command's run over its lines in the background (a post-commit hook, put in with
  `python3 ../CommonLibraries/analysis_hook.py install`; CommonLibraries' `ExistingFacilitiesPlan.txt` step 5).  The
  next commit prints what each run finished since found; `../CommonLibraries/analysis_hook.py status` lists the runs
  and `show [<commit>]` prints one.  Answer a run's findings before committing again: change the code, or keep a
  finding out with `//noinspection <Check>: <reason>` on the line above it.  `ANALYSIS_HOOK=0` skips the run (a
  rebase, a series of mechanical commits).
- Generated assembly (the compilers' back ends, thunks, linker maps) writes numbers as `0xFF` and `0b1010`, never
  `$FF`; hand-written `.asm` may use `$`.  Peepholes that match emitted text match the `0x` form.
- In 65C64 assembly, a label goes on its own line above the instruction it labels; constants stay on one line.
- The kernal has no floats: flag any `float`, `double` or `math.h` in what the kernal builds (the compiler's no-floats
  setting and the linker reject them too).
- The 65C64's scope leaves out the spreadsheet's pinout, user-mode memory bank remapping, internal 16 MB SRAM and
  programmable CPLD: don't model them or report inconsistencies in them.
- W65C816 code generation: no frameless leaves, and function pointers and vtables keep the stack-argument entry
  (see `../CommonLibraries/Libraries/CppCompilerLib/CodeGenerationHandoff.txt`, Rulings).
- Drill files are written in millimetres.
- The SD cards run 4 bits wide: keep the kernal's SD driver and the emulated SD board 4 bit, never SPI or 1 bit.

## Recipes

- `kicad-cli` rewrites the `.kicad_prl` beside every schematic it exports: copy the project into a scratch folder
  and export from the copy.
- Cycle counts from the `65` test programs depend on the run folder's path length (`__FILE__` is compiled in):
  compare before and after from folders whose paths are the same length.

## Working in these repositories

<!-- This section is the same in every Codaphela repository's CLAUDE.md: change them together. -->

- Several Claude sessions work in these checkouts at once, on the main branch (no private branches or worktrees).
  Run `git status` before touching a file and leave other sessions' uncommitted work alone.  Stage and commit only
  your own files, by path: `git add <paths>` and `git commit -m "..." -- <paths>`; never `git add -u`/`-A` or
  `commit -a`, and not `repos.py commit` (it stages everything).  Check `git show --stat HEAD` after.
- Commit messages have no Co-Authored-By line.  Make commits logical: one change each, its tests with it.
- Bring work from a copy into the main checkout with a 3-way merge (`git merge-file`, or `diff -u base mine |
  patch`), never by copying files over it: another session may have changed the target since.
- Before building a step of a shared plan, `git fetch` and read `git log HEAD..origin/<branch>` for the plan's
  files: a session on another machine may have done it.
- Every plan starts with its status lines, before its title: `Status: <state> <date> — <what is done, or why>`, the
  state one of in progress, not started, parked, finished, won't do or reference (a record or rulings), then
  `Next:` and `Waiting on the user:` lines when there are any.  A new plan is written with them, and the commit that
  builds a step of a plan, or parks or ends it, updates them (a finished plan kept as a record has the Status line
  only).  `python3 ../CommonLibraries/plans.py` lists every repository's plans from them (the plan of plans; `-all` adds the finished
  ones).
- The shared build folders (`../build/*`) can hold binaries linked from another session's half-finished edits.  A
  failure seen only there: build the same sources in a private build folder; if that passes, rebuild the shared one
  clean.  Tests rewrite `Output/` in their project folder: run from a copy of that folder when another session may
  be running the same suite.
- Build, run and measure in Release x64 by default; Debug for full test sweeps or chasing a problem.  Say which build
  a number came from.  A speed claim that feeds a decision needs a like-for-like A/B (same commit but the change, in
  the whole test program) judged by instruction counts (callgrind) with the clock beside them.
- Never add or change a `.inspections` file, which turns the Analyse command's checks off, or sets their severity, for
  a folder, unless told to.  Keep one finding out with a `//noinspection <Check>: <reason>` comment, and say if a check
  looks wrong for the code.
- A decision the user states while planning settles that question only: plan with them, and wait to be told to
  build.
- Put decisions to the user one at a time, each explained plainly (what changes, what it costs), with the
  recommended option first, especially outside their speciality.
- Show images as full `file://` paths to the real files; don't make enlarged copies.
- Every tracked file says what it is (`HCP65/Website/tools/check_files.py`, in the website's build): an item of its
  project (plans and notes too), test data, or a row of the `README.md` of a folder above it, whose table
  (`| Files | Are | From |`) says source, generated (with the command and its inputs) or third-party (with where from
  and which version).
- Code files are LF.  `.sln`, `.vcxproj` and `.filters` keep their own line endings and BOM: most are CRLF with a BOM,
  but some are LF (WindowLib's, the IDE's, LogiCim's, many of HCP65's) and some `.sln` have no BOM.  Edit them as
  bytes, matching the file (`git ls-files --eol` says which), and check `git diff --stat` shows only your lines.
  Test `Input` files are kept byte for byte.
- A thread object (a `CWorkerThreadJobs` or `CNativeThread` field or global) is marked for the Analyse command's
  ThreadRole check (`BaseLib/ThreadRole.h`; CommonLibraries' `ThreadSafetyPlan.txt` step 26): `THREAD_NAME(Name);`
  beside it declares its thread and `THREAD_ROLE(Name);` goes on the line above it; a function handing a job on to it
  through a function pointer has `THREAD_RUNS(Name);` above its declaration, and one waiting for a thread by other
  means (a condition variable) `THREAD_WAITS(Name);`.  A mark goes before a declaration, never in a function's body.
