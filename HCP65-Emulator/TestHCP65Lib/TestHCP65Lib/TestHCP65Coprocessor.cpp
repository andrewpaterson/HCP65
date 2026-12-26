#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "BaseLib/FileUtil.h"
#include "BaseLib/TextFile.h"
#include "BaseLib/DataMemory.h"
#include "BaseLib/Timer.h"
#include "TestLib/Assert.h"
#include "HCP65Lib/HCP65Coprocessor.h"
#include "HCP65Lib/HCP65Mainboard.h"
#include "HCP65Lib/HCP65DebugTarget.h"
#include "EmulatorDebugLib/DebugProfiler.h"
#include "User/HCP65CoprocessorBoard.h"
#include "Programs/CoprocTest/CoprocTest.h"
#include "HCP65CoprocessorBuilder.h"
#include "TestHCP65Coprocessor.h"
#include "TestHCP65Kernal.h"
#include "TestHCP65Machine.h"


#define TEST_COPROCESSOR_PROGRAM	"Programs" _FS_ "CoprocTest" _FS_ "CoprocTest.vcxproj"
#define TEST_COPROCESSOR_STDIO		"Programs" _FS_ "CoprocStdio" _FS_ "CoprocStdio.vcxproj"
#define TEST_COPROCESSOR_MATHS		"Programs" _FS_ "CoprocMaths" _FS_ "CoprocMaths.vcxproj"
#define TEST_COPROCESSOR_RUNS		200				//Each TEST_COPROCESSOR_RUN_CYCLES of the main processor.
#define TEST_COPROCESSOR_RUN_CYCLES	100000


//////////////////////////////////////////////////////////////////////////
//
// The board in socket X with its window at $400000 (window 1), and the
// test's memory board in window 0.  The CPU runs puiCPU (a BRA to itself
// if NULL).  The board is out of reset, its coprocessors stopped and then
// their memory taken, as the driver starts it.
//
//////////////////////////////////////////////////////////////////////////
void TestCoprocessorMachine(CHCP65* pcHCP65, CHCP65MemoryBoard* pcMemory, CHCP65CoprocessorBoard* pcBoard, int iFitted, const uint8* puiCPU, size uiCPULength)
{
	static const uint8	auiLoop[] = { 0x80, 0xFE };		//BRA *

	pcHCP65->Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	TestHCP65AddMemory(pcHCP65, pcMemory);
	pcBoard->Init(iFitted);
	AssertTrue(pcHCP65->SetDevice(TEST_COPROCESSOR_SLOT, pcBoard));
	if (puiCPU)
	{
		TestHCP65Program(pcHCP65, puiCPU, uiCPULength);
	}
	else
	{
		TestHCP65Program(pcHCP65, auiLoop, sizeof(auiLoop));
	}
	pcHCP65->Reset();
	pcHCP65->Write(0x108001, 1 << 2);
	pcHCP65->SetDeviceEnables(1 << TEST_COPROCESSOR_SLOT);
	pcHCP65->Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xF0);
	pcHCP65->Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFF);
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes of puiProgram at coprocessor address uiAddress through
// the board's window (the main bus has its memory), and its reset vector
// pointing at it.
//
//////////////////////////////////////////////////////////////////////////
static void TestCoprocessorLoad(CHCP65* pcHCP65, int iCoprocessor, uint16 uiAddress, const uint8* puiProgram, size uiLength)
{
	uint32	uiBase;
	size	i;

	uiBase = TEST_COPROCESSOR_WINDOW + (uint32)iCoprocessor * HCP65_COPROCESSOR_MEMORY_SIZE;
	for (i = 0; i < uiLength; i++)
	{
		pcHCP65->Write(uiBase + uiAddress + (uint32)i, puiProgram[i]);
	}
	pcHCP65->Write(uiBase + 0xFFFC, (uint8)uiAddress);
	pcHCP65->Write(uiBase + 0xFFFD, (uint8)(uiAddress >> 8));
}


//////////////////////////////////////////////////////////////////////////
//
// The registers after a reset, the ROM, where they repeat, presence and
// the window: each coprocessor's 1MB at n x 1MB while CAccess n is 1, an
// empty bus while it is 0.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65CoprocessorRegisters(void)
{
	CHCP65					cHCP65;
	CHCP65MemoryBoard		cMemory;
	CHCP65CoprocessorBoard	cBoard;

	TestCoprocessorMachine(&cHCP65, &cMemory, &cBoard, 4);
	AssertInt(0x1A, cHCP65.Read(TEST_COPROCESSOR_DEVICE));
	AssertInt(DEVICE_MAIN_BUS_WINDOW_A | DEVICE_MAIN_BUS_WINDOW_B | DEVICE_MAIN_BUS_PRIVATE, cHCP65.Read(TEST_COPROCESSOR_DEVICE + DEVICE_ROM_MAIN_BUS_OFFSET));

	//The system reset: every coprocessor held in reset with its memory its own, so the window is an empty bus.
	cHCP65.Reset();
	cHCP65.Write(0x108001, 1 << 2);
	cHCP65.SetDeviceEnables(1 << TEST_COPROCESSOR_SLOT);
	AssertInt(0x00, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER));
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == NULL);
	AssertTrue(cHCP65.MainMemoryAt(0x7FFFFF) == NULL);
	AssertFalse(cBoard.IsRunning(0));
	AssertInt(0x00, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS));
	AssertInt(0x00, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_LOW));
	AssertInt(0x0F, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_HIGH));
	AssertInt(0xFF, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_CLEAR_INTERRUPT));
	AssertInt(0xFF, cHCP65.Read(TEST_COPROCESSOR_DEVICE + 0x800));

	//CAccess 1: every coprocessor's memory is on the main bus.
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFF);
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == cBoard.GetMemory(0));
	AssertTrue(cHCP65.MainMemoryAt(0x500000) == cBoard.GetMemory(1));
	AssertTrue(cHCP65.MainMemoryAt(0x600000) == cBoard.GetMemory(2));
	AssertTrue(cHCP65.MainMemoryAt(0x7FFFFF) == cBoard.GetMemory(3) + 0xFFFFF);
	AssertTrue(cHCP65.MainMemoryAt(0x200000) == cMemory.GetMemoryChip(1));
	cHCP65.Write(0x512345, 0x5A);
	AssertInt(0x5A, cBoard.GetMemory(1)[0x12345]);

	//CAccess 1 = 0: coprocessor 1 has its memory back.  The registers repeat every 32 bytes.
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + 0x20 + HCP65_COPROCESSOR_REGISTER, 0xFD);
	AssertInt(0xFD, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER));
	AssertTrue(cHCP65.MainMemoryAt(0x512345) == NULL);
	AssertInt(0xFF, cHCP65.Read(0x512345));
	cHCP65.Write(0x512345, 0x00);
	AssertInt(0x5A, cBoard.GetMemory(1)[0x12345]);
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == cBoard.GetMemory(0));
	AssertFalse(cBoard.HasAccess(1));
	AssertTrue(cBoard.HasAccess(0));

	//A3 or A4 high decodes nothing.
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + 0x08 + HCP65_COPROCESSOR_REGISTER, 0xFF);
	AssertInt(0xFD, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER));
	AssertInt(0xFF, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + 0x10 + HCP65_COPROCESSOR_REGISTER));

	//Held in reset (the device enable off), the registers go back to the reset's and can't be written.
	cHCP65.SetDeviceEnables(0);
	AssertInt(0x00, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER));
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == NULL);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFF);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, 0x4F);
	AssertInt(0x00, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER));
	AssertInt(0x00, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS));
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == NULL);
	cHCP65.SetDeviceEnables(1 << TEST_COPROCESSOR_SLOT);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFF);

	//Flags: F0-F5 kept, Enable read back.
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, 0x4A);
	AssertInt(0x4A, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS));

	//Two fitted: Q0 and Q1, and the window's second half is an empty bus whatever CAccess says.
	cBoard.SetFitted(2);
	AssertInt(0x03, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_HIGH));
	AssertTrue(cHCP65.MainMemoryAt(0x600000) == NULL);
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == cBoard.GetMemory(0));
	cBoard.SetFitted(0);
	AssertInt(0x00, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_HIGH));
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == NULL);

	cHCP65.Kill();
	cBoard.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The hand-over as the driver does it (CRun in one write, CAccess in
// another): load through the window, give the memory
// back, release reset, run.  The program writes its result, through a
// mirror too, and touches $0F:FFFF: INT 0 is set, the board interrupts
// while enabled, and Clear 0 clears it.  Stopped and its memory taken, the
// results are read through the window.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65CoprocessorRun(void)
{
	CHCP65					cHCP65;
	CHCP65MemoryBoard		cMemory;
	CHCP65CoprocessorBoard	cBoard;
	static const uint8		auiProgram[] =
	{
		0x18, 0xFB,					//CLC; XCE: native.
		0xA9, 0x42,					//LDA #$42
		0x8F, 0x00, 0x10, 0x00,		//STA $001000
		0x8F, 0x01, 0x10, 0x10,		//STA $101001: bank $00 again.
		0xAF, 0x34, 0x12, 0x2B,		//LDA $2B1234: bank $0B.
		0x8F, 0x02, 0x10, 0x00,		//STA $001002
		0x8F, 0xFF, 0xFF, 0x0F,		//STA $0FFFFF: INT 0.
		0xDB,						//STP
	};

	TestCoprocessorMachine(&cHCP65, &cMemory, &cBoard, 4);
	TestCoprocessorLoad(&cHCP65, 0, 0x8000, auiProgram, sizeof(auiProgram));
	cHCP65.Write(TEST_COPROCESSOR_WINDOW + 0xB1234, 0x99);

	//Stopped and in reset, it doesn't run.
	cHCP65.Run(1000);
	AssertFalse(cBoard.IsRunning(0));
	AssertInt(0, (int)cBoard.GetMPU(0)->NumCycles());

	//Its memory back (CRun 0 still 1), then out of reset with the interrupt on, then its clock.
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFE);
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == NULL);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, HCP65_COPROCESSOR_FLAG_ENABLE | HCP65_COPROCESSOR_FLAG_INTERRUPT | 0x01);
	AssertFalse(cBoard.IsRunning(0));
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xEE);
	AssertTrue(cBoard.IsRunning(0));
	AssertFalse(cBoard.IsRunning(1));
	cHCP65.Run(1000);
	AssertTrue(cBoard.GetMPU(0)->IsStopped());
	AssertFalse(cBoard.GetMPU(0)->IsEmulation());
	AssertTrue(cBoard.IsInterruptSet(0));
	AssertInt(0x01, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_LOW));
	AssertInt(0xC1, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS));
	AssertTrue(cBoard.IsInterrupting());
	AssertTrue(cHCP65.IsDeviceInterrupting(TEST_COPROCESSOR_SLOT));

	//Clear Interrupt alone doesn't quieten it: INT 0 sets the latch again.  The interrupt enable off does.
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_CLEAR_INTERRUPT, 0);
	AssertTrue(cBoard.IsInterrupting());
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, 0x41);
	AssertFalse(cBoard.IsInterrupting());
	AssertInt(0x01, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_LOW));
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_CLEAR_0 + 1, 0);
	AssertTrue(cBoard.IsInterruptSet(0));
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_CLEAR_0, 0);
	AssertFalse(cBoard.IsInterruptSet(0));
	AssertInt(0x00, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_LOW));

	//Stop it, then take its memory: the results.
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFE);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFF);
	AssertInt(0x42, cHCP65.Read(TEST_COPROCESSOR_WINDOW + 0x1000));
	AssertInt(0x42, cHCP65.Read(TEST_COPROCESSOR_WINDOW + 0x1001));
	AssertInt(0x99, cHCP65.Read(TEST_COPROCESSOR_WINDOW + 0x1002));
	AssertInt(0x99, cHCP65.Read(TEST_COPROCESSOR_WINDOW + 0xFFFFF));

	//Run again without a reset: it stays stopped.  Held in reset and released, it starts again from its vector.
	cHCP65.Write(TEST_COPROCESSOR_WINDOW + 0x1000, 0x00);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFE);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xEE);
	cHCP65.Run(1000);
	AssertFalse(cBoard.IsInterruptSet(0));
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, 0x40);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, 0x41);
	cHCP65.Run(1000);
	AssertTrue(cBoard.IsInterruptSet(0));
	AssertInt(0x42, cBoard.GetMemory(0)[0x1000]);

	//The system reset: in reset, its memory its own, INT cleared; the memory is kept.
	cHCP65.Reset();
	AssertFalse(cBoard.IsInterruptSet(0));
	AssertFalse(cBoard.IsRunning(0));
	AssertFalse(cBoard.HasAccess(0));
	AssertInt(0x42, cBoard.GetMemory(0)[0x1000]);

	cHCP65.Kill();
	cBoard.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The clock: a running coprocessor runs ClockRate / the CPU's of the CPU's
// cycles, and none while its clock is stopped or the CPU is caught up to.
// The interrupt is seen within HCP65_COPROCESSOR_QUANTUM cycles.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65CoprocessorClock(void)
{
	CHCP65					cHCP65;
	CHCP65MemoryBoard		cMemory;
	CHCP65CoprocessorBoard	cBoard;
	uint64					uiCycles;
	uint64					uiStart;
	uint64					uiExpected;
	static const uint8		auiSpin[] = { 0x80, 0xFE };		//BRA *: 3 cycles.
	static const uint8		auiLate[] =
	{
		0xA2, 0x00,					//LDX #$00
		0xCA,						//DEX
		0xD0, 0xFD,					//BNE -3: 255 x 5 cycles and 4.
		0x8D, 0xFF, 0xFF,			//STA $FFFF: bank $00, no interrupt.
		0x8F, 0xFF, 0xFF, 0x3F,		//STA $3FFFFF: INT 0.
		0xDB,						//STP
	};

	TestCoprocessorMachine(&cHCP65, &cMemory, &cBoard, 4);
	TestCoprocessorLoad(&cHCP65, 1, 0x8000, auiSpin, sizeof(auiSpin));
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFD);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, 0x02);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xDD);
	uiStart = cHCP65.NumCycles();
	cHCP65.Run(100000);
	cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_LOW);
	uiCycles = cBoard.GetMPU(1)->NumCycles();
	uiExpected = (cHCP65.NumCycles() - uiStart) * HCP65_COPROCESSOR_CLOCK_RATE / TEST_HCP65_MACHINE_CLOCK_RATE;
	AssertTrue(uiCycles + 8 >= uiExpected);
	AssertTrue(uiCycles <= uiExpected + 8);

	//Stopped, it doesn't move; run again, it goes on from where it was.
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFD);
	cHCP65.Run(10000);
	AssertTrue(cBoard.GetMPU(1)->NumCycles() == uiCycles);

	//At 25MHz (a 10MHz CPU): 5 coprocessor cycles for each 2 of the CPU's.
	cBoard.SetClockRate(25000000);
	AssertInt(25000000, (int)cBoard.GetClockRate());
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xDD);
	uiStart = cHCP65.NumCycles();
	cHCP65.Run(10000);
	cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_LOW);
	AssertTrue(cBoard.GetMPU(1)->NumCycles() - uiCycles + 8 >= (cHCP65.NumCycles() - uiStart) * 5 / 2);
	AssertTrue(cBoard.GetMPU(1)->NumCycles() - uiCycles <= (cHCP65.NumCycles() - uiStart) * 5 / 2 + 8);
	cBoard.SetClockRate(HCP65_COPROCESSOR_CLOCK_RATE);

	//Coprocessor 0 interrupts after about 1300 of its cycles, 360 of the CPU's: the run's chunks end often enough to
	//see it within a quantum.
	TestCoprocessorLoad(&cHCP65, 0, 0x8000, auiLate, sizeof(auiLate));
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xDC);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, HCP65_COPROCESSOR_FLAG_ENABLE | HCP65_COPROCESSOR_FLAG_INTERRUPT | 0x03);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xCC);
	AssertTrue(cBoard.NextEvent() != HCP65_NEVER);
	uiStart = cHCP65.NumCycles();
	while (!cHCP65.IsDeviceInterrupting(TEST_COPROCESSOR_SLOT) && (cHCP65.NumCycles() - uiStart < 100000))
	{
		cHCP65.Run(100);
	}
	AssertTrue(cHCP65.IsDeviceInterrupting(TEST_COPROCESSOR_SLOT));
	AssertTrue(cHCP65.NumCycles() - uiStart < 1300ULL * TEST_HCP65_MACHINE_CLOCK_RATE / HCP65_COPROCESSOR_CLOCK_RATE + HCP65_COPROCESSOR_QUANTUM + 100);
	AssertInt(0x01, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_LOW));

	cHCP65.Kill();
	cBoard.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Four at once, each summing 1 to 1000 (16 bit) and storing it with its
// own number, then interrupting.  The CPU's chunks are cut short while
// they may interrupt.  Then how fast the emulator runs four spinning
// coprocessors, for deciding whether they need threads of their own:
// printed, not checked.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65CoprocessorFour(void)
{
	CHCP65					cHCP65;
	CHCP65MemoryBoard		cMemory;
	CHCP65CoprocessorBoard	cBoard;
	int						i;
	uint8*					puiMemory;
	int64					iStart;
	int64					iMillis;
	uint64					uiCoprocessorCycles;
	uint64					uiStartCycles;
	uint64					uiCPUCycles;
	static uint8			auiSum[] =
	{
		0x18, 0xFB,					//CLC; XCE
		0xC2, 0x30,					//REP #$30: 16 bit.
		0xA9, 0x00, 0x00,			//LDA #0
		0xA2, 0xE8, 0x03,			//LDX #1000
		0x86, 0x10,					//STX $10
		0x18,						//CLC			loop:
		0x65, 0x10,					//ADC $10
		0xC6, 0x10,					//DEC $10
		0xD0, 0xF9,					//BNE loop
		0x8F, 0x00, 0x20, 0x00,		//STA $002000
		0xA9, 0x00, 0x00,			//LDA #n (patched)
		0x8F, 0x02, 0x20, 0x00,		//STA $002002
		0xE2, 0x20,					//SEP #$20
		0x8F, 0xFF, 0xFF, 0x0F,		//STA $0FFFFF
		0xDB,						//STP
	};
	static const uint8		auiSpin[] =
	{
		0x18, 0xFB, 0xC2, 0x30,		//CLC; XCE; REP #$30
		0xE8,						//INX			loop:
		0x8F, 0x00, 0x20, 0x05,		//STX $052000
		0x80, 0xFA,					//BRA loop
	};

	TestCoprocessorMachine(&cHCP65, &cMemory, &cBoard, 4);
	for (i = 0; i < 4; i++)
	{
		auiSum[24] = (uint8)(0x10 + i);
		TestCoprocessorLoad(&cHCP65, i, 0x8000, auiSum, sizeof(auiSum));
	}
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xF0);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, HCP65_COPROCESSOR_FLAG_ENABLE | HCP65_COPROCESSOR_FLAG_INTERRUPT | 0x0F);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0x00);
	cHCP65.Run(20000);
	AssertInt(0x0F, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_LOW));
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xF0);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFF);
	for (i = 0; i < 4; i++)
	{
		puiMemory = cBoard.GetMemory(i);
		AssertTrue(cBoard.GetMPU(i)->IsStopped());
		AssertInt(500500 & 0xFFFF, puiMemory[0x2000] | (puiMemory[0x2001] << 8));
		AssertInt(0x10 + i, puiMemory[0x2002]);
		AssertInt(0, puiMemory[0x2003]);
	}

	//The measure: four spinning with the interrupt off, for 2.5 seconds of a 10MHz CPU's.
	for (i = 0; i < 4; i++)
	{
		TestCoprocessorLoad(&cHCP65, i, 0x8000, auiSpin, sizeof(auiSpin));
	}
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, 0x00);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, HCP65_COPROCESSOR_FLAG_ENABLE | 0x0F);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xF0);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0x00);
	uiStartCycles = 0;
	for (i = 0; i < 4; i++)
	{
		uiStartCycles += cBoard.GetMPU(i)->NumCycles();
	}
	uiCPUCycles = cHCP65.NumCycles();
	iStart = GetDebugTickCount();
	for (i = 0; i < 25000; i++)
	{
		cHCP65.Run(1000);
		cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_LOW);	//As a driver polling would.
	}
	iMillis = GetDebugTickCount() - iStart;
	uiCPUCycles = cHCP65.NumCycles() - uiCPUCycles;
	uiCoprocessorCycles = 0;
	for (i = 0; i < 4; i++)
	{
		uiCoprocessorCycles += cBoard.GetMPU(i)->NumCycles();
		AssertTrue((cBoard.GetMemory(i)[0x52000] != 0) || (cBoard.GetMemory(i)[0x52001] != 0));
	}
	uiCoprocessorCycles -= uiStartCycles;
	AssertTrue(uiCoprocessorCycles + 64 >= uiCPUCycles * 4 * HCP65_COPROCESSOR_CLOCK_RATE / TEST_HCP65_MACHINE_CLOCK_RATE);
	printf("Coprocessors: 4 at 36MHz ran %llu cycles beside %llu of a 10MHz CPU's (%.3fs of the machine) in %lldms\n", (unsigned long long)uiCoprocessorCycles, (unsigned long long)uiCPUCycles, (double)uiCPUCycles / TEST_HCP65_MACHINE_CLOCK_RATE, (long long)iMillis);

	cHCP65.Kill();
	cBoard.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The machine file: Coprocessors= and ClockRate=, their defaults, bad
// values, and Write keeping them.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65CoprocessorMachineFile(void)
{
	CHCP65					cHCP65;
	CHCP65Mainboard			cMainboard;
	CHCP65CoprocessorBoard*	pcBoard;
	CChars					szError;
	CFileUtil				cFileUtil;
	CTextFile				cText;

	szError.Init();
	cFileUtil.TouchDir("Output");
	TestHCP65WriteFile("Output" _FS_ "Coprocessor.xml",
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<Mainboard Type=\"Small\"><Processor Index=\"0\">"
		"<Board Socket=\"3\" Type=\"Coprocessor Board\" Coprocessors=\"2\" ClockRate=\"30000000\"/>"
		"<Board Socket=\"4\" Type=\"Coprocessor Board\"/>"
		"</Processor></Mainboard>", 0);
	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	cMainboard.Init();
	AssertTrue(cMainboard.Read("Output" _FS_ "Coprocessor.xml", &szError));
	AssertString("", szError.Text());
	AssertTrue(cMainboard.PlugIn(&cHCP65));
	AssertString(HCP65_COPROCESSOR_BOARD_NAME, cMainboard.GetBoardType(3));
	pcBoard = (CHCP65CoprocessorBoard*)cMainboard.GetBoard(3);
	AssertInt(2, pcBoard->NumFitted());
	AssertInt(30000000, (int)pcBoard->GetClockRate());
	pcBoard = (CHCP65CoprocessorBoard*)cMainboard.GetBoard(4);
	AssertInt(4, pcBoard->NumFitted());
	AssertInt(HCP65_COPROCESSOR_CLOCK_RATE, (int)pcBoard->GetClockRate());
	AssertTrue(cMainboard.CanHold(3, HCP65_COPROCESSOR_BOARD_NAME));
	AssertTrue(cMainboard.CanHold(16, HCP65_COPROCESSOR_BOARD_NAME));

	AssertTrue(cMainboard.Write("Output" _FS_ "CoprocessorWritten.xml", &szError));
	cText.Init();
	AssertTrue(cText.Read("Output" _FS_ "CoprocessorWritten.xml"));
	AssertTrue(cText.mcText.Contains("Type=\"Coprocessor Board\" Coprocessors=\"2\" ClockRate=\"30000000\""));
	AssertTrue(cText.mcText.Contains("Type=\"Coprocessor Board\" Coprocessors=\"4\" ClockRate=\"36000000\""));
	cText.Kill();
	cHCP65.Kill();
	cMainboard.Kill();

	TestHCP65WriteFile("Output" _FS_ "Coprocessor.xml",
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<Mainboard Type=\"Small\"><Processor Index=\"0\">"
		"<Board Socket=\"3\" Type=\"Coprocessor Board\" Coprocessors=\"5\"/>"
		"</Processor></Mainboard>", 0);
	cMainboard.Init();
	AssertFalse(cMainboard.Read("Output" _FS_ "Coprocessor.xml", &szError));
	AssertString("Output" _FS_ "Coprocessor.xml: Bad number in Coprocessors (<Board> line 2)", szError.Text());
	cMainboard.Kill();

	TestHCP65WriteFile("Output" _FS_ "Coprocessor.xml",
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<Mainboard Type=\"Small\"><Processor Index=\"0\">"
		"<Board Socket=\"3\" Type=\"Coprocessor Board\" ClockRate=\"0\"/>"
		"</Processor></Mainboard>", 0);
	cMainboard.Init();
	AssertFalse(cMainboard.Read("Output" _FS_ "Coprocessor.xml", &szError));
	AssertString("Output" _FS_ "Coprocessor.xml: Bad number in ClockRate (<Board> line 2)", szError.Text());
	cMainboard.Kill();

	szError.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A 32 bit value at coprocessor iCoprocessor's address uiAddress, read
// through the window, and one written.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestCoprocessorRead32(CHCP65* pcHCP65, int iCoprocessor, uint32 uiAddress)
{
	uint32	uiBase;

	uiBase = TEST_COPROCESSOR_WINDOW + (uint32)iCoprocessor * HCP65_COPROCESSOR_MEMORY_SIZE + uiAddress;
	return (uint32)pcHCP65->Read(uiBase) | ((uint32)pcHCP65->Read(uiBase + 1) << 8) | ((uint32)pcHCP65->Read(uiBase + 2) << 16) | ((uint32)pcHCP65->Read(uiBase + 3) << 24);
}


static uint16 TestCoprocessorRead16(CHCP65* pcHCP65, int iCoprocessor, uint32 uiAddress)
{
	return (uint16)TestCoprocessorRead32(pcHCP65, iCoprocessor, uiAddress);
}


static void TestCoprocessorWrite(CHCP65* pcHCP65, int iCoprocessor, uint32 uiAddress, uint32 uiValue, int iBytes)
{
	uint32	uiBase;
	int		i;

	uiBase = TEST_COPROCESSOR_WINDOW + (uint32)iCoprocessor * HCP65_COPROCESSOR_MEMORY_SIZE + uiAddress;
	for (i = 0; i < iBytes; i++)
	{
		pcHCP65->Write(uiBase + (uint32)i, (uint8)(uiValue >> (i * 8)));
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The coprocessors in iMask, stopped with their memory on the main bus,
// given it back and then let go (H8: CAccess and CRun in separate
// writes); and stopped again, then their memory taken.  The others stay
// stopped.
//
//////////////////////////////////////////////////////////////////////////
void TestCoprocessorGo(CHCP65* pcHCP65, int iMask)
{
	pcHCP65->Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, (uint8)(0xFF & ~iMask));
	pcHCP65->Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, (uint8)(0xFF & ~iMask & ~(iMask << 4)));
}


static void TestCoprocessorHalt(CHCP65* pcHCP65, int iMask)
{
	pcHCP65->Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, (uint8)(0xFF & ~iMask));
	pcHCP65->Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFF);
}


//////////////////////////////////////////////////////////////////////////
//
// The machine runs until every coprocessor in iMask has touched
// $0F:FFFF; then they are stopped, their memory taken and their INTs
// cleared.  False if they didn't in TEST_COPROCESSOR_RUNS.
//
//////////////////////////////////////////////////////////////////////////
bool TestCoprocessorRunUntilDone(CHCP65* pcHCP65, CHCP65CoprocessorBoard* pcBoard, int iMask)
{
	int		iRun;
	int		i;
	int		iDone;
	bool	bDone;

	bDone = false;
	for (iRun = 0; (iRun < TEST_COPROCESSOR_RUNS) && !bDone; iRun++)
	{
		pcHCP65->Run(TEST_COPROCESSOR_RUN_CYCLES);
		iDone = 0;
		for (i = 0; i < HCP65_COPROCESSOR_MAX; i++)
		{
			if (pcBoard->IsInterruptSet(i))
			{
				iDone |= 1 << i;
			}
		}
		bDone = (iDone & iMask) == iMask;
	}
	AssertTrue(pcBoard->IsInterrupting());
	TestCoprocessorHalt(pcHCP65, iMask);
	for (i = 0; i < HCP65_COPROCESSOR_MAX; i++)
	{
		if (iMask & (1 << i))
		{
			pcHCP65->Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_CLEAR_0 + i, 0);
		}
	}
	return bDone;
}


//////////////////////////////////////////////////////////////////////////
//
// A job for coproc.cop (CoprocTest.h) at uiJob, as a host writes it to a
// stopped coprocessor: its inputs, then the command, no error and status
// busy.
//
//////////////////////////////////////////////////////////////////////////
void TestCoprocessorStartJob(CHCP65* pcHCP65, int iCoprocessor, uint32 uiJob, uint16 uiCommand)
{
	TestCoprocessorWrite(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocJobHeader, uiCommand), uiCommand, 2);
	TestCoprocessorWrite(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocJobHeader, uiError), 0, 2);
	TestCoprocessorWrite(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocJobHeader, uiStatus), COPROCESSOR_JOB_BUSY, 2);
}


//////////////////////////////////////////////////////////////////////////
//
// A multiply of rows uiFirstRow to uiFirstRow + uiRows - 1, A and B from
// iSeed; all of C as it should be in aiExpected.
//
//////////////////////////////////////////////////////////////////////////
static void TestCoprocessorMultiply(CHCP65* pcHCP65, int iCoprocessor, uint32 uiJob, int32 iSeed, uint16 uiFirstRow, uint16 uiRows, int32* aiExpected)
{
	int32	aiA[COPROC_TEST_SIZE * COPROC_TEST_SIZE];
	int32	aiB[COPROC_TEST_SIZE * COPROC_TEST_SIZE];
	int		iRow;
	int		iColumn;
	int		i;

	for (i = 0; i < COPROC_TEST_SIZE * COPROC_TEST_SIZE; i++)
	{
		aiA[i] = iSeed * (i + 1) - 7;
		aiB[i] = (i * 37 + iSeed) % 101 - 50;
		TestCoprocessorWrite(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocTestJob, aiA) + (uint32)i * 4, (uint32)aiA[i], 4);
		TestCoprocessorWrite(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocTestJob, aiB) + (uint32)i * 4, (uint32)aiB[i], 4);
	}
	for (iRow = 0; iRow < COPROC_TEST_SIZE; iRow++)
	{
		for (iColumn = 0; iColumn < COPROC_TEST_SIZE; iColumn++)
		{
			aiExpected[iRow * COPROC_TEST_SIZE + iColumn] = 0;
			for (i = 0; i < COPROC_TEST_SIZE; i++)
			{
				aiExpected[iRow * COPROC_TEST_SIZE + iColumn] += aiA[iRow * COPROC_TEST_SIZE + i] * aiB[i * COPROC_TEST_SIZE + iColumn];
			}
		}
	}
	TestCoprocessorWrite(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocTestJob, uiFirstRow), uiFirstRow, 2);
	TestCoprocessorWrite(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocTestJob, uiRows), uiRows, 2);
	TestCoprocessorStartJob(pcHCP65, iCoprocessor, uiJob, COPROC_TEST_MULTIPLY);
}


//////////////////////////////////////////////////////////////////////////
//
// A multiply's results, read through the window: done, the jobs counted,
// its rows of C as expected, the heap block in the coprocessor's heap,
// the program's data loaded, and pC (a CCoprocPointer, 4 bytes on both
// sides) the coprocessor address of aiC.
//
//////////////////////////////////////////////////////////////////////////
static void TestCoprocessorCheckMultiply(CHCP65* pcHCP65, int iCoprocessor, uint32 uiJob, int iDone, uint16 uiFirstRow, uint16 uiRows, int32* aiExpected, int64 iEnd)
{
	uint32	uiHeap;
	int		i;

	AssertInt(COPROCESSOR_JOB_DONE, TestCoprocessorRead16(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocJobHeader, uiStatus)));
	AssertInt(0, TestCoprocessorRead16(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocJobHeader, uiError)));
	AssertInt(iDone, TestCoprocessorRead16(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocTestJob, uiDone)));
	for (i = uiFirstRow * COPROC_TEST_SIZE; i < (uiFirstRow + uiRows) * COPROC_TEST_SIZE; i++)
	{
		AssertInt(aiExpected[i], (int32)TestCoprocessorRead32(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocTestJob, aiC) + (uint32)i * 4));
	}
	uiHeap = TestCoprocessorRead32(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocTestJob, uiHeap));
	AssertTrue(uiHeap >= (uint32)iEnd);
	AssertTrue(uiHeap < 0x0F0000);
	AssertInt(0x12345678, TestCoprocessorRead32(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocTestJob, iInitialised)));
	AssertInt(uiJob + (uint32)offsetof(SCoprocTestJob, aiC), TestCoprocessorRead32(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocTestJob, pC)));
}


//////////////////////////////////////////////////////////////////////////
//
// A job that failed: its status and error, and the program's state and
// code in its header.
//
//////////////////////////////////////////////////////////////////////////
static void TestCoprocessorCheckFailed(CHCP65* pcHCP65, int iCoprocessor, uint32 uiJob, uint16 uiError, uint16 uiState, uint16 uiCode)
{
	AssertInt(COPROCESSOR_JOB_FAILED, TestCoprocessorRead16(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocJobHeader, uiStatus)));
	AssertInt(uiError, TestCoprocessorRead16(pcHCP65, iCoprocessor, uiJob + offsetof(SCoprocJobHeader, uiError)));
	AssertInt(uiState, TestCoprocessorRead16(pcHCP65, iCoprocessor, COPROCESSOR_HEADER_ADDRESS + offsetof(SCoprocessorHeader, uiState)));
	AssertInt(uiCode, TestCoprocessorRead16(pcHCP65, iCoprocessor, COPROCESSOR_HEADER_ADDRESS + offsetof(SCoprocessorHeader, uiCode)));
}


//////////////////////////////////////////////////////////////////////////
//
// coproc.cop, a coprocessor program (HCP65/Coprocessor's start up, vectors,
// header and job loop, Libc65's malloc), built as a coprocessor program
// and run on two coprocessors as a host does it by hand: loaded through
// the window while each is held in reset, its header read, the memory
// given back and each let go (H8: CAccess and CRun in separate writes).
// Each touches $0F:FFFF when it is ready, with its job block's header set
// (C6: its ID, version and size).  Stopped, each gets half a multiply's
// rows, goes on, multiplies, sets the job done and touches; stopped and
// with its memory taken, the results are read through the window.  It is
// resident: coprocessor 0 given a second job goes on from where it
// stopped.  An unknown command fails the job; a failed assert and abort
// fail it as the program exits (Q4).  coprocmaths.cop, which links
// CoprocMathTables.asm, has COPROCESSOR_FLAG_MATH_TABLES in its header
// and ends below the tables.  A coprocessor program that calls printf
// doesn't link: stdio wants the kernal's device call, which a
// coprocessor build leaves out.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65CoprocessorProgram(void)
{
	CHCP65CoprocessorBuilder	cBuilder;
	CHCP65					cHCP65;
	CHCP65MemoryBoard		cMemory;
	CHCP65CoprocessorBoard	cBoard;
	int64					iJob;
	int64					iEnd;
	int32					aiExpected[COPROC_TEST_SIZE * COPROC_TEST_SIZE];
	int						i;
	size					j;
	uint8*					puiFlat;
	bool					bBuilt;
	uint32					uiJob;

	cBuilder.Init();
	bBuilt = cBuilder.Build(TEST_HCP65_COMMON, TEST_HCP65_LIBRARIES, TEST_COPROCESSOR_PROGRAM);
	AssertString("", cBuilder.GetErrors());
	AssertTrue(bBuilt);
	AssertTrue(cBuilder.GetSymbol("_CoprocJob", &iJob));
	AssertTrue(cBuilder.GetSymbol("__end", &iEnd));
	AssertTrue(iEnd < 0x0F0000);
	AssertTrue(cBuilder.GetProgramSize() > 0);
	AssertTrue(cBuilder.GetFlatSize() > 0x10000);
	uiJob = (uint32)iJob;
	AssertFalse(cBuilder.GetSymbol(ASM65_COPROCESSOR_TABLES_SYMBOL, &iEnd));
	AssertTrue(cBuilder.GetSymbol("__end", &iEnd));
	AssertInt(0, cBuilder.GetFlat()[COPROCESSOR_HEADER_ADDRESS + offsetof(SCoprocessorHeader, uiFlags)]);

	TestCoprocessorMachine(&cHCP65, &cMemory, &cBoard, 4);
	puiFlat = cBuilder.GetFlat();
	for (i = 0; i < 2; i++)
	{
		for (j = 0; j < cBuilder.GetFlatSize(); j++)
		{
			cHCP65.Write(TEST_COPROCESSOR_WINDOW + (uint32)i * HCP65_COPROCESSOR_MEMORY_SIZE + (uint32)j, puiFlat[j]);
		}
		AssertInt(COPROCESSOR_HEADER_MAGIC, TestCoprocessorRead32(&cHCP65, i, COPROCESSOR_HEADER_ADDRESS + offsetof(SCoprocessorHeader, uiMagic)));
		AssertInt(uiJob, TestCoprocessorRead32(&cHCP65, i, COPROCESSOR_HEADER_ADDRESS + offsetof(SCoprocessorHeader, uiJob)));
		AssertInt(COPROCESSOR_PROGRAM_LOADED, TestCoprocessorRead16(&cHCP65, i, COPROCESSOR_HEADER_ADDRESS + offsetof(SCoprocessorHeader, uiState)));
	}

	//Out of reset with the interrupt on; memory given back, then the clocks.  Each touches once when it is ready.
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, HCP65_COPROCESSOR_FLAG_ENABLE | HCP65_COPROCESSOR_FLAG_INTERRUPT | 0x03);
	TestCoprocessorGo(&cHCP65, 0x03);
	AssertTrue(cBoard.IsRunning(0));
	AssertTrue(cBoard.IsRunning(1));
	AssertTrue(TestCoprocessorRunUntilDone(&cHCP65, &cBoard, 0x03));
	AssertFalse(cBoard.IsInterrupting());
	for (i = 0; i < 2; i++)
	{
		AssertInt(COPROCESSOR_PROGRAM_STARTED, TestCoprocessorRead16(&cHCP65, i, COPROCESSOR_HEADER_ADDRESS + offsetof(SCoprocessorHeader, uiState)));
		AssertInt(COPROC_TEST_ID, TestCoprocessorRead32(&cHCP65, i, uiJob + offsetof(SCoprocJobHeader, uiID)));
		AssertInt(COPROC_TEST_VERSION, TestCoprocessorRead16(&cHCP65, i, uiJob + offsetof(SCoprocJobHeader, uiVersion)));
		AssertInt((uint32)sizeof(SCoprocTestJob), TestCoprocessorRead32(&cHCP65, i, uiJob + offsetof(SCoprocJobHeader, uiSize)));
		AssertInt(COPROCESSOR_JOB_IDLE, TestCoprocessorRead16(&cHCP65, i, uiJob + offsetof(SCoprocJobHeader, uiStatus)));
	}

	//Half the rows each.
	TestCoprocessorMultiply(&cHCP65, 0, uiJob, 3, 0, COPROC_TEST_SIZE / 2, aiExpected);
	TestCoprocessorMultiply(&cHCP65, 1, uiJob, 3, COPROC_TEST_SIZE / 2, COPROC_TEST_SIZE / 2, aiExpected);
	TestCoprocessorGo(&cHCP65, 0x03);
	AssertTrue(TestCoprocessorRunUntilDone(&cHCP65, &cBoard, 0x03));
	TestCoprocessorCheckMultiply(&cHCP65, 0, uiJob, 1, 0, COPROC_TEST_SIZE / 2, aiExpected, iEnd);
	TestCoprocessorCheckMultiply(&cHCP65, 1, uiJob, 1, COPROC_TEST_SIZE / 2, COPROC_TEST_SIZE / 2, aiExpected, iEnd);
	AssertFalse(cBoard.IsInterrupting());

	//A second job for coprocessor 0, all the rows, which goes on from its loop.
	TestCoprocessorMultiply(&cHCP65, 0, uiJob, -5, 0, COPROC_TEST_SIZE, aiExpected);
	TestCoprocessorGo(&cHCP65, 0x01);
	AssertTrue(TestCoprocessorRunUntilDone(&cHCP65, &cBoard, 0x01));
	AssertFalse(cBoard.IsInterruptSet(1));
	TestCoprocessorCheckMultiply(&cHCP65, 0, uiJob, 2, 0, COPROC_TEST_SIZE, aiExpected, iEnd);

	//A command it doesn't know fails, and it goes on; a failed assert and abort fail the job as the program ends.
	TestCoprocessorStartJob(&cHCP65, 1, uiJob, 9);
	TestCoprocessorGo(&cHCP65, 0x02);
	AssertTrue(TestCoprocessorRunUntilDone(&cHCP65, &cBoard, 0x02));
	TestCoprocessorCheckFailed(&cHCP65, 1, uiJob, COPROC_TEST_UNKNOWN, COPROCESSOR_PROGRAM_STARTED, 0);
	TestCoprocessorStartJob(&cHCP65, 0, uiJob, COPROC_TEST_ASSERT);
	TestCoprocessorStartJob(&cHCP65, 1, uiJob, COPROC_TEST_ABORT);
	TestCoprocessorGo(&cHCP65, 0x03);
	AssertTrue(TestCoprocessorRunUntilDone(&cHCP65, &cBoard, 0x03));
	TestCoprocessorCheckFailed(&cHCP65, 0, uiJob, COPROCESSOR_JOB_EXITED, COPROCESSOR_PROGRAM_EXITED, 1);
	TestCoprocessorCheckFailed(&cHCP65, 1, uiJob, COPROCESSOR_JOB_EXITED, COPROCESSOR_PROGRAM_EXITED, 1);
	AssertTrue(cBoard.GetMPU(0)->IsStopped());

	cHCP65.Kill();
	cBoard.Kill();
	cMemory.Kill();
	cBuilder.Kill();

	//A program that links CoprocMathTables.asm says so in its header and ends below the tables.
	cBuilder.Init();
	AssertTrue(cBuilder.Build(TEST_HCP65_COMMON, TEST_HCP65_LIBRARIES, TEST_COPROCESSOR_MATHS, true));
	AssertString("", cBuilder.GetErrors());
	AssertTrue(cBuilder.GetSymbol(ASM65_COPROCESSOR_TABLES_SYMBOL, &iJob));
	AssertLong(COPROCESSOR_TABLES_ADDRESS, iJob);
	AssertTrue(cBuilder.GetSymbol("MathMult", &iJob));
	AssertLong(0xFB0000, iJob);
	AssertTrue(cBuilder.GetSymbol("__end", &iEnd));
	AssertTrue(iEnd < COPROCESSOR_TABLES_ADDRESS);
	AssertInt(COPROCESSOR_FLAG_MATH_TABLES, cBuilder.GetFlat()[COPROCESSOR_HEADER_ADDRESS + offsetof(SCoprocessorHeader, uiFlags)]);
	cBuilder.Kill();

	//A coprocessor has no console.
	cBuilder.Init();
	AssertFalse(cBuilder.Build(TEST_HCP65_COMMON, TEST_HCP65_LIBRARIES, TEST_COPROCESSOR_STDIO));
	AssertTrue(strstr(cBuilder.GetErrors(), "stdio.cpp: Undefined symbol '___StdioDeviceCall.ax'\n") != NULL);
	cBuilder.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The debugger's view of two coprocessors: each a processor with its own
// breakpoint space, a breakpoint in one stopping the computer as its stop,
// its registers and memory read and written when it is chosen, a step of it
// running the rest alongside, and one not running refusing a step.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65CoprocessorDebug(void)
{
	CHCP65					cHCP65;
	CHCP65MemoryBoard		cMemory;
	CHCP65CoprocessorBoard	cBoard;
	CHCP65DebugTarget		cTarget;
	uint8					auiBytes[4];
	uint64					uiCycles;
	uint64					uiOther;
	uint32					uiAddress;
	static const uint8		auiProgram[] =
	{
		0x18, 0xFB,					//$8000: CLC; XCE: native.
		0x1A,						//$8002: INC A
		0x80, 0xFD,					//$8003: BRA $8002
	};

	TestCoprocessorMachine(&cHCP65, &cMemory, &cBoard, 2);
	TestCoprocessorLoad(&cHCP65, 0, 0x8000, auiProgram, sizeof(auiProgram));
	TestCoprocessorLoad(&cHCP65, 1, 0x8000, auiProgram, sizeof(auiProgram));
	cTarget.Init(&cHCP65);

	//The CPU, then each fitted coprocessor, each a breakpoint space after Kernel and User; physical memory's watches after them.
	AssertSize(3, cTarget.NumProcessors());
	AssertString("Main", cTarget.GetProcessorTitle(0));
	AssertString("Coprocessor 0", cTarget.GetProcessorTitle(1));
	AssertString("Coprocessor 1", cTarget.GetProcessorTitle(2));
	AssertInt(DEBUG_SPACE_ANY, cTarget.GetProcessorSpace(0));
	AssertInt(3, cTarget.GetProcessorSpace(1));
	AssertInt(4, cTarget.GetProcessorSpace(2));
	AssertSize(4, cTarget.NumBreakpointSpaces());
	AssertString("Coprocessor 1", cTarget.GetBreakpointSpaceName(3));
	AssertSize(4, cTarget.GetPhysicalSpace());
	AssertSize(5, cTarget.NumWatchSpaces());
	AssertTrue(cTarget.GetSpaceBreakpoints(2) == cBoard.GetMPU(0)->GetBreakpoints());
	AssertTrue(cTarget.GetSpaceBreakpoints(4) == NULL);
	AssertFalse(cTarget.SelectProcessor(3));

	//Held in reset, a coprocessor can't be stepped.
	AssertTrue(cTarget.SelectProcessor(1));
	AssertFalse(cTarget.Step());
	AssertInt(0, (int)cBoard.GetMPU(0)->NumCycles());

	//Both run; a breakpoint in coprocessor 1's space stops the computer, as its stop, the other part way.
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFC);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, HCP65_COPROCESSOR_FLAG_ENABLE | 0x03);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xCC);
	AssertTrue(cBoard.IsRunning(0));
	AssertTrue(cBoard.IsRunning(1));
	AssertTrue(cTarget.GetSpaceBreakpoints(3)->Add(0x008003, true));
	AssertTrue(cTarget.SelectProcessor(0));
	uiCycles = cHCP65.GetMPU()->NumCycles();
	cTarget.Run(1000000);
	AssertTrue(cHCP65.GetMPU()->NumCycles() - uiCycles < 10000);
	AssertSize(2, cTarget.GetStoppedProcessor());
	AssertFalse(cTarget.IsAtBreakpoint());
	AssertTrue(cTarget.SelectProcessor(2));
	AssertTrue(cTarget.IsAtBreakpoint());
	AssertInt(0x008003, cTarget.GetProgramAddress());
	AssertInt(4, cTarget.GetCurrentSpace());
	AssertInt(DEBUG_PROCESS_ANY, cTarget.GetCurrentProcess());
	AssertInt(0, (int)cTarget.GetRegisterValue(HCP65_DEBUG_REGISTER_PROCESS));
	AssertInt(0, (int)cTarget.GetRegisterValue(DW65C816R_E));
	AssertTrue(cTarget.GetRegisterValue(DW65C816R_C) == cBoard.GetMPU(1)->GetC());

	//Run on: it goes past the breakpoint and stops there again, one loop on.
	uiAddress = (uint32)cTarget.GetRegisterValue(DW65C816R_C);
	AssertTrue(cTarget.SelectProcessor(0));
	cTarget.Run(1000000);
	AssertSize(2, cTarget.GetStoppedProcessor());
	AssertTrue(cTarget.SelectProcessor(2));
	AssertInt((int)((uiAddress + 1) & 0xFFFF), (int)cTarget.GetRegisterValue(DW65C816R_C));

	//Stepping coprocessor 0 runs one instruction of its, and the others alongside: coprocessor 1 too, its breakpoint off.
	cTarget.EnableAllBreakpoints(false);
	AssertTrue(cTarget.SelectProcessor(1));
	uiAddress = cTarget.GetProgramAddress();
	uiOther = cBoard.GetMPU(1)->NumCycles();
	AssertTrue(cTarget.Step());
	AssertInt((uiAddress == 0x008002) ? 0x008003 : 0x008002, cTarget.GetProgramAddress());
	AssertTrue(cTarget.Step());
	AssertInt(uiAddress, cTarget.GetProgramAddress());
	AssertTrue(cBoard.GetMPU(1)->NumCycles() > uiOther);
	AssertTrue(cTarget.SelectProcessor(0));
	AssertSize(0, cTarget.GetStoppedProcessor());

	//A coprocessor's breakpoint is hit by a step of another processor too.
	cTarget.EnableAllBreakpoints(true);
	AssertTrue(cTarget.SelectProcessor(1));
	for (uiCycles = 0; (uiCycles < 100) && cTarget.Step(); uiCycles++)
	{
	}
	AssertTrue(uiCycles < 100);
	AssertSize(2, cTarget.GetStoppedProcessor());

	//Its memory, chosen or by its space, its 1MB as it sees it.
	auiBytes[0] = 0x5A;
	auiBytes[1] = 0xA5;
	AssertSize(2, cTarget.PokeSpaceMemory(3, 0x101000, auiBytes, 2));
	AssertInt(0x5A, cBoard.GetMemory(1)[0x1000]);
	AssertInt(0xA5, cBoard.GetMemory(1)[0x1001]);
	memset(auiBytes, 0, sizeof(auiBytes));
	AssertTrue(cTarget.SelectProcessor(2));
	AssertSize(2, cTarget.PeekMemory(0x001000, auiBytes, 2));
	AssertInt(0x5A, auiBytes[0]);
	AssertInt(0xA5, auiBytes[1]);
	AssertSize(1, cTarget.PeekSpaceMemory(2, 0x8002, auiBytes, 1));
	AssertInt(0x1A, auiBytes[0]);

	//A register written goes to the chosen one's.
	AssertTrue(cTarget.SetRegisterValue(DW65C816R_X, 0x1234));
	AssertInt(0x1234, cBoard.GetMPU(1)->GetX());
	AssertFalse(cBoard.GetMPU(0)->GetX() == 0x1234);

	//Clearing every breakpoint clears the coprocessors'.
	cTarget.ClearBreakpoints();
	AssertSize(0, cBoard.GetMPU(1)->GetBreakpoints()->NumBreakpoints());

	cTarget.Kill();
	cHCP65.Kill();
	cBoard.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Data watches in a coprocessor's space: its CFastW65C816's, a write it
// makes stopping the computer as its stop, and stepping another processor;
// with none it runs without being cut short.  Stepping one stops at the
// CPU's own watched write, as the CPU's stop.  Its address is watched in
// physical memory too, where the board's window puts it, so the CPU writing
// it there stops it.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65CoprocessorDataWatches(void)
{
	CHCP65					cHCP65;
	CHCP65MemoryBoard		cMemory;
	CHCP65CoprocessorBoard	cBoard;
	CHCP65DebugTarget		cTarget;
	const SDataWatchHit*	psHit;
	uint64					uiCycles;
	size					uiSpace;
	uint32					uiAlias;
	static const uint8		auiCoprocessor[] =
	{
		0x18, 0xFB,					//$8000: CLC; XCE: native.
		0x1A,						//$8002: INC A
		0x8D, 0x00, 0x10,			//$8003: STA $1000
		0x80, 0xFA,					//$8006: BRA $8002
	};
	static const uint8		auiCPU[] =
	{
		0x1A,						//$8000: INC A
		0x8F, 0x00, 0x10, 0x50,		//$8001: STA $501000: coprocessor 1's $1000 in the board's window.
		0x80, 0xF9,					//$8005: BRA $8000
	};

	TestCoprocessorMachine(&cHCP65, &cMemory, &cBoard, 2, auiCPU, sizeof(auiCPU));
	TestCoprocessorLoad(&cHCP65, 0, 0x8000, auiCoprocessor, sizeof(auiCoprocessor));
	TestCoprocessorLoad(&cHCP65, 1, 0x8000, auiCoprocessor, sizeof(auiCoprocessor));
	cTarget.Init(&cHCP65);

	//Each coprocessor's space watches with its own processor's watches; physical memory's after them.
	AssertTrue(cTarget.GetSpaceWatches(2) == cBoard.GetMPU(0)->GetWatches());
	AssertTrue(cTarget.GetSpaceWatches(3) == cBoard.GetMPU(1)->GetWatches());
	AssertTrue(cTarget.GetSpaceWatches(4) == cHCP65.GetPhysicalDataWatches());

	//A coprocessor's address is in the board's window at n x 1MB, its 1MB's mirrors folded; the window first seen is a change.
	AssertTrue(cTarget.TakeWatchAliasesChanged());
	AssertFalse(cTarget.TakeWatchAliasesChanged());
	AssertTrue(cTarget.GetWatchAlias(3, DEBUG_PROCESS_ANY, 0x001000, &uiSpace, &uiAlias));
	AssertSize(4, uiSpace);
	AssertInt(TEST_COPROCESSOR_WINDOW + HCP65_COPROCESSOR_MEMORY_SIZE + 0x1000, uiAlias);
	AssertTrue(cTarget.GetWatchAlias(2, DEBUG_PROCESS_ANY, 0x121000, &uiSpace, &uiAlias));
	AssertInt(TEST_COPROCESSOR_WINDOW + 0x21000, uiAlias);

	//Both run; coprocessor 1 writing its watched $1000 stops the computer soon after, as its stop, after the store.
	AssertTrue(cTarget.GetSpaceWatches(3)->GetWrites()->Add(0x001000, true));
	cTarget.WatchesChanged();
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFC);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, HCP65_COPROCESSOR_FLAG_ENABLE | 0x03);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xCC);
	AssertTrue(cTarget.SelectProcessor(0));
	uiCycles = cHCP65.GetMPU()->NumCycles();
	cTarget.Run(1000000);
	AssertTrue(cHCP65.GetMPU()->NumCycles() - uiCycles < 10000);
	AssertSize(2, cTarget.GetStoppedProcessor());
	AssertFalse(cBoard.IsHit(0));
	AssertTrue(cTarget.SelectProcessor(2));
	AssertFalse(cTarget.IsAtBreakpoint());
	AssertTrue(cTarget.IsAtWatch());
	psHit = cTarget.GetWatchHit();
	AssertTrue(psHit->bWrite);
	AssertInt(0x001000, psHit->uiAddress);
	AssertInt(0x008006, cTarget.GetProgramAddress());

	//Stepping coprocessor 0 runs coprocessor 1 alongside, which stops it at its next write.
	AssertTrue(cTarget.SelectProcessor(1));
	for (uiCycles = 0; (uiCycles < 100) && cTarget.Step(); uiCycles++)
	{
	}
	AssertTrue(uiCycles < 100);
	AssertSize(2, cTarget.GetStoppedProcessor());

	//With no watches they run on to the end of the run.
	cTarget.GetSpaceWatches(3)->Clear();
	cTarget.WatchesChanged();
	AssertTrue(cTarget.SelectProcessor(0));
	uiCycles = cHCP65.GetMPU()->NumCycles();
	cTarget.Run(1000000);
	AssertTrue(cHCP65.GetMPU()->NumCycles() - uiCycles >= 1000000);
	AssertSize(0, cTarget.GetStoppedProcessor());
	AssertFalse(cTarget.IsAtWatch());

	//Stepping coprocessor 0 stops at the CPU's own watched write (in kernel mode's space), as the CPU's stop.
	AssertTrue(cTarget.GetSpaceWatches(0)->GetWrites()->Add(0x501000, true));
	cTarget.WatchesChanged();
	AssertTrue(cTarget.SelectProcessor(1));
	for (uiCycles = 0; (uiCycles < 100) && cTarget.Step(); uiCycles++)
	{
	}
	AssertTrue(uiCycles < 100);
	AssertSize(0, cTarget.GetStoppedProcessor());
	AssertTrue(cHCP65.GetMPU()->IsAtWatch());
	cTarget.GetSpaceWatches(0)->Clear();
	cTarget.WatchesChanged();
	AssertTrue(cTarget.SelectProcessor(0));

	//Stopped, with their memory on the main bus: the CPU writing coprocessor 1's $1000 in the window is seen at its alias.
	TestCoprocessorHalt(&cHCP65, 0x03);
	AssertTrue(cTarget.GetSpaceWatches(4)->GetWrites()->Add(TEST_COPROCESSOR_WINDOW + HCP65_COPROCESSOR_MEMORY_SIZE + 0x1000, true));
	cTarget.WatchesChanged();
	uiCycles = cHCP65.GetMPU()->NumCycles();
	cTarget.Run(1000000);
	AssertTrue(cHCP65.GetMPU()->NumCycles() - uiCycles < 100);
	AssertSize(0, cTarget.GetStoppedProcessor());
	AssertTrue(cTarget.IsAtWatch());
	psHit = cTarget.GetOtherWatchHit(&uiSpace);
	AssertSize(4, uiSpace);
	AssertInt(TEST_COPROCESSOR_WINDOW + HCP65_COPROCESSOR_MEMORY_SIZE + 0x1000, psHit->uiAddress);
	AssertInt((int)(uint8)cHCP65.GetMPU()->GetC(), cBoard.GetMemory(1)[0x1000]);

	cTarget.Kill();
	cHCP65.Kill();
	cBoard.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A coprocessor's program counted in its space: the target gives
// coprocessor 0 the profiler counting in its space, and not coprocessor 1,
// which runs the same program, nor the CPU.  Each call of its leaf is
// counted, as its accumulator counts them.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65CoprocessorProfile(void)
{
	CHCP65					cHCP65;
	CHCP65MemoryBoard		cMemory;
	CHCP65CoprocessorBoard	cBoard;
	CHCP65DebugTarget		cTarget;
	CDebugProfilers			cProfilers;
	CAsmProfileProgram		cProgram;
	CAsmProfileCounts		cCounts;
	CArrayChar				acProgram;
	CArrayChar				acCounts;
	SAsmProfileRange*		psFunction;
	SAsmProfileLineStart*	psLine;
	uint64					ulliCalls;
	static const uint8		auiMain[] =
	{
		0x18, 0xFB,					//$8000: CLC; XCE: native.
		0x20, 0x00, 0x90,			//$8002: JSR $9000
		0x80, 0xFB,					//$8005: BRA $8002
	};
	static const uint8		auiLeaf[] =
	{
		0x1A,						//$9000: INC A
		0x60,						//$9001: RTS
	};

	TestCoprocessorMachine(&cHCP65, &cMemory, &cBoard, 2);
	TestCoprocessorLoad(&cHCP65, 0, 0x9000, auiLeaf, sizeof(auiLeaf));
	TestCoprocessorLoad(&cHCP65, 0, 0x8000, auiMain, sizeof(auiMain));
	TestCoprocessorLoad(&cHCP65, 1, 0x9000, auiLeaf, sizeof(auiLeaf));
	TestCoprocessorLoad(&cHCP65, 1, 0x8000, auiMain, sizeof(auiMain));
	cTarget.Init(&cHCP65);

	cProgram.Init();
	psFunction = cProgram.masFunctions.Add();
	psFunction->uiStart = 0x8002;
	psFunction->uiEnd = 0x8007;
	psFunction = cProgram.masFunctions.Add();
	psFunction->uiStart = 0x9000;
	psFunction->uiEnd = 0x9002;
	psLine = cProgram.masLines.Add();
	psLine->uiAddress = 0x8002;
	psLine->uiCounted = 1;
	psLine = cProgram.masLines.Add();
	psLine->uiAddress = 0x8007;
	psLine->uiCounted = 0;
	psLine = cProgram.masLines.Add();
	psLine->uiAddress = 0x9000;
	psLine->uiCounted = 1;
	psLine = cProgram.masLines.Add();
	psLine->uiAddress = 0x9002;
	psLine->uiCounted = 0;
	acProgram.Init();
	AssertTrue(WriteDebugProfileProgram(&cProgram, &acProgram));
	cProfilers.Init();
	AssertNotNull(cProfilers.Start(DEBUG_PROFILE_FIRST, acProgram.GetData(), acProgram.NumElements(), cTarget.GetProcessorSpace(1), DEBUG_PROCESS_ANY));
	cTarget.SetProfilers(&cProfilers);

	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xFC);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, HCP65_COPROCESSOR_FLAG_ENABLE | 0x03);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0xCC);
	cTarget.Run(100000);

	acCounts.Init();
	AssertTrue(cProfilers.End(cProfilers.Get(DEBUG_PROFILE_FIRST), &acCounts));
	AssertFalse(cProfilers.IsCounting());
	cTarget.SetProfilers(NULL);
	cCounts.Init();
	AssertTrue(ReadDebugProfileCounts(&cCounts, acCounts.GetData(), acCounts.NumElements()));
	AssertTrue(cCounts.Fits(&cProgram));
	ulliCalls = cCounts.masFunctions.Get(1)->ulliCalls;
	AssertTrue(ulliCalls > 1000);
	AssertTrue(((ulliCalls - cBoard.GetMPU(0)->GetC()) & 0xFF) <= 1);
	AssertTrue(cBoard.GetMPU(1)->GetC() != 0);
	AssertTrue(cCounts.masLines.Get(2)->ulliInstructions >= 2 * ulliCalls - 1);

	cCounts.Kill();
	acCounts.Kill();
	cProfilers.Kill();
	acProgram.Kill();
	cProgram.Kill();
	cTarget.Kill();
	cHCP65.Kill();
	cBoard.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65Coprocessor(void)
{
	BeginTests();
	DataMemoryInit();

	TestHCP65CoprocessorRegisters();
	TestHCP65CoprocessorRun();
	TestHCP65CoprocessorClock();
	TestHCP65CoprocessorFour();
	TestHCP65CoprocessorMachineFile();
	TestHCP65CoprocessorProgram();
	TestHCP65CoprocessorDebug();
	TestHCP65CoprocessorDataWatches();
	TestHCP65CoprocessorProfile();

	DataMemoryKill();
	TestStatistics();
}
