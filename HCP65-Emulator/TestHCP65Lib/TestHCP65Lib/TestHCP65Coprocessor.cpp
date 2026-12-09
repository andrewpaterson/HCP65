#include <stdio.h>
#include <string.h>
#include "BaseLib/FileUtil.h"
#include "BaseLib/TextFile.h"
#include "BaseLib/DataMemory.h"
#include "BaseLib/Timer.h"
#include "TestLib/Assert.h"
#include "HCP65Lib/HCP65Coprocessor.h"
#include "HCP65Lib/HCP65Mainboard.h"
#include "TestHCP65Machine.h"


#define TEST_COPROCESSOR_SLOT		3				//Socket X: the channel's register 1, D3-D2.
#define TEST_COPROCESSOR_DEVICE		0x118000		//Slot 3 in kernel mode.
#define TEST_COPROCESSOR_REGISTERS	(TEST_COPROCESSOR_DEVICE + HCP65_COPROCESSOR_REGISTERS)
#define TEST_COPROCESSOR_WINDOW		0x400000		//Window 1.


//////////////////////////////////////////////////////////////////////////
//
// The board in socket X with its window at $400000 (window 1), and the
// test's memory board in window 0.  The CPU runs a BRA to itself, and the
// board is out of reset.
//
//////////////////////////////////////////////////////////////////////////
static void TestCoprocessorMachine(CHCP65* pcHCP65, CHCP65MemoryBoard* pcMemory, CHCP65CoprocessorBoard* pcBoard, int iFitted)
{
	static const uint8	auiLoop[] = { 0x80, 0xFE };		//BRA *

	pcHCP65->Init(TEST_HCP65_CLOCK_RATE);
	TestHCP65AddMemory(pcHCP65, pcMemory);
	pcBoard->Init(iFitted);
	AssertTrue(pcHCP65->SetDevice(TEST_COPROCESSOR_SLOT, pcBoard));
	TestHCP65Program(pcHCP65, auiLoop, sizeof(auiLoop));
	pcHCP65->Reset();
	pcHCP65->Write(0x108001, 1 << 2);
	pcHCP65->SetDeviceEnables(1 << TEST_COPROCESSOR_SLOT);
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

	AssertInt(0xFF, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER));
	AssertInt(0x00, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS));
	AssertInt(0x00, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_LOW));
	AssertInt(0x0F, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_STATE_HIGH));
	AssertInt(0xFF, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_CLEAR_INTERRUPT));
	AssertInt(0xFF, cHCP65.Read(TEST_COPROCESSOR_DEVICE + 0x800));

	//Every coprocessor's memory is on the main bus.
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
	AssertInt(0xFF, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER));
	AssertTrue(cHCP65.MainMemoryAt(0x512345) == cBoard.GetMemory(1) + 0x12345);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER, 0x00);
	cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, 0x4F);
	AssertInt(0xFF, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_REGISTER));
	AssertInt(0x00, cHCP65.Read(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS));
	cHCP65.SetDeviceEnables(1 << TEST_COPROCESSOR_SLOT);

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
// The hand-over as the driver does it (CoprocessorPlan H8: CRun in one
// write, CAccess in another): load through the window, give the memory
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

	//The system reset: stopped, in reset, its memory on the main bus, INT cleared; the memory is kept.
	cHCP65.Reset();
	AssertFalse(cBoard.IsInterruptSet(0));
	AssertFalse(cBoard.IsRunning(0));
	AssertTrue(cBoard.HasAccess(0));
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
	AssertTrue(uiCycles + 8 >= (cHCP65.NumCycles() - uiStart) * 4);
	AssertTrue(uiCycles <= (cHCP65.NumCycles() - uiStart) * 4 + 8);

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

	//Coprocessor 0 interrupts after about 1300 of its cycles, 330 of the CPU's: the run's chunks end often enough to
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
	AssertTrue(cHCP65.NumCycles() - uiStart < 330 + HCP65_COPROCESSOR_QUANTUM + 100);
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
// coprocessors, for deciding whether they need threads of their own
// (CoprocessorPlan A4): printed, not checked.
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
	AssertTrue(uiCoprocessorCycles + 64 >= uiCPUCycles * 16);
	printf("Coprocessors: 4 at 40MHz ran %llu cycles beside %llu of a 10MHz CPU's (%.3fs of the machine) in %lldms\n", (unsigned long long)uiCoprocessorCycles, (unsigned long long)uiCPUCycles, (double)uiCPUCycles / TEST_HCP65_CLOCK_RATE, (long long)iMillis);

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
	cHCP65.Init(TEST_HCP65_CLOCK_RATE);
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
	AssertTrue(cText.mcText.Contains("Type=\"Coprocessor Board\" Coprocessors=\"4\" ClockRate=\"40000000\""));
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

	DataMemoryKill();
	TestStatistics();
}
