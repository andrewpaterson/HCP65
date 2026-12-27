#include "BaseLib/Chars.h"
#include "BaseLib/ConstructorCall.h"
#include "BaseLib/PointerFunctions.h"
#include "Assembler65Lib/Asm65C64Lockstep.h"
#include "Assembler65Lib/Asm65BaseAssembler.h"
#include "Assembler65Lib/Asm65C64Assembler.h"
#include "TestLib/Assert.h"
#include "TestAsm65C64Context.h"


//////////////////////////////////////////////////////////////////////////
//
// The programs run by C65C64 and CFast65C64 side by side, each with its own memory.  The registers must agree
// after every instruction, memory every TEST_ASM65_FAST_MEMORY_STEPS instructions and at the end.
//
//////////////////////////////////////////////////////////////////////////


#define TEST_ASM65_FAST_MEMORY_STEPS	0x4000


//////////////////////////////////////////////////////////////////////////
//
// Runs pcOutput on both until they stop or uiMaxSteps.  Returns the number of steps.
//
//////////////////////////////////////////////////////////////////////////
static size TestAsm65FastLockstep(CAsm65Output* pcOutput, uint32 uiResetAddress, size uiMaxSteps)
{
	CAsm65Memory*	pcMemory;
	CFast65C64		cFast;
	CAsm65C64Lockstep	cLockstep;
	size			uiSteps;

	pcMemory = NewMalloc<CAsm65Memory>();
	pcMemory->Init();
	pcMemory->LoadProgram(pcOutput, uiResetAddress);
	pcMemory->InitFast65C64(&cFast);
	cFast.Reset();

	cLockstep.Init(pcMemory, &cFast);
	uiSteps = cLockstep.Run(uiMaxSteps, TEST_ASM65_FAST_MEMORY_STEPS);
	AssertString("", cLockstep.GetDifferences());
	cLockstep.Kill();

	cFast.Kill();
	SafeKill(pcMemory);
	return uiSteps;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static size TestAsm65FastFile(const char* szFilename, uint32 uiResetAddress, size uiMaxSteps)
{
	CChars			szSource;
	CAsm65C64Assembler	cAssembler;
	size			uiSteps;

	szSource.Init();
	AssertTrue(TestAsm65ReadSource(&szSource, szFilename));
	AssertTrue(TestAsm65Assemble(&cAssembler, szSource.Text()));
	uiSteps = TestAsm65FastLockstep(cAssembler.GetOutput(), uiResetAddress, uiMaxSteps);
	cAssembler.Kill();
	szSource.Kill();
	return uiSteps;
}


//////////////////////////////////////////////////////////////////////////
//
// The programs run to their stp, Mandelbrot for its first 300000 instructions.
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65FastPrograms(void)
{
	AssertTrue(TestAsm65FastFile("Strings.asm", 0x1000, 100000) < 100000);
	AssertTrue(TestAsm65FastFile("Sieve.asm", 0x1000, 1000000) < 1000000);
	AssertTrue(TestAsm65FastFile("Relocate.asm", 0x1000, 10000) < 10000);
	AssertTrue(TestAsm65FastFile("Bignum.asm", 0x1000, 10000000) < 10000000);
	AssertSize(300000, TestAsm65FastFile("Mandelbrot.asm", 0x1000, 300000));
}


//////////////////////////////////////////////////////////////////////////
//
// What's said when the two differ.  uiAddress in the fast emulator's
// memory is made uiValue, or just read if uiValue is negative, once the
// simulator has its copy.
//
//////////////////////////////////////////////////////////////////////////
static void TestAsm65FastDifference(const char* szExpected, uint32 uiAddress, int iValue, size uiMemoryInterval)
{
	CAsm65C64Assembler	cAssembler;
	CAsm65Memory		cMemory;
	CFast65C64			cFast;
	CAsm65C64Lockstep	cLockstep;

	AssertTrue(TestAsm65Assemble(&cAssembler, "		.org $1000\n		cpy A, 5\n		stp\n"));
	cMemory.Init();
	cMemory.LoadProgram(cAssembler.GetOutput(), 0x1000);
	cMemory.InitFast65C64(&cFast);
	cFast.Reset();

	cLockstep.Init(&cMemory, &cFast);
	if (iValue >= 0)
	{
		cMemory.SetByte(uiAddress, (uint8)iValue);
	}
	else
	{
		cMemory.GetByte(uiAddress);
	}
	cLockstep.Run(1000, uiMemoryInterval);
	AssertString(szExpected, cLockstep.GetDifferences());
	cLockstep.Kill();

	cFast.Kill();
	cMemory.Kill();
	cAssembler.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A register, the low memory, the high memory and the bad accesses.
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65FastDifferences(void)
{
	TestAsm65FastDifference("", 0x1000, -1, 1);
	TestAsm65FastDifference("Step 1 at 0x00001000: A simulator 0x0000000000000005 fast 0x0000000000000009", 0x1001, 0x28, 0);
	TestAsm65FastDifference("After step 2: the memories or their bad accesses differ.", 0x8000, 1, 0);
	TestAsm65FastDifference("After step 1: the memories or their bad accesses differ.", 0x8000, 1, 1);
	TestAsm65FastDifference("After step 1: the memories or their bad accesses differ.", ASM65_MEMORY_HIGH_BASE, 1, 1);
	TestAsm65FastDifference("After step 1: the memories or their bad accesses differ.", 0x00F00000, -1, 1);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65C64Fast(void)
{
	BeginTests();

	TestAsm65FastPrograms();
	TestAsm65FastDifferences();

	TestStatistics();
}

