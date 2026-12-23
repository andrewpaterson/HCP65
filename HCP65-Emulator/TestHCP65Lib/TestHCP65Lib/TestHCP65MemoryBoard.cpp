#include "TestLib/Assert.h"
#include "TestHCP65Machine.h"


//////////////////////////////////////////////////////////////////////////
//
// Fill mode: memory is filled at reset, and a main memory bank when the
// kernal's debug port says it was given to a process.  Off, nothing is.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65MemoryFill(void)
{
	CHCP65				cHCP65;
	CHCP65MemoryBoard	cMemory;
	uint8*				puiBank;

	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	TestHCP65AddMemory(&cHCP65, &cMemory);
	puiBank = TestHCP65Main(&cHCP65, 0x300000);
	cHCP65.Reset();
	AssertInt(0, puiBank[0]);
	cHCP65.FillMainMemoryBank(0x30);
	AssertInt(0, puiBank[0]);

	cHCP65.SetMemoryFill(true);
	cHCP65.Reset();
	AssertInt(HCP65_DEBUG_FILL_BYTE, puiBank[0]);
	AssertInt(HCP65_DEBUG_FILL_BYTE, cHCP65.GetMPURAM()[0x1234]);
	puiBank[0xFFFF] = 0;
	puiBank[0x10000] = 0;
	cHCP65.FillMainMemoryBank(0x30);
	AssertInt(HCP65_DEBUG_FILL_BYTE, puiBank[0xFFFF]);
	AssertInt(0, puiBank[0x10000]);
	cHCP65.FillMainMemoryBank(0x80);  //No memory there.
	cHCP65.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The memory boards and the main memory channel: each socket's 4MB in the
// window its registers give it (chip A the lower 2MB), nothing where no
// chip answers, the first socket's where two share a window.  The
// registers repeat every 8 bytes and read nothing; the device enables
// don't reach them, and nor does the system reset: they are latches.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65MemoryBoardChannel(void)
{
	CHCP65				cHCP65;
	CHCP65MemoryBoard	cV;
	CHCP65MemoryBoard	cX;

	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	cV.Init();
	cX.Init();
	AssertFalse(cHCP65.SetDevice(HCP65_MEMORY_CHANNEL_SLOT, &cV));
	AssertTrue(cHCP65.SetDevice(18, &cV));
	AssertTrue(cHCP65.SetDevice(3, &cX));
	AssertInt(0x1A, cHCP65.Read(0x118000));		//X's device ROM: its magic, $C0DAFE1A.
	AssertInt(DEVICE_MAIN_BUS_WINDOW_A | DEVICE_MAIN_BUS_WINDOW_B, cX.Read(DEVICE_ROM_MAIN_BUS_OFFSET));

	//Both in window 0: V answers, before X in the channel's order.
	AssertTrue(cHCP65.MainMemoryAt(0x000000) == cV.GetMemoryChip(0));
	AssertTrue(cHCP65.MainMemoryAt(0x3FFFFF) == cV.GetMemoryChip(1) + 0x1FFFFF);
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == NULL);
	AssertInt(0xFF, cHCP65.Read(0x400000));

	//V in window 1 (register 0, D7-D6), X in window 2 (register 1, D3-D2).
	cHCP65.Write(0x108000, 1 << 6);
	cHCP65.Write(0x108001, 2 << 2);
	AssertInt(0xFF, cHCP65.Read(0x108000));
	AssertTrue(cHCP65.MainMemoryAt(0x200000) == NULL);
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == cV.GetMemoryChip(0));
	AssertTrue(cHCP65.MainMemoryAt(0x600000) == cV.GetMemoryChip(1));
	AssertTrue(cHCP65.MainMemoryAt(0x800000) == cX.GetMemoryChip(0));
	AssertTrue(cHCP65.MainMemoryAt(0xBFFFFF) == cX.GetMemoryChip(1) + 0x1FFFFF);
	AssertTrue(cHCP65.MainMemoryAt(0xC00000) == NULL);
	cHCP65.Write(0x612345, 0x5A);
	AssertInt(0x5A, cV.GetMemoryChip(1)[0x12345]);
	AssertInt(0x5A, cHCP65.Read(0x612345));
	cHCP65.Write(0xC00000, 0x5A);
	AssertInt(0xFF, cHCP65.Read(0xC00000));

	//The device enables don't clear the registers; a write 8 bytes on is register 0 again.
	cHCP65.SetDeviceEnables(0);
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == cV.GetMemoryChip(0));
	cHCP65.Write(0x108008, 3 << 6);
	AssertTrue(cHCP65.MainMemoryAt(0xC00000) == cV.GetMemoryChip(0));
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == NULL);

	//The reset keeps the windows and the memory.
	cHCP65.Reset();
	AssertTrue(cHCP65.MainMemoryAt(0xC00000) == cV.GetMemoryChip(0));
	AssertTrue(cHCP65.MainMemoryAt(0x800000) == cX.GetMemoryChip(0));
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == NULL);
	AssertInt(0x5A, cV.GetMemoryChip(1)[0x12345]);

	//Both back in window 0.
	cHCP65.Write(0x108000, 0);
	cHCP65.Write(0x108001, 0);
	AssertTrue(cHCP65.MainMemoryAt(0x200000) == cV.GetMemoryChip(1));

	//Taken out, its memory is gone.
	AssertTrue(cHCP65.SetDevice(18, NULL));
	AssertTrue(cHCP65.MainMemoryAt(0x000000) == cX.GetMemoryChip(0));

	//Mainboard Full's sockets 6 (S: register 0, D1-D0) and 5 (T: D3-D2).
	AssertTrue(cHCP65.SetDevice(3, NULL));
	AssertTrue(cHCP65.SetDevice(6, &cV));
	AssertTrue(cHCP65.SetDevice(5, &cX));
	cHCP65.Write(0x108000, (2 << 2) | 1);
	AssertTrue(cHCP65.MainMemoryAt(0x000000) == NULL);
	AssertTrue(cHCP65.MainMemoryAt(0x400000) == cV.GetMemoryChip(0));
	AssertTrue(cHCP65.MainMemoryAt(0x600000) == cV.GetMemoryChip(1));
	AssertTrue(cHCP65.MainMemoryAt(0x800000) == cX.GetMemoryChip(0));
	cHCP65.Kill();
	cX.Kill();
	cV.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65MemoryBoard(void)
{
	BeginTests();

	TestHCP65MemoryFill();
	TestHCP65MemoryBoardChannel();

	TestStatistics();
}
