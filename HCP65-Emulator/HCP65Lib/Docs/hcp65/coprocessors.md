# Coprocessor Programs

<!-- cpp
#include <stddef.h>
#include "Coprocessor/Coproc.h"
#include "User/HCP65User.h"
#include "User/HCP65CoprocessorBoard.h"
#define SQUARES_ID			0x51535153
#define SQUARES_VERSION		1
#define SQUARES_COUNT		64
#define SQUARES_RUN			1
#define SQUARES_TICKS		(KERNAL_DEVICE_TICKS_PER_SECOND * 4)
struct SSquaresJob
{
	SCoprocJobHeader	sHeader;
	uint16				uiCount;
	uint16				uiReserved;
	int32				aiValues[SQUARES_COUNT];
};
extern "C" SSquaresJob	CoprocJob;
CCoprocessor			cCoprocessor;
int32					aiValues[SQUARES_COUNT];
uint16					uiCount;
-->

A [Coprocessor Board](devices.md#the-coprocessor-board) has up to four W65C816s, each with 1MB of
its own.  A coprocessor runs a **coprocessor program**: a program built for it alone, which a program
on the main processor (its **host**) loads from the SD card, gives jobs and collects the results of.
HCP65/Coprocessor, in `HCP65/Coprocessor`, is what a coprocessor program is built on, as a program on
the main processor is built on HCP65/User.

## The program

A coprocessor program's project lists, in this order:

| Unit | What it is |
|---|---|
| `CoprocVectors.asm` | Its vectors and its header, at `$00:FFC0`, where the host reads it ([`SCoprocessorHeader`]). |
| `CoprocStart.asm` | Its start up, its exit and `CoprocDone`. |
| `CoprocJob.cpp` | The job loop's helpers, `CoprocWaitForJob` and `CoprocFinishJob`. |
| `CoprocMathTables.asm` | Only if it uses the maths tables (below). |
| Its own units | `main` and the job block. |

It is linked as a coprocessor program (the `Coprocessor` link output, or `hcp65build -coprocessor`:
[Building](../compiler/building.md)) into a `.cop` file, which goes on the card beside its host.  It
has no kernal under it: it may use the compiler's runtime, `string.h`, `math.h` and the heap, but
nothing that calls the kernal, so no `stdio.h` or files ([Libc65](../compiler/libc65.md#on-a-coprocessor));
a call to one doesn't link, and the link names the unit that made it.

| Its memory | What is there |
|---|---|
| `$00:0100` | The direct page. |
| below `$00:EFFF` | The stack. |
| `$00:FF00` to `$00:FFFF` | The vectors' stubs, the header and the vectors. |
| from `$01:0000` | Its code and data, then the heap to `$0E:FFFF`. |
| `$0B:0000` to `$0E:FFFF` | The maths tables, when it uses them (the heap then ends at `$0A:FFFF`). |
| `$0F:FFFF` | Reading or writing it tells the main processor (`CoprocDone`). |

## The job block

The program and its host share a header that declares the **job block**: a struct that starts with a
[`SCoprocJobHeader`], then the job's inputs and results.  Both are built by the same compiler for the
same processor, so both lay it out the same.  The header gives it an ID and a layout version, which
change when the struct does:

```{.cpp .no-check}
#define SQUARES_ID			0x51535153	//"SQSQ".
#define SQUARES_VERSION		1
#define SQUARES_COUNT		64
#define SQUARES_RUN			1			//The program's own commands.

struct SSquaresJob
{
	SCoprocJobHeader	sHeader;
	uint16				uiCount;
	uint16				uiReserved;
	int32				aiValues[SQUARES_COUNT];
};
```

A pointer in the job block, to memory of the coprocessor's, is a [`CCoprocPointer`]: in the program it
is a `T*`, and in the host a coprocessor address the host reads through
([`CCoprocessor::Read`] with its `GetAddress`).  It is four bytes on both sides.

## The job loop

The program defines the job block as the global `CoprocJob`, `extern "C"` so the header finds it, and
sets its ID, version and size in its initialiser.  Its `main` is a loop: `CoprocWaitForJob` waits
until the host has given it a job and returns the command, and `CoprocFinishJob` says how it went
and tells the main processor:

```{.cpp .no-check}
extern "C" SSquaresJob	CoprocJob;
SSquaresJob				CoprocJob = { { SQUARES_ID, SQUARES_VERSION, 0, sizeof(SSquaresJob), 0, COPROCESSOR_JOB_IDLE, 0, 0 } };
```

```cpp
int main(void)
{
	uint16	i;

	for (;;)
	{
		if (CoprocWaitForJob(&CoprocJob.sHeader) != SQUARES_RUN)
		{
			CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_FAILED, 1);
			continue;
		}
		for (i = 0; i < CoprocJob.uiCount; i++)
		{
			CoprocJob.aiValues[i] = CoprocJob.aiValues[i] * CoprocJob.aiValues[i];
		}
		CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_DONE, 0);
	}
	return 0;
}
```

The program stays loaded between jobs, so its globals and its heap keep what they had.  Start up sets
the program's globals and clears the rest before `main`, then tells the host it is ready; the host
writes the first job after that.  If `main` returns, or the program calls [`exit`] or [`abort`], or an
[`assert`] fails, the job it was doing fails with the error [`COPROCESSOR_JOB_EXITED`] and the program
has ended: the host loads it again.  An interrupt it has no handler for (a `BRK`, say) fails the job
with [`COPROCESSOR_JOB_TRAPPED`].

## The host

The host has a coprocessor allocated with HCP65/User's [`CCoprocessor`] (it links `UserCoprocessor.cpp`) and
loads the program.  [`CCoprocessor::Allocate`] gives it one nobody is using, or as many as it has an array for, or
none: [`KERNAL_DEVICE_IN_USE`] if too few are free, [`KERNAL_DEVICE_NOT_FOUND`] if the machine hasn't so many.
[`CCoprocessor::Load`] has the driver load the `.cop`, runs it until it is ready and checks its job block's ID,
version and size against the host's own copy of the header, so a host never gives jobs to a program built against
another layout.  Then, for each job, the host writes the inputs into the job block, starts it, waits for it to finish
and reads the results:

```cpp
if ((CCoprocessor::Allocate(&cCoprocessor, 1) != KERNAL_DEVICE_SUCCESS) ||
	(cCoprocessor.Load("\\squares.cop", SQUARES_ID, SQUARES_VERSION, sizeof(SSquaresJob), SQUARES_TICKS) != KERNAL_DEVICE_SUCCESS))
{
	return;
}
cCoprocessor.WriteJob(offsetof(SSquaresJob, uiCount), &uiCount, sizeof(uiCount));
cCoprocessor.WriteJob(offsetof(SSquaresJob, aiValues), aiValues, sizeof(aiValues));
if ((cCoprocessor.Start(SQUARES_RUN) == KERNAL_DEVICE_SUCCESS) && (cCoprocessor.Finish(SQUARES_TICKS) == KERNAL_DEVICE_SUCCESS))
{
	cCoprocessor.ReadJob(offsetof(SSquaresJob, aiValues), aiValues, sizeof(aiValues));
}
cCoprocessor.Close();
```

[`CCoprocessor::Finish`] waits, then stops the coprocessor so its memory is the host's to read.  It
gives [`COPROCESSOR_JOB_FAILED_RESULT`] for a job that failed ([`CCoprocessor::GetError`] says why),
or [`KERNAL_DEVICE_TIMEOUT`] for one that didn't finish in time.

Instead of reading the results, the host can map the stopped coprocessor's memory into its own with
[`CCoprocessor::Map`] and read them in place.  They are at the address it gives plus
[`CCoprocessor::GetJob`] (and a [`CCoprocPointer`]'s `GetAddress`).  The host calls
[`CCoprocessor::Unmap`] before it starts the next job.

[`CCoprocessor::Load`] gives:

- [`KERNAL_DEVICE_NOT_FOUND`] for a file that isn't there;
- [`KERNAL_DEVICE_BAD_ARGUMENT`] for one that isn't a coprocessor program;
- [`COPROCESSOR_NOT_STARTED`] for a program that didn't say it was ready (it exited or trapped
  starting);
- [`COPROCESSOR_WRONG_PROGRAM`] for one whose job block isn't the one asked for.

Each coprocessor has its own [`CCoprocessor`]; several run side by side when each is started before
any is finished.  Closing it, or the host ending, resets the coprocessor.

## The maths tables

A coprocessor program's multiplies and its `float` and `double` read Garth Wilson's maths tables, as a
host's do.  A program that uses them is built with them and lists `CoprocMathTables.asm`, which gives
them the addresses a host's code uses (a coprocessor's 1MB repeats every 16 banks, so `$FB0000` is
its `$0B:0000`) and sets [`COPROCESSOR_FLAG_MATH_TABLES`] in its header.  When it is loaded the
driver copies the tables into banks `$0B` to `$0E` of its memory.  Its code, data and heap end below
them; the link refuses a program that reaches them.

## Starting one

In the IDE, File, New, Project... and **Coprocessor program** makes a coprocessor program and its host
from `HCP65/Templates/Coprocessor`, named as you choose ([New projects](../ide/templates.md#new-projects)):
named Mandel, it is `Mandel.hcp65workspace`, the solutions `Mandel` and `Host`, and the job block
`MandelJob.h`.  The template itself builds as it is: open `Squares.hcp65workspace`, or build it with
`hcp65build Squares.hcp65workspace`.

It is two solutions, because each solution builds one program: `Squares` builds `squares.cop` (the
example above), and `Host` builds `host.exe`, which loads it.  `SquaresJob.h`, beside them, is the job
block both include.  Host's project references Squares's project (a `<ProjectReference>`), so a
workspace build builds `squares.cop` first ([Solutions](../ide/solutions.md)).  Host's run
configuration debugs both on the emulator's Coprocessor machine with F5, from a card made from the blank
image with the kernal, `COPROC.DRV` and both programs on it; build `Boot`, `Kernal` and
`Drivers/CoprocessorBoard` (Release) once first.  Give the job block an ID of its own: New Project renames
`SQUARES_ID` (to `MANDEL_ID`) but keeps its value, `"SQSQ"`.

## Debugging

Open the host's and the program's solutions in one workspace and debug the host on a machine with a
Coprocessor Board (the emulator's `Machines/Coprocessor.xml`, with two coprocessors).

A breakpoint in the program's source stops the whole machine when a coprocessor running the program
reaches it.  The IDE's Processors window chooses which processor its windows show
([Debugging a coprocessor program](../ide/debugging.md#debugging-a-coprocessor-program)).

A data breakpoint made while a coprocessor is chosen watches that coprocessor's memory.  It stops when
the coprocessor writes it, or when the host writes it through the board's window.

Profile counts the program on each coprocessor running it, beside the host, into the program's own
project's profile ([Profiling](../ide/profiling.md)).

The driver tells the emulator each program it loads, and each unit that had a program when it resets
it ([`KernalDebugCoprocessor`]).  With no debugger connected, each costs a `WDM`.

## Examples

TestHCP65Lib's `Programs` folder has the programs its tests run: `CoprocTest` (a resident matrix
multiply over a band of rows), `CoprocMaths` (floats and the maths tables), `CoprocStdio` (a program that
calls [`printf`], whose link must fail), and the hosts `CoprocHost`, `CoprocMatrix`, which splits a multiply across four
coprocessors, `CoprocShare`, several programs sharing the Coprocessor Boards, and `CoprocKernal`, whose driver uses a
coprocessor through the kernal.
