#include <stdlib.h>
#include <string.h>
#include "BaseLib/PointerFunctions.h"
#include "BaseLib/ConstructorCall.h"
#include "BaseLib/FileUtil.h"
#include "BaseLib/ArrayChars.h"
#include "CppCompilerLib/CPPUnit.h"
#include "CppCompiler65Lib/CPP65Builder.h"
#include "TestLib/Assert.h"
#include "TestLibc65Context.h"


#define TEST_LIBC65_DIRECTORY		".." _FS_ ".." _FS_ ".." _FS_ "Libraries" _FS_ "Libc65"
#define TEST_LIBC65_LIBRARIES		".." _FS_ ".." _FS_ ".." _FS_ ".." _FS_ "CommonLibraries" _FS_ "Libraries"


//The W65C816 runs more instructions for the same C++ (a 16 bit int, soft float in C++ rather than softfloat65C64.asm):
//its runs may take this many times the 65C64's instructions.
#define TEST_LIBC65_816_INSTRUCTIONS	400


CCPPTarget*	gpcTestLibc65Target = TestTarget65C64();


//////////////////////////////////////////////////////////////////////////
//
// The full path of szRelative (to this test's directory).
//
//////////////////////////////////////////////////////////////////////////
static void TestLibc65FullPath(CChars* pszDirectory, const char* szRelative)
{
	CFileUtil	cFileUtil;

	pszDirectory->Init(szRelative);
	cFileUtil.FullPath(pszDirectory);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether szUnit is 65C64 assembly (.asm).
//
//////////////////////////////////////////////////////////////////////////
static bool TestLibc65IsAssembly(const char* szUnit)
{
	const char*	szDot;

	szDot = strrchr(szUnit, '.');
	return szDot && (strcmp(szDot, ".asm") == 0);
}


//////////////////////////////////////////////////////////////////////////
//
// The W65C816's unit for a 65C64 assembly unit: X<szSuffix> (XW65C816.asm or XW65C816_16.asm) for X.asm when there is
// one (in szDirectory), else empty.
//
//////////////////////////////////////////////////////////////////////////
static void TestLibc65Unit816(const char* szDirectory, const char* szUnit, const char* szSuffix, CChars* pszUnit)
{
	CChars		szPath;
	CFileUtil	cFileUtil;

	pszUnit->Init();
	pszUnit->Append(szUnit, (size)(strrchr(szUnit, '.') - szUnit));
	if (pszUnit->EndsWith("65C64"))
	{
		pszUnit->RemoveFromEnd(5);  //stringW65C816.asm for string65C64.asm.
	}
	pszUnit->Append(szSuffix);
	szPath.Init(szDirectory);
	szPath.Append(_FS_);
	szPath.Append(*pszUnit);
	if (!cFileUtil.Exists(szPath.Text()))
	{
		pszUnit->Kill();
		pszUnit->Init();
	}
	szPath.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Compiles szSource and the Libc65 units (file names in HCP65/Libraries/Libc65, NULL terminated) and links
// the start up and szSource with the Libc65 units as a library (a unit is linked when something needs it).
// BaseLib's TrueMallocator.cpp, which malloc uses, is in the library too, and on the W65C816 its BankMallocator.cpp
// and Libc65's stdlibW65C816.asm (the heap's kernal call).
// Loads the program at reset.  On the W65C816 a unit in 65C64 assembly (X.asm) is its W65C816 assembly (XW65C816.asm,
// and XW65C816_16.asm) when there is some, else left out: their .cpp units have the other functions for it.  The labels in szStubs (space separated, sorted) must be exactly the ones
// used but defined by no linked unit; the linker makes each a stp so a call to one stops the program.
// szAssembly, if not NULL, is a unit of the target's assembly linked with the program: an interrupt handler
// (TestInterrupt, which the 65C64's level interrupt vector is set to; on the W65C816 it sets its own vector) that
// counts in _guiInterrupts (see TestLibc65RunInterrupted).
//
//////////////////////////////////////////////////////////////////////////
bool TestLibc65Begin(STestLibc65Run* psRun, const char** aszUnits, const char* szStubs, const char* szSource, const char* szAssembly)
{
	CCPP65Builder	cBuilder;
	CChars			szLibc65;
	CChars			szLibraries;
	CChars			szBaseLib;
	CChars			szMissing;
	CChars			szUnit;
	size			i;
	size			j;
	bool			bResult;
	int64			lliHandler;
	int64			lliCount;
	const char*		aszSuffixes[] = { "W65C816.asm", "W65C816_16.asm", NULL };

	TestLibc65FullPath(&szLibc65, TEST_LIBC65_DIRECTORY);
	TestLibc65FullPath(&szLibraries, TEST_LIBC65_LIBRARIES);
	cBuilder.Init();
	cBuilder.SetTarget(gpcTestLibc65Target);
	cBuilder.AddIncludeDirectory(szLibc65.Text(), false, true);
	cBuilder.AddIncludeDirectory(szLibraries.Text(), true, false);

	bResult = cBuilder.AddStartUp();
	bResult &= cBuilder.AddSource("Test.cpp", szSource);
	if (szAssembly)
	{
		bResult &= cBuilder.AddAssembly("Interrupt.asm", szAssembly);
	}
	for (i = 0; aszUnits[i]; i++)
	{
		if ((gpcTestLibc65Target == TestTarget65C64()) || !TestLibc65IsAssembly(aszUnits[i]))
		{
			cBuilder.AddUnit("Libc65", szLibc65.Text(), aszUnits[i], true);
		}
		else
		{
			//The W65C816's own assembly for the unit, and with 16 bit counts, if it has some.
			for (j = 0; aszSuffixes[j]; j++)
			{
				TestLibc65Unit816(szLibc65.Text(), aszUnits[i], aszSuffixes[j], &szUnit);
				if (!szUnit.Empty())
				{
					cBuilder.AddUnit("Libc65", szLibc65.Text(), szUnit.Text(), true);
				}
				szUnit.Kill();
			}
		}
	}
	cBuilder.AddMathTables(szLibc65.Text());
	TestLibc65FullPath(&szBaseLib, TEST_LIBC65_LIBRARIES _FS_ "BaseLib");
	cBuilder.AddUnit("BaseLib", szBaseLib.Text(), "TrueMallocator.cpp", true);
	if (gpcTestLibc65Target == TestTargetW65C816())
	{
		cBuilder.AddUnit("BaseLib", szBaseLib.Text(), "BankMallocator.cpp", true);
		cBuilder.AddUnit("Libc65", szLibc65.Text(), "stdlibW65C816.asm", true);
	}
	szBaseLib.Kill();
	bResult &= cBuilder.Link();
	AssertString("", cBuilder.GetErrors());

	//What is used but written by no linked unit.
	szMissing.Init();
	cBuilder.GetMissingNames(&szMissing);
	AssertString(szStubs, szMissing.Text());

	psRun->pcMemory = NULL;
	psRun->bHostFiles = false;
	psRun->uiInterruptCount = 0;
	lliHandler = 0;
	lliCount = 0;
	if (szAssembly)
	{
		bResult &= cBuilder.GetSymbol("TestInterrupt", &lliHandler) && cBuilder.GetSymbol("_guiInterrupts", &lliCount);
		AssertTrue(bResult);
	}
	if (bResult)
	{
		psRun->pcMemory = NewMalloc<CAsm65Memory>();
		psRun->pcMemory->Init();
		if (gpcTestLibc65Target == TestTargetW65C816())
		{
			psRun->pcMemory->Load(cBuilder.GetOutput());
			psRun->pcMemory->InitFast65816(&psRun->cMPUW65C816);
			psRun->cMPUW65C816.Reset();
		}
		else
		{
			psRun->pcMemory->LoadProgram(cBuilder.GetOutput(), CPP65_PROGRAM_ADDRESS);
			if (szAssembly)
			{
				psRun->pcMemory->SetLong(VECTOR_65C64_BASE + 4 * VECTOR_65C64_LEVEL, (uint32)lliHandler);
			}
			psRun->pcMemory->InitFast65C64(&psRun->cMPU);
			psRun->cMPU.Reset();
		}
		psRun->uiInterruptCount = (uint32)lliCount;
	}

	szMissing.Kill();
	cBuilder.Kill();
	szLibraries.Kill();
	szLibc65.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs until the processor stops.  Returns false if it did not stop within uiMaxInstructions or main did
// not return with the stack where it started.
//
//////////////////////////////////////////////////////////////////////////
bool TestLibc65Run(STestLibc65Run* psRun, size uiMaxInstructions)
{
	if (TestLibc65RunToStop(psRun, uiMaxInstructions))
	{
		if (gpcTestLibc65Target == TestTargetW65C816())
		{
			return psRun->cMPUW65C816.GetS() == TestTargetW65C816()->GetStackTop();
		}
		return psRun->cMPU.GetS() == CPP65_STACK_TOP;
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs until the processor stops, wherever the stack is (exit stops the program from inside a call).
// Returns false if it did not stop within uiMaxInstructions.
//
//////////////////////////////////////////////////////////////////////////
bool TestLibc65RunToStop(STestLibc65Run* psRun, size uiMaxInstructions)
{
	if (gpcTestLibc65Target == TestTargetW65C816())
	{
		uiMaxInstructions = (uiMaxInstructions > SIZE_MAX / TEST_LIBC65_816_INSTRUCTIONS) ? SIZE_MAX : uiMaxInstructions * TEST_LIBC65_816_INSTRUCTIONS;
		psRun->cMPUW65C816.Run(uiMaxInstructions);
		return psRun->cMPUW65C816.IsStopped();
	}
	psRun->cMPU.Run(uiMaxInstructions);
	return psRun->cMPU.IsStopped();
}


//////////////////////////////////////////////////////////////////////////
//
// Runs until the processor stops, as TestLibc65Run, with the interrupt line
// (the 65C64's level interrupt, the W65C816's IRQB) raised again and again:
// from 1 to 16 instructions after the handler last counted (a 16 bit count
// at uiInterruptCount), till it counts again.  So interrupts come at every
// point of the program, as often as a handler could.  *puiRaised is the
// times it was raised.
//
//////////////////////////////////////////////////////////////////////////
bool TestLibc65RunInterrupted(STestLibc65Run* psRun, size uiMaxInstructions, size* puiRaised)
{
	size	i;
	size	uiGap;
	size	uiSince;
	uint32	uiRandom;
	uint16	uiCount;
	bool	bRaised;
	bool	bStepped;

	*puiRaised = 0;
	if (!psRun->pcMemory || (psRun->uiInterruptCount == 0))
	{
		return false;
	}
	if (gpcTestLibc65Target == TestTargetW65C816())
	{
		uiMaxInstructions = (uiMaxInstructions > SIZE_MAX / TEST_LIBC65_816_INSTRUCTIONS) ? SIZE_MAX : uiMaxInstructions * TEST_LIBC65_816_INSTRUCTIONS;
	}
	uiRandom = 12345;
	uiGap = 1;
	uiSince = 0;
	bRaised = false;
	uiCount = psRun->pcMemory->GetWord(psRun->uiInterruptCount);
	for (i = 0; i < uiMaxInstructions; i++)
	{
		if (!bRaised && (uiSince >= uiGap))
		{
			bRaised = true;
			(*puiRaised)++;
		}
		if (gpcTestLibc65Target == TestTargetW65C816())
		{
			psRun->cMPUW65C816.SetIRQ(bRaised);
			bStepped = psRun->cMPUW65C816.Step();
		}
		else
		{
			psRun->cMPU.SetLevelInterrupt(bRaised);
			bStepped = psRun->cMPU.Step();
		}
		if (!bStepped)
		{
			if (gpcTestLibc65Target == TestTargetW65C816())
			{
				return psRun->cMPUW65C816.GetS() == TestTargetW65C816()->GetStackTop();
			}
			return psRun->cMPU.GetS() == CPP65_STACK_TOP;
		}
		uiSince++;
		if (bRaised && (psRun->pcMemory->GetWord(psRun->uiInterruptCount) != uiCount))
		{
			//The handler has counted it: the line falls, and rises again a few instructions on.
			uiCount = psRun->pcMemory->GetWord(psRun->uiInterruptCount);
			bRaised = false;
			uiSince = 0;
			uiRandom = uiRandom * 1103515245 + 12345;
			uiGap = 1 + ((uiRandom >> 16) & 15);
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// What main returned.
//
//////////////////////////////////////////////////////////////////////////
int32 TestLibc65Return(STestLibc65Run* psRun)
{
	if (gpcTestLibc65Target == TestTargetW65C816())
	{
		return (int16)psRun->cMPUW65C816.GetC();
	}
	return (int32)psRun->cMPU.GetA();
}


//////////////////////////////////////////////////////////////////////////
//
// The long at index uiIndex of the test's results (from TEST_LIBC65_RESULTS).
//
//////////////////////////////////////////////////////////////////////////
int32 TestLibc65Result(STestLibc65Run* psRun, size uiIndex)
{
	return (int32)psRun->pcMemory->GetLong(TEST_LIBC65_RESULTS + 4 * (uint32)uiIndex);
}


//////////////////////////////////////////////////////////////////////////
//
// The test's byte results, uiOffset bytes from TEST_LIBC65_BYTES.
//
//////////////////////////////////////////////////////////////////////////
char* TestLibc65Bytes(STestLibc65Run* psRun, uint32 uiOffset)
{
	return (char*)psRun->pcMemory->Byte(TEST_LIBC65_BYTES + uiOffset);
}


//////////////////////////////////////////////////////////////////////////
//
// Gives the program (begun, not yet run) the host file device, on a
// directory of the target's own in Output that is emptied first: fopen
// and the rest of <stdio.h> and <host.h> then work on files in it.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65HostFiles(STestLibc65Run* psRun)
{
	CFileUtil	cFileUtil;
	CChars		szDirectory;

	if (!psRun->pcMemory || psRun->bHostFiles)
	{
		return;
	}
	szDirectory.Init("Output" _FS_ "Host");
	szDirectory.Append((gpcTestLibc65Target == TestTargetW65C816()) ? "W65C816" : "65C64");
	cFileUtil.RemoveDir(szDirectory.Text());
	cFileUtil.TouchDir(szDirectory.Text());
	psRun->cHostFiles.Init();
	psRun->cHostFiles.SetDirectory(szDirectory.Text());
	psRun->pcMemory->SetHostFiles(&psRun->cHostFiles);
	psRun->bHostFiles = true;
	szDirectory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65End(STestLibc65Run* psRun)
{
	if (psRun->bHostFiles)
	{
		psRun->pcMemory->SetHostFiles(NULL);
		psRun->cHostFiles.Kill();
		psRun->bHostFiles = false;
	}
	if (psRun->pcMemory)
	{
		AssertSize(0, psRun->pcMemory->NumBadAccesses());
		if (gpcTestLibc65Target == TestTargetW65C816())
		{
			psRun->cMPUW65C816.Kill();
		}
		else
		{
			psRun->cMPU.Kill();
		}
		SafeKill(psRun->pcMemory);
	}
}

