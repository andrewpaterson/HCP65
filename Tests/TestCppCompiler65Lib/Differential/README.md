# Differential testing against g++

Random programs from Csmith (C, and C++ only as C) and from our own generator, `cppgen.py` (C++'s object model,
templates, lambdas and exceptions), built and run by g++ natively and by this compiler on the W65C816 and the 65C64; a
checksum that differs, a valid program refused, a crash, a hang or a bad store is a finding.  How it works, why, and
the findings fixed are on the website's Differential Testing page (CommonLibraries'
`Libraries/CppCompilerLib/Docs/compiler/design/differential.md`).  The plan, with every question and its answer, is
`Libraries/CppCompilerLib/DifferentialTestingPlan.txt`; findings are numbered in
`Libraries/CppCompilerLib/DifferentialFindings.txt`.

| Files | Are | From |
| --- | --- | --- |
| `difftest.py` | Source | The driver: generates, filters, runs and compares; one folder per run. |
| `cppgen.py` | Source | Our C++ generator (step 11): programs whose checksum doesn't depend on int's width, the order of evaluation or copy elision, set `g`. |
| `trace.py` | Source | Where a program of set `g` first goes another way on this compiler than under g++: every `Mix`, with its line, from both. |
| `test_cppgen.py` | Source | `cppgen.py`'s tests: its overload resolution, a seed making one program, and a few programs agreeing under g++, clang++ and the sanitizers. |
| `night.py` | Source | A night's run: a snapshot of what is committed, built, run for hours, EMI, triaged and reduced, then a report. |
| `emi.py` | Source | EMI: variants of a run's programs that agreed, lines their run never reached replaced by `;`, which must print the same checksum. |
| `reduce.py` | Source | The reducer: a kept failure shrunk by cvise while it fails the same way. |
| `triage.py` | Source | Triage: whose fault a kept failure is, in one of four piles. |
| `findings.py` | Source | From triaged failures to `DifferentialFindings.txt`'s entries and `Differential.txt`'s cases. |
| `known.txt` | Source | Refusals the compiler's pages already list as not supported, which triage counts against their item. |
| `patterns.txt` | Source | Refusals already a finding, by their first error, written by `findings.py mark -pattern`. |
| `avr_stdout.h` | Source | The AVR's output (UART0, which simavr prints) and end, given to avr-gcc by `-include`, so a program cvise has stripped of `platform_generic.h`'s AVR branches still prints its checksum on simavr; and, for C++, `new` and `delete` from `malloc` and `free`. |
| `avr_std/utility`, `avr_std/initializer_list` | Source | What `cppgen.py`'s programs use of C++'s library (`std::move`, `std::forward`, `std::initializer_list`), which avr-g++ lacks, found by `-I` in `triage.py`'s and `reduce.py`'s AVR builds, so set g's reductions are checked on the AVR's 16 bit int too. |
| `int16_limits.h` | Source | `<limits.h>` with a 16 bit int's limits, for `triage.py`'s and `reduce.py`'s native build that Csmith's `safe_math.h` takes the W65C816's branches in. |
| `platform_generic.h` | Source | Ours, in place of Csmith's: prints the checksum the same way under g++, avr-gcc and Libc65. |

## What it needs

- `csmith` and `libcsmith-dev` (Csmith 2.3.0, Ubuntu's packages): the generator and its runtime headers.  The headers
  (`csmith.h`, `random_inc.h`, `safe_math.h`) aren't in the repository: each run copies them from
  `/usr/include/csmith` and changes `char* vname` to `const char*` (a string literal isn't a `char*` in C++11).
- `gcc` and `g++` with `-m32` (`gcc-multilib`, `g++-multilib`).
- For set `g`: `clang++-18` (a reference beside g++), and the 32 bit sanitizers' runtimes as below.
- For `reduce.py`: `cvise` (2.10.0), `clang-18`, the 32 bit sanitizers' runtimes (`lib32ubsan1`, `lib32asan8`), and
  `gcc-avr`, `avr-libc` and `simavr` (for a W65C816 difference).
- For `triage.py`: `clang-18` and the sanitizers as above, and `gcc-avr`, `avr-libc` and `simavr` (an int of 16 bits
  to compare the W65C816 with).
- A TestCppCompiler65Lib binary, Release x64, built in a private build folder from the commit to be tested.

## Running it

```sh
python3 Tests/TestCppCompiler65Lib/Differential/difftest.py -exe <build>/TestCppCompiler65Lib -seeds 1-300
```

| Option | Default | Is |
| --- | --- | --- |
| `-exe` | | The TestCppCompiler65Lib binary. |
| `-root` | this checkout's parent | The folder holding `CommonLibraries` and `HCP65` the binary was built from. |
| `-runs` | `~/CodaphelaDiff/runs` | Where each run's folder is made. |
| `-seeds` | `1-100` | Csmith's seeds, first-last. |
| `-sets` | `a,b` | Option sets: `a` is everything Csmith writes, generated for a 16 bit int; `b` leaves out bit-fields, unions, volatiles and packed structs; `g` is `cppgen.py`'s programs (C++ only, its seeds from `-seeds`). |
| `-langs` | `c,cpp` | Each seed as C (`gcc -std=c99`) and as C++ (`--lang-cpp --cpp11`, `g++ -std=c++14`). |
| `-jobs` | 12 | Programs in flight at once. |
| `-steps` | 20 | Millions of steps a program may run on a target. |
| `-slow` | 0.1 | Seconds a program may run natively at `-O0`; a slower one is dropped. |
| `-min-free` | 50 | GB that must be free where the run goes, or it doesn't start. |
| `-commit` | `git rev-parse` of CommonLibraries and HCP65 | The commits the binary was built from, where `-root` has no git. |
| `-hours` | | Start no program after this many hours.  With it, `-seeds` may be open, `10001-`: the seeds run until then. |
| `-gen-hours` | | Then `cppgen.py`'s programs, set `g`, for this many hours more (question 26). |
| `-gen-seeds` | `1-` | `cppgen.py`'s seeds for `-gen-hours`. |

Each program is generated, then checked with `-pedantic-errors` (most of Csmith's output fails and is dropped as not
valid), built `-m32` at `-O0` and `-O2` and run (both must print the same checksum), then built and run on both
targets by one TestCppCompiler65Lib process, so a compiler crash costs only that program.  A program of set `g` is also
built with UBSan, ASan and `-fno-elide-constructors` and run (`native sanitizers` if it stops or prints another
checksum; the first five a run are kept, as the generator's faults), and one with `try`, `throw` or `catch` is built
by this compiler with exceptions.  The run works in its own copy
of the test's folder, never in the shared one.

## What a run leaves

`~/CodaphelaDiff/runs/<date>-<n>/`:

- `summary.csv`: a row per program: its seed, set and language, its outcome (`agrees`, `failed`, `not valid`,
  `native failed`, `native slow`, `native O0 != O2`, `not generated`), whether it was kept, and per target the
  outcome (`agrees`, `differs`, `refused`, `unfinished`, `stopped`, `bad stores`, `no checksum`, `crashed`,
  `timeout compiling`, `timeout running`, `not run`, `slow`), checksum, steps, compile time and first error.  `slow` is
  a compile of over 60 s (`difftest.py`'s `SLOW_COMPILE`) where the target would have agreed or refused: a failure, as
  two nights' 117,706 programs compiled in 3.9 s or less but for finding 44's (DifferentialTestingPlan.txt step 13).  A
  process stopped after 600 s (`RUNNER_TIMEOUT`, both targets) is a timeout for the target it was in, compiling or
  running, and `not run` for one it hadn't begun (`timeout` from a runner that doesn't say).
- `report.txt`: the programs by outcome, the failures, the refusals counted by first error, where the time went and
  the disk used.  `run.json`: the options, the commit and Csmith's version.
- `failures/<set>-<lang>-<seed>/`: the program and `outcome.json` (both targets' consoles, errors and counts, and the
  commit).  Every failure but a refusal keeps one; a refusal keeps one only for the first program of each first error
  in the run.  A program that agrees keeps nothing: its seed, set and language make it again.  Triage, the reducer,
  the night's trace and `findings.py mark` add `triage.json`, `reduced.cpp` and `reduce.json`, `trace.json` and
  `finding.json`.

## A night's run

```sh
python3 Tests/TestCppCompiler65Lib/Differential/night.py
```

Run it when the day's work is committed: it tests what is committed (`git archive HEAD` of CommonLibraries, and of
HCP65's `Libraries` and this suite), never the checkouts' uncommitted changes, and touches nothing in the
repositories.  In order:

1. It doesn't start with less than `-min-free` GB free in `~/CodaphelaDiff`, or while another night's run is going
   (`~/CodaphelaDiff/night/lock` names a live process).
2. The snapshot goes in `~/CodaphelaDiff/night/<date>-<time>/src`, and its TestCppCompiler65Lib is built Release x64
   beside it.
3. `difftest.py` runs for `-hours`, from the seed after the last night's (`~/CodaphelaDiff/night/next_seed`; 10001
   the first time), then `cppgen.py`'s programs for `-gen-hours` from the seed after its last night's
   (`next_gen_seed`; 1 the first time), into `~/CodaphelaDiff/runs/<date>-<n>` as above.  Then `emi.py` for `-emi-hours` on that run's
   programs that agreed (EMI, below); its failures go in the run's `failures` with the rest.
4. `triage.py` on every kept failure, side by side.  Then `trace.py` on each failure of set `g` that differs (on the
   65C64 if it differs there, for at most `-trace-hours`; question 29): its `trace.json` says where it first differs,
   and the shape of that statement (its numbers and its names' numbers left out) is its signature, so a group is one
   construct and a new fault's failures aren't counted against an older finding's.  Then each group of the compiler's
   failures (pile d) that is new, which no failure of any run is marked with an open finding for (`findings.py
   mark`), no open finding's pattern of `patterns.txt` matches and `known.txt` doesn't list, has its first failure
   reduced by `reduce.py` (an hour at most each, `-reduce-hours` in all) and triaged again.  A fixed finding's mark
   or pattern explains only a failure of a build without the fix: with the fix it is failing again, or a new fault
   with the same signature (wrong code's is little more than "differs" for a program that isn't traced), so it is
   reduced too, and the report says whose signature it has (DifferentialTestingPlan.txt question 20).
5. The morning's report, `night.txt` in the run's folder, also printed: the commit, what each phase took, the run's
   `report.txt` and `emi.txt`, the failures by pile, the fixed findings failing again (below), how many were traced,
   the new groups and how far each was reduced, the failures each pattern of `patterns.txt` counted against its
   finding (with their first errors, to see a pattern isn't too wide), and the disk used.
6. The snapshot and its build are deleted (`-keep` keeps them).  Logs: the run's `difftest.txt`, `emi-log.txt`,
   `triage.txt`, `trace.txt` (each traced failure's shape) and `reduce.txt`.

| Option | Default | Is |
| --- | --- | --- |
| `-hours` | 4 | Hours to start Csmith's programs in. |
| `-gen-hours` | 4 | Hours to start `cppgen.py`'s programs in, after Csmith's (question 26); 0 for none. |
| `-emi-hours` | 2 | Hours of EMI after the programs, added to `-hours` (DifferentialTestingPlan.txt question 23); 0 for none. |
| `-trace-hours` | 1 | Hours to trace set `g`'s failures in, at most (44 took 24 s at 6 jobs); 0 for none. |
| `-reduce-hours` | 2 | Hours to reduce the new groups in. |
| `-jobs` | 12 | Programs, triages and cvise's jobs at once. |
| `-steps` | 20 | Millions of steps a program may run on a target. |
| `-min-free` | 50 | GB that must be free to start. |
| `-seed`, `-gen-seed` | the next | Csmith's and `cppgen.py`'s first seeds, in place of `next_seed`'s and `next_gen_seed`'s. |
| `-work`, `-runs` | `~/CodaphelaDiff/night`, `~/CodaphelaDiff/runs` | Where the snapshot and the run go. |
| `-keep` | | Keep the snapshot and its build. |

Started from a terminal it ends with the terminal; to leave it running, start it with `nohup` (or in `tmux`):

```sh
nohup python3 Tests/TestCppCompiler65Lib/Differential/night.py > ~/CodaphelaDiff/night/last.txt 2>&1 &
```

In the morning, `cat ~/CodaphelaDiff/night/last.txt`, or the newest run's `night.txt`; then `findings.py list` on its
`failures` folder and `draft` for each new group.

## EMI

```sh
python3 Tests/TestCppCompiler65Lib/Differential/emi.py ~/CodaphelaDiff/runs/<run> -exe <build>/TestCppCompiler65Lib -root <folder> -hours 2
```

Equivalence modulo inputs (DifferentialTestingPlan.txt step 10; Le, Afshari and Su, PLDI 2014).  Each program of the
run that agreed on both targets and has `-min-lines` lines or more (200: shorter ones run every line) is made again
from its seed and checked to print the run's checksum, built natively by gcc `--coverage` at `-O0` and run, and gcov
says which lines never ran (question 22: gcc's coverage, not our line table, which in an optimised build has no lines
for code folded away).  A variant replaces some of those lines' statements by `;`: an expression statement, `break`,
`continue`, `goto` or `return`; never a declaration, a label or the head of an `if`, a loop or a `switch`.  Each
variant's lines are chosen with a probability of its own, 0.1 to 0.9, from a generator seeded with its name, so it can
be made again.  The run never reached those lines, so every variant means what the program meant for it.  A variant is
used only if gcc or g++ `-pedantic-errors` takes it and it prints the program's checksum natively at `-O0`; then this
compiler builds and runs it on both targets, and a target that doesn't agree is a failure, kept as `difftest.py` keeps
one: `failures/<set>-<lang>-<seed>-emi<k>`, with the variant `p<seed>e<k>.<lang>` (which `triage.py` and `reduce.py`
take), the program as made, `original.<lang>`, and `outcome.json` (its `emi` says the variant, its probability and the
lines replaced).  Every program gets a first variant, then a second, to `-variants` (50), until `-hours` have gone.  A
W65C816 run can take another path where `int` is 16 bits; such a variant's difference is the width's, and triage's
AVR check puts it in pile a.  It leaves `emi.csv` (a row a variant) and `emi.txt` (the counts) in the run's folder.

| Option | Default | Is |
| --- | --- | --- |
| `-exe`, `-root`, `-jobs`, `-steps`, `-commit` | | As `difftest.py`'s; `-commit` the run's if not given. |
| `-hours` | 2 | Start no variant after this many hours. |
| `-min-lines` | 200 | The shortest program, in Csmith's lines, to make variants of. |
| `-variants` | 50 | The most variants of one program. |

## Reducing a failure

```sh
python3 Tests/TestCppCompiler65Lib/Differential/reduce.py ~/CodaphelaDiff/runs/<run>/failures/<set>-<lang>-<seed> -exe <build>/TestCppCompiler65Lib
```

The program has the run's copy of Csmith's runtime put into it first, so cvise shrinks the runtime too and the result
stands alone.  The failure kept is the first target's that failed (`-target` to choose).  A smaller program is kept
only if it fails the same way on that target:

- refused: `-pedantic-errors` accepts it, clang's warnings below find nothing, and this compiler's first error is the
  same (in `difftest.py`'s `Message` form);
- `slow` or `timeout compiling` (a slow compile, DifferentialTestingPlan.txt step 13): valid as a refusal's, and the
  target's compile still going after 20 s (`REDUCE_SLOW`, question 43), whatever the program then does (it needn't
  run, nor keep its `main`).  The runner is stopped then and runs the program a million steps at most, and cvise's
  `--timeout` is 50 s, so a try takes at most about 20 s, not the 600 s of a run's process: as each step kept waits
  the whole limit, 90 s a try took g-cpp-98328 only from 732 lines to 303 in an hour.  A night still reports a
  compile only over 60 s, and triage tries a slow compile 90 s (`SLOW_TIMEOUT`);
- any other failure: it is valid as above; gcc at `-O0` and `-O2` and clang build it without the warnings that hide
  undefined behaviour (uninitialised, unsequenced, bounds, shifts, division by zero, falling off a function, printf's
  arguments) and run it to the same checksum; this compiler does the same as it did (for `differs`, prints another
  checksum); on the W65C816, built natively with a 16 bit `INT_MAX` it prints the same checksum (Csmith's sets), and for
  `differs` the AVR doesn't print the W65C816's while the program fits the AVR (its output `avr_stdout.h`'s, and set g's
  C++ library `avr_std`'s: a reduction otherwise drifts to a difference of the width, a `uint16_t` compared with a
  signed value, question 19, or set g's `int16_t` times 41, 2026-12-12-1's g-cpp-1020); and built with UBSan
  and ASan it runs clean.  Reducers make undefined behaviour from defined programs, so
  every test asks all of these.

Options: `-jobs` (12, cvise's `--n`), `-hours` (1: then the smallest program so far is kept), `-steps` (20 million),
`-root` and `-runtime` (the run's `runtime/csmith`).  It leaves `reduced.c` or `reduced.cpp` and `reduce.json` (the
target, the kind, sizes before and after, the time, cvise's last lines, and for a W65C816 difference the AVR's view of
the result) in the failure's folder, and deletes its
work folder.  If the program as it is fails the test, nothing is reduced and `reduce.json` says which check failed.

## Triage

```sh
python3 Tests/TestCppCompiler65Lib/Differential/triage.py ~/CodaphelaDiff/runs/<run>/failures/<set>-<lang>-<seed> -exe <build>/TestCppCompiler65Lib
```

It takes the reduced program if `reduce.py` has made one, else the one kept, and each target that failed (`-target`
for one).  The target is run again with this build first: a failure that has gone is put in no pile ("no longer
fails"; a reduced refusal, which usually has no `main`, counts as gone when the missing `_main` is its only error).
The rest go in the first pile that fits:

| Pile | Is | How it is told |
| --- | --- | --- |
| a | Not the compiler's: undefined or implementation-defined behaviour Csmith let through. | gcc's UBSan or ASan stops the program; or only the W65C816 differs and the AVR (avr-gcc, an int of 16 bits, on simavr) prints the W65C816's checksum, for the program as it is (through `avr_stdout.h`) or as it was kept, built at `-Os` (at `-O0` a program of a few hundred lines overflows the AVR's stack); or the program built natively with a 16 bit int's limits (`int16_limits.h`: Csmith's `safe_math.h` picks its branches by `INT_MAX`) prints the W65C816's checksum; or only the W65C816 hangs and the program built so doesn't finish in 10 s either; or the W65C816 refuses it and so does avr-gcc. |
| b | Not the compiler's: g++'s or clang's, or behaviour the sanitizers can't see (the order of a call's arguments). | gcc and clang at `-O0` and `-O2` don't print one checksum. |
| c | Doesn't fit the target. | Refused as too big ("Code is bigger than a bank", "Sections end past the limit", "The frame is too big"; asked before a, as avr-gcc's own limits would make it a), or `unfinished` and ending as g++ does with ten times the steps. |
| d | The compiler's. | The rest, and a slow compile (`slow` or `timeout compiling`) still over 60 s with this build, run 90 s and a million steps a try; a target the process didn't reach (`not run`) is asked that first, and judged as any other only if it compiles in time.  Each of the runner's four switches below is tried alone and then all together, and those that cure it (for a slow compile, make it 60 s or less) are named: the pass at fault.  A refusal whose first error `known.txt` lists is marked known, with the item it names. |

A program the sanitizers stop is still asked about the width of `int`, as the undefined behaviour needn't be why it
differs (a misaligned load changes nothing on the W65C816).  Where the AVR has the room to run it and prints something
other than the W65C816, it stays in pile a but is marked `LOOK`: `findings.py list` puts it first in the pile, and the
night's report names it.

A difference that comes from converting to a signed type that can't hold the value isn't pile a: the compiler keeps
the low bits as g++ does (`Docs/compiler/reference/conversions.md`), so it is the compiler's.  Options: `-steps`
(20 million), `-root`, `-runtime` and `-commit`, as `reduce.py`'s.  It leaves `triage.json` in the failure's folder
(per target: what it did then and now, the pile and why, the switches' outcomes; the native references) and prints a
line per target.

## Findings and regression cases

```sh
python3 Tests/TestCppCompiler65Lib/Differential/findings.py list [<failure or folder> ...]
python3 Tests/TestCppCompiler65Lib/Differential/findings.py mark <failure> <N> [-pattern <re>]
python3 Tests/TestCppCompiler65Lib/Differential/findings.py draft <failure>
python3 Tests/TestCppCompiler65Lib/Differential/findings.py case <failure> -name DiffNNName -finding N
```

- `list`: every kept failure (in the folders named, or that hold them; `~/CodaphelaDiff/runs/*/failures` if none),
  the compiler's (pile d) and those not yet triaged first, grouped by target, outcome, pile and first error (or the
  switches that cure it), worst first: crashes, wrong code, valid code refused, hangs or slow compiles.  A group is "finding N" if a
  failure of any run with its signature is marked so (or matches N's pattern), "new, or finding N failing again" if N
  is fixed and the group's build has the fix, else "new".  Then piles a to c, and the failures that have gone.
- A fixed finding is one whose entry in `DifferentialFindings.txt` has a "Since:" line (the last, unless a "Still
  open" line follows it); its commit is HCP65's if the line says "Since: <id> in HCP65", else CommonLibraries'.  A
  failure counted against it that still fails with a build that has that commit (triage's build, else the run's, in
  that repository; `git merge-base --is-ancestor`) is "FIXED in <commit>; failing again" (or, counted only by its
  signature or pattern, "failing again, or a new fault with its signature"), in `list`'s group
  and row and in the night's report; one whose build git doesn't know (a commit rewritten by a rebase) is "git can't
  tell".  A failure from a build older than the fix is just the finding's.
- `mark`: the failure is finding N's (`finding.json` in its folder), so `list` names it, and others like it.  One
  fault can refuse programs with messages whose argument lists differ, each its own group; `-pattern` takes a Python
  regular expression for them, checked against the failure's own first error and kept in `patterns.txt` with N and
  the failure's language.  A failure in that language whose first error matches is then finding N's in `list` (its
  row says "by its pattern") and to `night.py`, which neither reduces nor reports it as new.  `mark` lists what the
  pattern matches, to see it isn't too wide.
- `draft`: a finding's entry, laid out as `Libraries/CppCompilerLib/DifferentialFindings.txt`'s, from the failure's
  `outcome.json`, `reduce.json` and `triage.json`, with the title and the cause left to write.  Findings are written
  by hand and shown worst first; none is fixed unasked.
- `case`: a fixed finding's regression case, for `Conformance/Clauses/Differential.txt`: the program (the runtime put
  in, if it isn't reduced) with each `printf` made `CasePrint`, which folds the format's text and its arguments into a
  32 bit number, and a `main` that calls the program's and returns 7 bits of the fold.  It is the same natively and
  on both targets for a program that doesn't depend on the width of int, and `case` checks g++ `-std=c++14
  -pedantic-errors` returns it at `-m32` and `-m64`, as `clauses.py check` will.  A program that isn't C++ g++ takes,
  or that has no `main` (a reduced refusal), is made a case by hand.  It prints the `###` line and the source; run
  `clauses.py check` and `header` after adding it.

## The runner

`difftest.py` drives TestCppCompiler65Lib's `TEST_CPP_DIFFERENTIAL` switch (`TestCPPConformance.cpp`), which can also be
run alone, from a copy of `Tests/TestCppCompiler65Lib/TestCppCompiler65Lib`:

| Variable | Is |
| --- | --- |
| `TEST_CPP_DIFFERENTIAL` | The program; a `.c` file is built with C's conversions (`CCPPCompileOptions::mbCConversions`). |
| `TEST_CPP_DIFFERENTIAL_TARGETS` | `W65C816`, `65C64` or both (the default). |
| `TEST_CPP_DIFFERENTIAL_INCLUDE` | A directory for the program's includes (the run's copy of Csmith's runtime). |
| `TEST_CPP_DIFFERENTIAL_STEPS` | Millions of steps on a target; 20 if not given. |
| `TEST_CPP_DIFFERENTIAL_EXCEPTIONS` | Built with exceptions (step 11c); `difftest.py` sets it for a program with `try`, `throw` or `catch`. |
| `TEST_CPP_DIFFERENTIAL_NO_OPTIMISE`, `_NO_INLINE` | Triage: the optimiser's passes, or inlining, off. |
| `TEST_PROJECT65_STACK_ARGUMENTS`, `TEST_PROJECT65_NO_TAIL_CALLS` | Triage: as the 65 suites' switches. |

As each target's compile and run begins it writes `differential: <target> compiling` or `running` on stderr,
flushed, so a process stopped for its time says where it was (`difftest.Outcome`).  It prints a line of JSON per
target: `how` (`refused`, `ended`, `stopped` or `unfinished`), `compile_s`, `bytes` (the
output's segments; the W65C816's leave out Garth Wilson's maths tables, which the runner loads above the heap at the
addresses `Libc65/MathTables/MathTablesLoaded.asm` gives, as the HCP65's kernal maps them outside a program: so the
program has the 448 KB below the heap, 256 KB more; DifferentialTestingPlan.txt step 14), `steps`, `status` (what main returned), `bad_accesses`, `frame_writes` (the W65C816's
stores into a caller's frame), `console` and `errors`.  Libc65's `stdio.cpp`, `host.cpp` and `math.cpp` and its library
units are linked only if the program uses them.  A global the program never uses is kept, with its constructor
(`CCPPCompileOptions::mbKeepUnusedObjects`, which the HCP65's builds leave off: CppParserTodo.txt question 12), as C++
requires; dropping it would make a program differ from gcc's, and a reduction drift to one (DifferentialTestingPlan.txt
question 40).

## Our generator

```sh
python3 Tests/TestCppCompiler65Lib/Differential/cppgen.py -seed 7 [-features all|none|<list>] [-show-features]
python3 -m unittest test_cppgen    # from this folder
```

`cppgen.py` writes a C++14 program from a seed (DifferentialTestingPlan.txt step 11): classes with constructors and
destructors, single, multiple and virtual inheritance, virtual calls, overloads, user conversions (converting
constructors, `operator uint32_t`, and conversion functions returning a member's class as `M&`, `M&&` or `M`, in
calls and declarations), references, default arguments, enums and operators (11a); class and function templates,
partial ordering, perfect forwarding, variadic templates, member pointers, lambdas, range-based for, `new` and
`delete`, and `constexpr` checked by `static_assert` (11b); and exceptions thrown through frames that destroy their
objects, caught by reference, by a base and by value, and rethrown (11c).  Each seed chooses its features at random
(swarm testing); `-features` names them.
Its checksum is the same on any target because it is written so:

- every operation is on `uint32_t` or `uint64_t`, its operands cast first, so int's width never shows;
- at most one operand of an operator or a call has a side effect, so the order of evaluation never shows;
- copy and move constructors log nothing, and an object that may be a copy elided (one returned by value, a
  temporary passed by value, a thrown exception) adds its destructor's value to a sum, whose order doesn't count;
- each call of an overload set has an argument matching one candidate exactly, or by a derived-to-base conversion or
  a user conversion no int promotion takes part in, as its resolver (`Resolve`) decides.

A program of set `g` must agree under g++ at `-O0` and `-O2`, with the sanitizers and without copy elision; triage
and the reducer add clang++.  `test_cppgen.py` checks the resolver, that a seed makes one program, a few programs,
that `trace.py` leaves a program's checksum as it was (a reduced one's too) and the shapes it gives.

### Tracing a failure

```sh
python3 Tests/TestCppCompiler65Lib/Differential/trace.py ~/CodaphelaDiff/runs/<run>/failures/g-cpp-<seed> -exe <build>/TestCppCompiler65Lib -root <folder>
```

Every `Mix` the program makes once `main` has begun is printed with the line it is called from, natively (g++
`-m32`) and on `-target` (the 65C64 by default; a set `g` program differs on both targets alike when the front end is
at fault), and the first that differs is shown with its line: a call that chose another function, a branch taken the
other way.  Then the checksum's terms at the start of `main` and at its end (`g_sum`'s order doesn't count, so only
its total is shown).  It builds the program twice, where cvise builds each try six ways, so it is the first thing to
run on a failure; findings 10 to 13 were found so.  Last it gives the difference's shape, the statement with its
numbers and its names' numbers left out (`ov#(K#(N))`), or `did not end`, `a Mix missing`, `an extra Mix`, `the
term <name>`, `before main` or `ends early`: what `night.py` keeps in a failure's `trace.json` and `findings.py` groups
by.  A reduced program (cvise lays it out its own way, and may have taken out `platform_main_begin`, when it is
traced from `main`'s start) is traced in place of the original.  It works in a temporary folder (`-work` keeps one,
with its copy of the test folder, for the next trace) and writes nothing in the failure's.  Options: `-steps` (400
million: printing is slow) and `-root`, as `difftest.py`'s.
