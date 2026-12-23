#include "HCP65Lib/HCP65Audio.h"
#include "TestLib/Assert.h"
#include "TestHCP65Machine.h"


//////////////////////////////////////////////////////////////////////////
//
// The sound board in a 128KB socket: its ROM, registers and sample RAMs,
// the samples it plays, and its interrupt on the sample tick that reaches
// the interrupt address.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65AudioBoard(void)
{
	CHCP65				cHCP65;
	CHCP65Audio			cAudio;
	CHCP65MemoryBoard	cMemory;
	uint8*				puiRAM;
	uint8				auiFrames[64];
	uint32		uiFrames;
	uint64		uiEnableCycle;
	uint64		uiDue;
	int			i;

	static const uint8 auiIrq[] = {
		0xAF, 0x00, 0x04, 0x18,		//lda $180400 (flags)
		0x8F, 0x10, 0x00, 0x20,		//sta $200010
		0xAF, 0x02, 0x04, 0x18,		//lda $180402 (counter low)
		0x8F, 0x11, 0x00, 0x20,		//sta $200011
		0xDB };						//stp

	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	TestHCP65AddMemory(&cHCP65, &cMemory);
	cAudio.Init();
	AssertFalse(cHCP65.SetDevice(3, &cAudio));
	AssertTrue(cHCP65.SetDevice(16, &cAudio));
	puiRAM = TestHCP65WaitingKernal(&cHCP65, 0x8200, 0x8300);
	TestHCP65Put(puiRAM, 0x8200, auiIrq, sizeof(auiIrq));
	for (i = 0; i < HCP65_AUDIO_RAM_SIZE; i++)
	{
		cAudio.GetRAMA()[i] = (uint8)i;
		cAudio.GetRAMB()[i] = (uint8)(255 - i);
	}

	cHCP65.Reset();
	AssertTrue(cAudio.IsHeldInReset());
	cHCP65.Write(0x100005, 0x01);
	AssertFalse(cAudio.IsHeldInReset());
	AssertInt(0x01, cHCP65.Read(0x100005));
	AssertInt(0x1A, cHCP65.Read(0x180000));		//The device ROM's magic, $C0DAFE1A.
	cHCP65.Write(0x180402, 0x10);
	cHCP65.Write(0x180403, 0x00);
	cHCP65.Write(0x180404, 0x13);
	cHCP65.Write(0x180405, 0x00);
	cHCP65.Write(0x180406, 0x12);
	cHCP65.Write(0x180407, 0x00);
	uiEnableCycle = cHCP65.NumCycles();
	cHCP65.Write(0x180400, 0xC0);
	AssertInt(0x40, cHCP65.Read(0x180420));
	AssertInt(32768, cAudio.GetSampleRate());

	cHCP65.Run(100000);
	AssertTrue(cHCP65.IsStopped());
	AssertInt(0xC0, *TestHCP65Main(&cHCP65, 0x200010));
	AssertInt(0x12, *TestHCP65Main(&cHCP65, 0x200011));
	uiDue = cHCP65.CycleOfCrystalTick(cHCP65.CrystalTick(uiEnableCycle) + 2);
	AssertTrue(cHCP65.NumCycles() >= uiDue);
	AssertTrue(cHCP65.NumCycles() < uiDue + 60);
	AssertInt(0, cHCP65.Read(0x100002) & 0x01);

	uiFrames = cAudio.ReadFrames(auiFrames, 32);
	AssertInt(2, uiFrames);
	AssertInt(0x10, auiFrames[0]);
	AssertInt(0xEF, auiFrames[1]);
	AssertInt(0x11, auiFrames[2]);
	AssertInt(0xEE, auiFrames[3]);
	cHCP65.Write(0x180401, 0);
	AssertFalse(cAudio.IsInterrupting());
	AssertInt(1, cHCP65.Read(0x100002) & 0x01);

	//The loop 10, 11, 12, 13, 10 ... at 8192Hz.
	cHCP65.Write(0x180400, 0x42);
	cAudio.CatchUp(cHCP65.NumCycles() + cHCP65.CycleOfCrystalTick(4 * 8) - 1);
	uiFrames = cAudio.ReadFrames(auiFrames, 32);
	AssertTrue((uiFrames >= 7) && (uiFrames <= 8));
	AssertInt(0x12, auiFrames[0]);
	AssertInt(0x13, auiFrames[2]);
	AssertInt(0x10, auiFrames[4]);
	AssertInt(0x11, auiFrames[6]);

	cHCP65.Kill();
	cAudio.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The program itself enables the sound board and its interrupt, inside one
// long Run: the interrupt comes on the 100th sample.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65AudioFromProgram(void)
{
	CHCP65		cHCP65;
	CHCP65Audio	cAudio;
	uint8*		puiRAM;

	static const uint8 auiProgram[] = {
		0x18, 0xFB,								//clc  xce
		0xA9, 0x02, 0x8F, 0x05, 0x00, 0x10,		//lda #2  sta $100005 (enable device 17)
		0xA9, 0x00, 0x8F, 0x02, 0x04, 0x1A,		//lda #0  sta $1A0402 (start)
		0xA9, 0x64, 0x8F, 0x06, 0x04, 0x1A,		//lda #100  sta $1A0406 (interrupt)
		0xA9, 0xC3, 0x8F, 0x00, 0x04, 0x1A,		//lda #$C3  sta $1A0400 (enable, interrupt, 4096Hz)
		0x58,									//cli
		0xCB, 0x80, 0xFD };						//wai  bra -3

	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	cAudio.Init();
	cHCP65.SetDevice(17, &cAudio);
	TestHCP65Program(&cHCP65, auiProgram, sizeof(auiProgram));
	puiRAM = cHCP65.GetMPURAM();
	puiRAM[0xFFEE] = 0x00;
	puiRAM[0xFFEF] = 0x82;
	puiRAM[0x8200] = 0xDB;
	cHCP65.Reset();
	cHCP65.Run(10000000);
	AssertTrue(cHCP65.IsStopped());
	AssertInt(100, cAudio.GetCounter());
	AssertInt(100, cAudio.NumFrames());
	AssertTrue(cHCP65.NumCycles() > cHCP65.CycleOfCrystalTick(796));
	AssertTrue(cHCP65.NumCycles() < cHCP65.CycleOfCrystalTick(804));
	cHCP65.Kill();
	cAudio.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65Audio(void)
{
	BeginTests();

	TestHCP65AudioBoard();
	TestHCP65AudioFromProgram();

	TestStatistics();
}
