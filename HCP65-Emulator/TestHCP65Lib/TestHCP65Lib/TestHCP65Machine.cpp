#include <stdio.h>
#include <string.h>
#include "BaseLib/Chars.h"
#include "BaseLib/DataMemory.h"
#include "BaseLib/FileUtil.h"
#include "BaseLib/StdRandom.h"
#include "BaseLib/TextFile.h"
#include "BaseLib/XMLFile.h"
#include "DeviceRomLib/DeviceROMSchematic.h"
#include "HCP65Lib/HCP65Audio.h"
#include "HCP65Lib/HCP65Mainboard.h"
#include "HCP65Lib/HCP65SDCard.h"
#include "HCP65Lib/HCP65UART.h"
#include "HCP65Lib/HCP65VIA.h"
#include "HCP65Lib/HCP65PS2.h"
#include "HCP65Lib/HCP65Video.h"
#include "HCP65Lib/HCP65Blitter.h"
#include "HCP65Lib/HCP65Graphics.h"
#include "HCP65Lib/HCP65LCD.h"
#include "HCP65Lib/HCP65Coprocessor.h"
#include "HCP65Lib/HCP65ProcessorDevices.h"
#include "HCP65Lib/HCP65Machine.h"
#include "HCP65Lib/HCP65Registers.h"
#include "TestLib/Assert.h"
#include "TestHCP65Machine.h"


#define TEST_HCP65_BOARDS		".." _FS_ ".." _FS_ ".." _FS_ "DeviceROM" _FS_ "Boards"
#define TEST_HCP65_KICAD		".." _FS_ ".." _FS_ ".." _FS_ "Kicad" _FS_ "Computer"
#define TEST_HCP65_MEMORY_SOCKET	18		//Socket V: the channel's register 0, D7-D6.


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65Put(uint8* puiMemory, uint32 uiAddress, const uint8* puiBytes, size uiLength)
{
	memcpy(&puiMemory[uiAddress], puiBytes, uiLength);
}


//////////////////////////////////////////////////////////////////////////
//
// A memory board in the test's socket (V, device 18): in window 0 until
// the channel says otherwise, so main memory is $000000 to $3FFFFF, the
// kernel mode part from $200000.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65AddMemory(CHCP65* pcHCP65, CHCP65MemoryBoard* pcMemory)
{
	pcMemory->Init();
	AssertTrue(pcHCP65->SetDevice(TEST_HCP65_MEMORY_SOCKET, pcMemory));
}


//////////////////////////////////////////////////////////////////////////
//
// The byte of main memory at the physical address uiAddress (there must
// be memory there).
//
//////////////////////////////////////////////////////////////////////////
uint8* TestHCP65Main(CHCP65* pcHCP65, uint32 uiAddress)
{
	uint8*	puiMain;

	puiMain = pcHCP65->MainMemoryAt(uiAddress);
	AssertNotNull(puiMain);
	return puiMain;
}


//////////////////////////////////////////////////////////////////////////
//
// A program in ROM and the same in RAM at its address (as the start up's
// copy would leave it), started from $8000 by the reset vector.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65Program(CHCP65* pcHCP65, const uint8* puiProgram, size uiLength)
{
	uint8*	puiROM;
	uint8*	puiRAM;

	puiROM = pcHCP65->GetMPUROM();
	puiRAM = pcHCP65->GetMPURAM();
	TestHCP65Put(puiROM, 0x8000, puiProgram, uiLength);
	TestHCP65Put(puiRAM, 0x8000, puiProgram, uiLength);
	puiROM[0xFFFC] = 0x00;
	puiROM[0xFFFD] = 0x80;
}


//////////////////////////////////////////////////////////////////////////
//
// The reset vector and the code before the first xce come from ROM (ROM
// is at 0); xce swaps RAM to 0.  RTI from kernel mode enters user mode (the
// interrupt depth goes to 0): the pulls come from the user's stack, through
// the process's remap table.  BRK goes back to kernel mode, pushing on the
// user's stack.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65BootAndUserMode(void)
{
	CHCP65				cHCP65;
	CHCP65MemoryBoard	cMemory;
	uint8*				puiROM;
	uint8*				puiRAM;
	uint8*				puiMain;

	static const uint8 auiKernal[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xA9, 0x22,					//8002 lda #$22 (ROM's copy has #$11)
		0x8F, 0x00, 0x00, 0x20,		//8004 sta $200000
		0xA9, 0xFE,					//8008 lda #$FE
		0x8F, 0x08, 0x00, 0x10,		//800A sta $100008 (process ID)
		0xA2, 0xF0,					//800E ldx #$F0
		0x9A,						//8010 txs
		0x40 };						//8011 rti
	static const uint8 auiUser[] = {
		0xA9, 0x33,					//lda #$33
		0x8D, 0x34, 0x12,			//sta $1234
		0x00, 0x00 };				//brk

	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	puiROM = cHCP65.GetMPUROM();
	puiRAM = cHCP65.GetMPURAM();
	TestHCP65AddMemory(&cHCP65, &cMemory);
	puiMain = TestHCP65Main(&cHCP65, 0x220000);
	TestHCP65Program(&cHCP65, auiKernal, sizeof(auiKernal));
	puiROM[0x8003] = 0x11;
	puiRAM[0x8100] = 0xDB;									//stp
	puiRAM[0xFFE6] = 0x00;									//Native BRK vector.
	puiRAM[0xFFE7] = 0x81;
	puiRAM[HCP65_REMAP_TABLE + 0xFE00 + 0] = 0x22;			//Process $FE's bank 0 is bank $22.

	TestHCP65Put(puiMain, 0x9000, auiUser, sizeof(auiUser));
	puiMain[0x00F1] = 0x34;	//P
	puiMain[0x00F2] = 0x00;	//PCL
	puiMain[0x00F3] = 0x90;	//PCH
	puiMain[0x00F4] = 0x00;	//PBR

	cHCP65.Reset();
	AssertTrue(cHCP65.IsKernelMode());
	AssertInt(1, cHCP65.GetInterruptDepth());
	AssertFalse(cHCP65.IsNativeLatched());

	cHCP65.Run(1000);
	AssertTrue(cHCP65.IsStopped());
	AssertTrue(cHCP65.IsNativeLatched());
	AssertInt(0x22, *TestHCP65Main(&cHCP65, 0x200000));
	AssertInt(0xFE, cHCP65.GetProcessID());
	AssertInt(0x33, puiMain[0x1234]);
	AssertInt(1, cHCP65.GetInterruptDepth());
	AssertTrue(cHCP65.IsKernelMode());
	AssertInt(0x00, puiMain[0x00F4]);
	AssertInt(0x90, puiMain[0x00F3]);
	AssertInt(0x07, puiMain[0x00F2]);
	AssertInt(0x8101, cHCP65.GetMPU()->GetProgramCounter());
	cHCP65.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Native mode, NMIs unmasked (the reset's vector pull masked them) and
// interrupts on, then waits; uiIrqHandler and uiNmiHandler are the native
// vectors.
//
//////////////////////////////////////////////////////////////////////////
uint8* TestHCP65WaitingKernal(CHCP65* pcHCP65, uint16 uiIrqHandler, uint16 uiNmiHandler)
{
	uint8*	puiRAM;

	static const uint8 auiProgram[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xA9, 0x10,					//8002 lda #$10
		0x8F, 0x07, 0x00, 0x10,		//8004 sta $100007	NMI State: enable.
		0x58,						//8008 cli
		0xCB,						//8009 wai
		0x80, 0xFD };				//800A bra 8009

	TestHCP65Program(pcHCP65, auiProgram, sizeof(auiProgram));
	puiRAM = pcHCP65->GetMPURAM();
	puiRAM[0xFFEE] = (uint8)uiIrqHandler;
	puiRAM[0xFFEF] = (uint8)(uiIrqHandler >> 8);
	puiRAM[0xFFEA] = (uint8)uiNmiHandler;
	puiRAM[0xFFEB] = (uint8)(uiNmiHandler >> 8);
	return puiRAM;
}


//////////////////////////////////////////////////////////////////////////
//
// The NMI timer starts when the processor first goes native and latches
// its NMI source every 2^(21 - 2 * speed) crystal ticks.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65Timer(void)
{
	CHCP65	cHCP65;
	uint8*	puiRAM;
	uint64	uiDue;

	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	puiRAM = TestHCP65WaitingKernal(&cHCP65, 0x8200, 0x8300);
	puiRAM[0x8300] = 0xDB;
	cHCP65.Reset();
	cHCP65.Write(0x100006, 7);
	cHCP65.Run(2000000);
	AssertTrue(cHCP65.IsStopped());
	AssertInt(0x01, cHCP65.Read(0x100007) & 0x11);		//Latched; the NMI's vector pull masked NMIs.
	uiDue = cHCP65.CycleOfCrystalTick(128);
	AssertTrue(cHCP65.NumCycles() >= uiDue);
	AssertTrue(cHCP65.NumCycles() < uiDue + 60);
	cHCP65.Write(0x100007, 0x01);
	AssertInt(0, cHCP65.Read(0x100007) & 0x01);
	cHCP65.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Every vector pull masks the NMI and every RTI unmasks it (the Kernal
// Mode board's Enter Interrupt and RTI on the MPU NMI board's mask), the
// reset's too.  A COP handler spinning for several of the timer's ticks
// sees the source latched and masked and takes no NMI; its RTI unmasks it
// and the NMI comes straight after, at the instruction after the COP.
// Then COPs back to back with a handler that only returns: a tick whose
// edge came in a COP's cycles before its vector pull is taken as the COP's
// sequence ends, before its handler's first instruction (the hole the masks
// leave, which the processor latching the edge itself makes).
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65NMIMask(void)
{
	CHCP65	cHCP65;
	uint8*	puiRAM;

	static const uint8 auiOne[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xA9, 0x07,					//8002 lda #$07
		0x8F, 0x06, 0x00, 0x10,		//8004 sta $100006	Timer Speed Select: fastest.
		0xA9, 0x10,					//8008 lda #$10
		0x8F, 0x07, 0x00, 0x10,		//800A sta $100007	NMI State: enable.
		0x02, 0x00,					//800E cop #0
		0xDB };						//8010 stp
	static const uint8 auiCopSpin[] = {
		0xAF, 0x07, 0x00, 0x10,		//8200 lda $100007
		0x8D, 0x00, 0x03,			//8204 sta $0300	NMI State in the handler.
		0xA2, 0x00,					//8207 ldx #0
		0xA0, 0x00,					//8209 ldy #0		About 330,000 cycles.
		0x88,						//820B dey
		0xD0, 0xFD,					//820C bne $820B
		0xCA,						//820E dex
		0xD0, 0xF8,					//820F bne $8209
		0xAF, 0x07, 0x00, 0x10,		//8211 lda $100007
		0x8D, 0x01, 0x03,			//8215 sta $0301	NMI State after the spin.
		0xAD, 0x10, 0x03,			//8218 lda $0310
		0x8D, 0x02, 0x03,			//821B sta $0302	NMIs taken during it.
		0x40 };						//821E rti
	static const uint8 auiNmi[] = {
		0xEE, 0x10, 0x03,			//8300 inc $0310	NMIs taken.
		0xA3, 0x03,					//8303 lda 3,s		The return address's PCH.
		0x8D, 0x05, 0x03,			//8305 sta $0305
		0xC9, 0x82,					//8308 cmp #$82
		0xD0, 0x0A,					//830A bne $8316
		0xA3, 0x02,					//830C lda 2,s		PCL.
		0x8D, 0x04, 0x03,			//830E sta $0304
		0xD0, 0x03,					//8311 bne $8316
		0xEE, 0x12, 0x03,			//8313 inc $0312	At the COP handler's first instruction.
		0xA3, 0x02,					//8316 lda 2,s
		0x8D, 0x04, 0x03,			//8318 sta $0304
		0xA9, 0x01,					//831B lda #$01
		0x8F, 0x07, 0x00, 0x10,		//831D sta $100007	The timer's source cleared.
		0x40 };						//8321 rti
	static const uint8 auiCops[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xA9, 0x07,					//8002 lda #$07
		0x8F, 0x06, 0x00, 0x10,		//8004 sta $100006
		0xA9, 0x10,					//8008 lda #$10
		0x8F, 0x07, 0x00, 0x10,		//800A sta $100007
		0x02, 0x00,					//800E cop #0
		0x02, 0x00,					//8010 cop #0
		0x02, 0x00,					//8012 cop #0
		0x02, 0x00,					//8014 cop #0
		0x80, 0xF6 };				//8016 bra $800E

	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	TestHCP65Program(&cHCP65, auiOne, sizeof(auiOne));
	puiRAM = cHCP65.GetMPURAM();
	TestHCP65Put(puiRAM, 0x8200, auiCopSpin, sizeof(auiCopSpin));
	TestHCP65Put(puiRAM, 0x8300, auiNmi, sizeof(auiNmi));
	puiRAM[0xFFE4] = 0x00;		//Native COP.
	puiRAM[0xFFE5] = 0x82;
	puiRAM[0xFFEA] = 0x00;		//Native NMI.
	puiRAM[0xFFEB] = 0x83;

	//Reset enables NMIs, but its own vector pull masks them.
	cHCP65.Reset();
	AssertInt(0, cHCP65.Read(0x100007) & HCP65_NMI_ENABLED);

	cHCP65.Run(1000000);
	AssertTrue(cHCP65.IsStopped());
	AssertInt(0, puiRAM[0x0300] & (HCP65_NMI_SOURCES | HCP65_NMI_ENABLED));
	AssertInt(HCP65_NMI_TIMER, puiRAM[0x0301] & (HCP65_NMI_SOURCES | HCP65_NMI_ENABLED));
	AssertInt(0, puiRAM[0x0302]);
	AssertInt(1, puiRAM[0x0310]);
	AssertInt(0x80, puiRAM[0x0305]);
	AssertInt(0x10, puiRAM[0x0304]);
	AssertInt(0x8011, cHCP65.GetMPU()->GetProgramAddress() & 0xFFFF);
	AssertInt(HCP65_NMI_ENABLED, cHCP65.Read(0x100007) & (HCP65_NMI_SOURCES | HCP65_NMI_ENABLED));

	//COPs back to back for 100 ticks of about 39,000 cycles: some ticks come in a COP before its vector pull.
	TestHCP65Program(&cHCP65, auiCops, sizeof(auiCops));
	puiRAM[0x8200] = 0x40;		//rti
	puiRAM[0x0310] = 0;
	puiRAM[0x0312] = 0;
	cHCP65.Reset();
	cHCP65.Run(3900000);
	AssertFalse(cHCP65.IsStopped());
	AssertTrue(puiRAM[0x0310] >= 95);
	AssertTrue(puiRAM[0x0312] > 0);
	AssertTrue(puiRAM[0x0312] < puiRAM[0x0310]);
	cHCP65.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Register 4's Bank 0 Claimed (Kernal Mode Faults.txt 11), claimed at
// reset.  Let go, kernel mode's data accesses to bank 0 are the process's
// (its remap page's bank 0), a COP's pushes, its vector and its RTI's
// pulls too, but program fetches stay the kernel's: the code here runs
// from MPU RAM's bank 0 throughout, and so does the COP's handler, its
// JSR's operand (whose high byte is read as the return address is pushed)
// as well.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65Bank0Claim(void)
{
	CHCP65				cHCP65;
	CHCP65MemoryBoard	cMemory;
	uint8*				puiRAM;
	uint8*				puiMain;
	bool				bFound;
	int					i;

	static const uint8 auiKernal[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xA9, 0xFE,					//8002 lda #$FE
		0x8F, 0x08, 0x00, 0x10,		//8004 sta $100008	Process ID.
		0xA9, 0x00,					//8008 lda #$00
		0x8F, 0x04, 0x00, 0x10,		//800A sta $100004	Bank 0 let go.
		0xA9, 0xAB,					//800E lda #$AB
		0x8D, 0x34, 0x12,			//8010 sta $1234	The process's bank 0.
		0xAD, 0x34, 0x12,			//8013 lda $1234
		0x8D, 0x35, 0x12,			//8016 sta $1235
		0x02, 0x00,					//8019 cop #0		Pushed on the process's bank 0, its vector from there.
		0xA9, 0x01,					//801B lda #$01
		0x8F, 0x04, 0x00, 0x10,		//801D sta $100004	Bank 0 claimed.
		0xA9, 0xCD,					//8021 lda #$CD
		0x8D, 0x34, 0x12,			//8023 sta $1234	MPU RAM.
		0xDB };						//8026 stp

	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	TestHCP65AddMemory(&cHCP65, &cMemory);
	TestHCP65Program(&cHCP65, auiKernal, sizeof(auiKernal));
	puiRAM = cHCP65.GetMPURAM();
	puiMain = TestHCP65Main(&cHCP65, 0x220000);
	puiRAM[HCP65_REMAP_TABLE + 0xFE00 + 0] = 0x22;		//Process $FE's bank 0 is bank $22.
	puiRAM[0x8100] = 0x20;								//jsr $8180: the COP's handler, fetched from MPU RAM,
	puiRAM[0x8101] = 0x80;
	puiRAM[0x8102] = 0x81;
	puiRAM[0x8103] = 0x40;								//then rti;
	puiRAM[0x8180] = 0x60;								//rts.
	puiRAM[0x8280] = 0xDB;								//stp, were the JSR's high byte read from the process's bank 0.
	puiRAM[0x8200] = 0xDB;								//stp, where MPU RAM's own COP vector goes.
	puiRAM[0xFFE4] = 0x00;
	puiRAM[0xFFE5] = 0x82;
	puiMain[0xFFE4] = 0x00;								//The process's COP vector: $8100.
	puiMain[0xFFE5] = 0x81;
	puiMain[0x8100] = 0xDB;								//stp, were the handler fetched from the process's bank 0.
	puiMain[0x8102] = 0x82;

	cHCP65.Reset();
	AssertInt(HCP65_BANK_0_CLAIMED, cHCP65.Read(0x100004));
	cHCP65.Run(1000);
	AssertTrue(cHCP65.IsStopped());
	AssertInt(0x8027, cHCP65.GetMPU()->GetProgramAddress() & 0xFFFF);
	AssertInt(HCP65_BANK_0_CLAIMED, cHCP65.Read(0x100004));
	AssertInt(0xAB, puiMain[0x1234]);
	AssertInt(0xAB, puiMain[0x1235]);
	AssertInt(0xCD, puiRAM[0x1234]);
	AssertInt(0x00, puiRAM[0x1235]);

	//The COP's return address ($801B, then the program bank) is in the process's page 1, not MPU RAM's.
	bFound = false;
	for (i = 0x100; i < 0x1FE; i++)
	{
		AssertFalse((puiRAM[i] == 0x1B) && (puiRAM[i + 1] == 0x80) && (puiRAM[i + 2] == 0x00));
		if ((puiMain[i] == 0x1B) && (puiMain[i + 1] == 0x80) && (puiMain[i + 2] == 0x00))
		{
			bFound = true;
		}
	}
	AssertTrue(bFound);
	cHCP65.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A program with P uiStatus, on a machine with the sub-boards uiBoards,
// writes a bank it has, writes one it hasn't, reads another it hasn't and
// writes that, then BRKs.  The IRQ handler counts in MPU RAM and writes register 1.  How many
// IRQs there were, and in *puiFlag register 1 as the BRK finds it.
//
//////////////////////////////////////////////////////////////////////////
static int TestHCP65RunBadAccesses(uint8 uiStatus, uint16 uiBoards, uint8* puiFlag)
{
	CHCP65				cHCP65;
	CHCP65MemoryBoard	cMemory;
	uint8*				puiRAM;
	uint8*				puiMain;
	int					iCount;

	static const uint8 auiKernal[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xA9, 0xFE,					//8002 lda #$FE
		0x8F, 0x08, 0x00, 0x10,		//8004 sta $100008	Process ID.
		0xA2, 0xF0,					//8008 ldx #$F0
		0x9A,						//800A txs
		0x40 };						//800B rti
	static const uint8 auiIrq[] = {
		0xEE, 0x00, 0x90,			//8200 inc $9000
		0xA9, 0x00,					//8203 lda #$00
		0x8F, 0x01, 0x00, 0x10,		//8205 sta $100001	The flag cleared.
		0x40 };						//8209 rti
	static const uint8 auiUser[] = {
		0x8F, 0x34, 0x12, 0x01,		//9000 sta $011234	A bank it has.
		0x8F, 0x34, 0x12, 0x02,		//9004 sta $021234	One it hasn't,
		0xEA, 0xEA,					//9008 nop  nop
		0xAF, 0x34, 0x12, 0x03,		//900A lda $031234	and another: a read isn't noticed.
		0xEA, 0xEA,					//900E nop  nop
		0x8F, 0x34, 0x12, 0x03,		//9010 sta $031234	A write is.
		0xEA, 0xEA,					//9014 nop  nop
		0x00, 0x00 };				//9016 brk

	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	TestHCP65AddMemory(&cHCP65, &cMemory);
	TestHCP65Program(&cHCP65, auiKernal, sizeof(auiKernal));
	cHCP65.GetRegisters()->SetBoardPresence(uiBoards);
	puiRAM = cHCP65.GetMPURAM();
	puiMain = TestHCP65Main(&cHCP65, 0x220000);
	puiRAM[HCP65_REMAP_TABLE + 0xFE00 + 0] = 0x22;		//Process $FE's banks 0 and 1; it has no others.
	puiRAM[HCP65_REMAP_TABLE + 0xFE00 + 1] = 0x23;
	TestHCP65Put(puiRAM, 0x8200, auiIrq, sizeof(auiIrq));
	puiRAM[0x8100] = 0xDB;								//stp: the BRK's handler.
	puiRAM[0x9000] = 0;
	puiRAM[0xFFE7] = 0x81;								//The vectors: the first byte from the process's bank 0 (0),
	puiRAM[0xFFEF] = 0x82;								//the second from MPU RAM.
	puiMain[0xFFE6] = 0x00;
	puiMain[0xFFEE] = 0x00;
	TestHCP65Put(puiMain, 0x9000, auiUser, sizeof(auiUser));
	puiMain[0x00F1] = uiStatus;	//P
	puiMain[0x00F2] = 0x00;		//PCL
	puiMain[0x00F3] = 0x90;		//PCH
	puiMain[0x00F4] = 0x00;		//PBR

	cHCP65.Reset();
	cHCP65.Run(1000);
	AssertTrue(cHCP65.IsStopped());
	AssertInt(0x8101, cHCP65.GetMPU()->GetProgramCounter());
	AssertInt(0x18, puiMain[0x00F2]);					//The program ran to its BRK: a bad access stops nothing itself.
	*puiFlag = cHCP65.Read(0x100001);
	iCount = puiRAM[0x9000];

	//Written, it is cleared, whatever it was.
	cHCP65.Write(0x100001, 0xFF);
	AssertInt((uiBoards & HCP65_BOARD_BAD_ACCESS) ? HCP65_NO_BAD_ACCESS : 0xFF, cHCP65.Read(0x100001));
	cHCP65.Kill();
	cMemory.Kill();
	return iCount;
}


//////////////////////////////////////////////////////////////////////////
//
// The Bad Access board (the Processor Board's Bad Access Detection.txt): a
// user mode write to a bank the process hasn't interrupts, once for each,
// and a write to a bank it has or a read of one it hasn't doesn't.  With interrupts off the flag waits in
// register 1.  Without the board nothing is noticed.  Board State says
// whether it is fitted (S11), and which half of the presence bits it gave.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65BadAccess(void)
{
	CHCP65	cHCP65;
	uint8	uiFlag;

	AssertInt(2, TestHCP65RunBadAccesses(0x30, HCP65_ALL_BOARDS, &uiFlag));
	AssertInt(HCP65_NO_BAD_ACCESS, uiFlag);
	AssertInt(0, TestHCP65RunBadAccesses(0x34, HCP65_ALL_BOARDS, &uiFlag));
	AssertInt(0, uiFlag);
	AssertInt(0, TestHCP65RunBadAccesses(0x30, HCP65_ALL_BOARDS & ~HCP65_BOARD_BAD_ACCESS, &uiFlag));
	AssertInt(0xFF, uiFlag);

	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	cHCP65.Reset();
	AssertInt(0xFC | HCP65_BOARD_STATE_LOW, cHCP65.Read(0x10000A));
	AssertInt(0xFC | HCP65_BOARD_STATE_HIGH, cHCP65.Read(0x10000A));
	cHCP65.GetRegisters()->SetBoardPresence(HCP65_ALL_BOARDS & ~HCP65_BOARD_BAD_ACCESS);
	AssertInt(0xFC | HCP65_BOARD_STATE_LOW, cHCP65.Read(0x10000A));
	AssertInt(0x7C | HCP65_BOARD_STATE_HIGH, cHCP65.Read(0x10000A));
	cHCP65.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A processor access to main memory while a device is using it (the SD
// Card Board's DMA) latches contention: main memory is shut off (the store
// is lost, reads float to $FF) and NMI fires after the instruction.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65Contention(void)
{
	CHCP65				cHCP65;
	CHCP65MemoryBoard	cMemory;
	uint8*				puiRAM;

	static const uint8 auiKernal[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xA9, 0x10,					//8002 lda #$10
		0x8F, 0x07, 0x00, 0x10,		//8004 sta $100007 (NMI State: enable; the reset's vector pull masked it)
		0xA9, 0x55,					//8008 lda #$55
		0x8F, 0x00, 0x00, 0x20,		//800A sta $200000
		0xAF, 0x00, 0x00, 0x20,		//800E lda $200000
		0x8D, 0x00, 0x83,			//8012 sta $8300
		0x80, 0xFE };				//8015 bra $8015

	static const uint8 auiMasked[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xA9, 0x20,					//8002 lda #$20 (NMI State: disable)
		0x8F, 0x07, 0x00, 0x10,		//8004 sta $100007
		0xA9, 0x55,					//8008 lda #$55
		0x8F, 0x00, 0x00, 0x20,		//800A sta $200000
		0x80, 0xFE };				//800E bra $800E

	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	TestHCP65AddMemory(&cHCP65, &cMemory);
	TestHCP65Program(&cHCP65, auiKernal, sizeof(auiKernal));
	puiRAM = cHCP65.GetMPURAM();
	puiRAM[0x8100] = 0xDB;
	puiRAM[0xFFEA] = 0x00;
	puiRAM[0xFFEB] = 0x81;
	cHCP65.Reset();
	AssertFalse(cHCP65.IsContention());

	cHCP65.SetMainMemoryBusy(1000);
	cHCP65.Run(2000);
	AssertTrue(cHCP65.IsContention());
	AssertTrue(cHCP65.IsStopped());
	AssertInt(0x8101, cHCP65.GetMPU()->GetProgramAddress() & 0xFFFF);
	AssertInt(0, *TestHCP65Main(&cHCP65, 0x200000));
	AssertInt(0xFF, cHCP65.Read(0x200000));

	//It is Break 1 in NMI State, which clearing doesn't bring back: ~Contention stays low, with no new edge.  The NMI's
	//vector pull masked NMIs.
	AssertInt(HCP65_NMI_BREAK_1, cHCP65.GetRegisters()->Read(HCP65_REGISTER_NMI_STATE) & (HCP65_NMI_SOURCES | HCP65_NMI_ENABLED));
	cHCP65.GetRegisters()->Write(HCP65_REGISTER_NMI_STATE, HCP65_NMI_BREAK_1);
	cHCP65.UpdateInterrupts();
	AssertInt(0, cHCP65.GetRegisters()->Read(HCP65_REGISTER_NMI_STATE) & (HCP65_NMI_SOURCES | HCP65_NMI_ENABLED));
	AssertTrue(cHCP65.IsContention());

	//Only a reset clears it.
	cHCP65.Reset();
	AssertFalse(cHCP65.IsContention());

	//With NMIs disabled the break is latched but no NMI comes: the loop runs on.
	TestHCP65Program(&cHCP65, auiMasked, sizeof(auiMasked));
	cHCP65.Reset();
	cHCP65.SetMainMemoryBusy(cHCP65.GetMPU()->NumCycles() + 1000);
	cHCP65.Run(2000);
	AssertTrue(cHCP65.IsContention());
	AssertFalse(cHCP65.IsStopped());
	AssertInt(HCP65_NMI_BREAK_1, cHCP65.GetRegisters()->Read(HCP65_REGISTER_NMI_STATE) & (HCP65_NMI_SOURCES | HCP65_NMI_ENABLED));
	cHCP65.Reset();
	cHCP65.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Two processors share one main memory: the memory board is in the first's
// socket, and the second, without one, writes and reads it.  A device's use
// of main memory is in its own processor's slot, so only that processor's
// access meets it (as the user ruled).  Contention one of them latches is
// both's, a processor's reset doesn't clear it (MPU1 and MPU2 are reset
// alone), and the machine's does.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65SharedMainMemory(void)
{
	CHCP65MainMemory	cMain;
	CHCP65				cFirst;
	CHCP65				cSecond;
	CHCP65MemoryBoard	cMemory;

	static const uint8 auiKernal[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xA9, 0x55,					//8002 lda #$55
		0x8F, 0x00, 0x00, 0x20,		//8004 sta $200000
		0xAF, 0x00, 0x00, 0x20,		//8008 lda $200000
		0x8D, 0x00, 0x83,			//800C sta $8300
		0x80, 0xFE };				//800F bra $800F

	cFirst.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	cSecond.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	TestHCP65AddMemory(&cFirst, &cMemory);
	AssertNull(cSecond.MainMemoryAt(0x200000));

	cMain.Init();
	AssertTrue(cMain.AddProcessor(&cFirst));
	AssertTrue(cMain.AddProcessor(&cSecond));
	cFirst.SetMainMemory(&cMain);
	cSecond.SetMainMemory(&cMain);
	AssertInt(2, cMain.NumProcessors());
	AssertTrue(&cMain == cSecond.GetMainMemory());
	AssertTrue(cFirst.MainMemoryAt(0x200000) == cSecond.MainMemoryAt(0x200000));

	TestHCP65Program(&cSecond, auiKernal, sizeof(auiKernal));
	cSecond.GetMPURAM()[0x8300] = 0;
	*TestHCP65Main(&cFirst, 0x200000) = 0;
	cSecond.Reset();
	cSecond.Run(2000);
	AssertInt(0x55, *TestHCP65Main(&cFirst, 0x200000));
	AssertInt(0x55, cSecond.GetMPURAM()[0x8300]);
	AssertFalse(cFirst.IsContention());

	//The first's device has main memory in the first's slot while the second reaches it in its own: no Contention.
	cFirst.SetMainMemoryBusy(cSecond.NumCycles() + 1000);
	cSecond.GetMPURAM()[0x8300] = 0;
	cSecond.Reset();
	cSecond.Run(2000);
	AssertFalse(cSecond.IsContention());
	AssertFalse(cFirst.IsContention());
	AssertInt(0x55, cSecond.GetMPURAM()[0x8300]);

	//The second's own device has it: the second's access latches Contention, for both.
	cSecond.SetMainMemoryBusy(cSecond.NumCycles() + 1000);
	cSecond.Reset();
	cSecond.Run(2000);
	AssertTrue(cSecond.IsContention());
	AssertTrue(cFirst.IsContention());
	AssertInt(0xFF, cFirst.ReadMainAsMaster(0x200000));
	cSecond.Reset();
	AssertTrue(cFirst.IsContention());
	cMain.Reset();
	AssertFalse(cFirst.IsContention());
	AssertFalse(cSecond.IsContention());

	cSecond.Kill();
	cFirst.Kill();
	cMain.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A device ROM: the magic, the board's description, the register list in
// order whatever order it was given in, erased flash after it and bytes
// that sum to 0.  The sound board's, as the bus reads it.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65DeviceROM(void)
{
	CDeviceROM		cROM;
	CHCP65Audio		cAudio;
	uint8*			puiROM;
	uint8			uiSum;
	uint32			i;
	char			szName[DEVICE_ROM_NAME_LENGTH];

	cROM.Init("Test Board", "Tester", 3, DEVICE_BUS_128KB, DEVICE_MAIN_BUS_MASTER | DEVICE_MAIN_BUS_WINDOW_B, "TEST.DRV");
	AssertTrue(cROM.AddRegister(0x405, DEVICE_REGISTER_WRITE));
	AssertTrue(cROM.AddRegister(0x400, DEVICE_REGISTER_WRITE));
	AssertTrue(cROM.AddRegister(0x405, DEVICE_REGISTER_READ));
	AssertFalse(cROM.AddRegister(0x400, DEVICE_REGISTER_WRITE));
	AssertInt(3, cROM.NumRegisters());

	puiROM = cROM.GetROM();
	AssertInt(0x1A, puiROM[0]);
	AssertInt(0xFE, puiROM[1]);
	AssertInt(0xDA, puiROM[2]);
	AssertInt(0xC0, puiROM[3]);
	AssertInt(DEVICE_ROM_FORMAT, puiROM[DEVICE_ROM_FORMAT_OFFSET]);
	AssertInt(3, puiROM[DEVICE_ROM_REVISION_OFFSET]);
	AssertInt(DEVICE_BUS_128KB, puiROM[DEVICE_ROM_DEVICE_BUS_OFFSET]);
	AssertInt(DEVICE_MAIN_BUS_MASTER | DEVICE_MAIN_BUS_WINDOW_B, puiROM[DEVICE_ROM_MAIN_BUS_OFFSET]);
	AssertInt(0xFF, puiROM[0x008]);
	AssertString("Test Board", (char*)&puiROM[DEVICE_ROM_NAME_OFFSET]);
	AssertInt(0, puiROM[DEVICE_ROM_NAME_OFFSET + DEVICE_ROM_NAME_LENGTH - 1]);
	AssertString("Tester", (char*)&puiROM[DEVICE_ROM_MAKER_OFFSET]);
	AssertString("TEST.DRV", (char*)&puiROM[DEVICE_ROM_DRIVER_OFFSET]);
	AssertInt(3, puiROM[DEVICE_ROM_COUNT_OFFSET]);
	AssertInt(0, puiROM[DEVICE_ROM_COUNT_OFFSET + 1]);

	static const uint8 auiRegisters[] = { 0x00, 0x04, 1,  0x05, 0x04, 0,  0x05, 0x04, 1 };
	AssertTrue(memcmp(auiRegisters, &puiROM[DEVICE_ROM_REGISTERS_OFFSET], sizeof(auiRegisters)) == 0);
	AssertInt(0xFF, puiROM[DEVICE_ROM_REGISTERS_OFFSET + sizeof(auiRegisters)]);

	uiSum = 0;
	for (i = 0; i < DEVICE_ROM_SIZE; i++)
	{
		uiSum = (uint8)(uiSum + puiROM[i]);
	}
	AssertInt(0, uiSum);

	cAudio.Init();
	AssertInt(0x1A, cAudio.Read(0));
	for (i = 0; i < DEVICE_ROM_NAME_LENGTH; i++)
	{
		szName[i] = (char)cAudio.Read(DEVICE_ROM_NAME_OFFSET + i);
	}
	AssertString("Sound Board", szName);
	AssertInt(DEVICE_BUS_128KB, cAudio.Read(DEVICE_ROM_DEVICE_BUS_OFFSET));
	AssertInt(11, cAudio.Read(DEVICE_ROM_COUNT_OFFSET));
	uiSum = 0;
	for (i = 0; i < DEVICE_ROM_SIZE; i++)
	{
		uiSum = (uint8)(uiSum + cAudio.Read(i));
	}
	AssertInt(0, uiSum);
	cAudio.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Reads szFile's <DeviceROM> into pcROM.  pszError says why it couldn't.
//
//////////////////////////////////////////////////////////////////////////
static bool TestHCP65LoadDeviceROM(const char* szDirectory, const char* szFile, CDeviceROM* pcROM, CChars* pszError)
{
	CXMLFile	cFile;
	bool		bResult;

	cFile.Init();
	bResult = cFile.Read(szFile, szDirectory) && cFile.mcMarkup.mpcDoc && cFile.mcMarkup.mpcDoc->GetRootTag();
	if (bResult)
	{
		bResult = pcROM->LoadXML(cFile.mcMarkup.mpcDoc->GetRootTag(), pszError);
	}
	else
	{
		pszError->Set("Can't read the file");
	}
	cFile.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The device ROM tool's descriptions of the HCP65's boards (DeviceROM\
// Boards) make exactly the ROMs the emulator's boards have.  A wrong
// description says what is wrong with it.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65DeviceROMFromXML(void)
{
	CDeviceROM		cROM;
	CHCP65Audio		cAudio;
	CHCP65SDCard	cSDCard;
	CHCP65UARTBoard	cUART;
	CHCP65MemoryBoard	cMemory;
	CHCP65VIABoard	cVIA;
	CChars			szError;
	CChars			szMainBus;
	FILE*			pFile;
	uint32			i;
	bool			bSame;
	CFileUtil		cFileUtil;

	DataMemoryInit();
	szError.Init();

	cAudio.Init();
	AssertTrue(TestHCP65LoadDeviceROM(TEST_HCP65_BOARDS, "SoundBoard.xml", &cROM, &szError));
	bSame = true;
	for (i = 0; i < DEVICE_ROM_SIZE; i++)
	{
		bSame &= cROM.Read(i) == cAudio.Read(i);
	}
	AssertTrue(bSame);
	cAudio.Kill();

	cSDCard.Init();
	AssertTrue(TestHCP65LoadDeviceROM(TEST_HCP65_BOARDS, "SDCardBoard.xml", &cROM, &szError));
	bSame = true;
	for (i = 0; i < DEVICE_ROM_SIZE; i++)
	{
		bSame &= cROM.Read(i) == cSDCard.Read(i);
	}
	AssertTrue(bSame);
	cSDCard.Kill();

	cUART.Init();
	AssertTrue(TestHCP65LoadDeviceROM(TEST_HCP65_BOARDS, "UARTBoard.xml", &cROM, &szError));
	AssertString("", szError.Text());
	bSame = true;
	for (i = 0; i < DEVICE_ROM_SIZE; i++)
	{
		bSame &= cROM.Read(i) == cUART.Read(i);
	}
	AssertTrue(bSame);
	cUART.Kill();

	cMemory.Init();
	AssertTrue(TestHCP65LoadDeviceROM(TEST_HCP65_BOARDS, "MemoryBoard.xml", &cROM, &szError));
	AssertString("", szError.Text());
	bSame = true;
	for (i = 0; i < DEVICE_ROM_SIZE; i++)
	{
		bSame &= cROM.Read(i) == cMemory.Read(i);
	}
	AssertTrue(bSame);
	cMemory.Kill();

	//The VIA Board's eight VIAs' 16 registers each are read and written, and the interrupts are only read.
	cVIA.Init();
	AssertTrue(TestHCP65LoadDeviceROM(TEST_HCP65_BOARDS, "VIABoard.xml", &cROM, &szError));
	AssertString("", szError.Text());
	AssertInt(8 * 16 * 2 + 1, cROM.NumRegisters());
	AssertString("VIA Board", (char*)&cROM.GetROM()[DEVICE_ROM_NAME_OFFSET]);
	AssertString("VIA.DRV", (char*)&cROM.GetROM()[DEVICE_ROM_DRIVER_OFFSET]);
	bSame = true;
	for (i = 0; i < DEVICE_ROM_SIZE; i++)
	{
		bSame &= cROM.Read(i) == cVIA.Read(i);
	}
	AssertTrue(bSame);
	cVIA.Kill();

	cFileUtil.TouchDir("Output");  //False when Output is already there.
	AssertTrue(cFileUtil.IsDirectory("Output"));
	pFile = fopen("Output" _FS_ "BadDeviceROM.xml", "wb");
	AssertNotNull(pFile);
	fputs("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<DeviceROM Name=\"Board\" Manufacturer=\"Maker\" DeviceBus=\"32KB\">\n\t<Register Offset=\"0x400\" Access=\"Read\"/>\n\t<Register Offset=\"0x400\" Access=\"ReadWrite\"/>\n</DeviceROM>\n", pFile);
	fclose(pFile);
	AssertFalse(TestHCP65LoadDeviceROM("Output", "BadDeviceROM.xml", &cROM, &szError));
	AssertString("Register listed twice (<Register> line 4)", szError.Text());

	//A private board: its windows are its own memory.  MainBus's words are written in one order.
	pFile = fopen("Output" _FS_ "PrivateDeviceROM.xml", "wb");
	AssertNotNull(pFile);
	fputs("<?xml version=\"1.0\"?>\n<DeviceROM Name=\"Board\" Manufacturer=\"Maker\" DeviceBus=\"32KB\" MainBus=\"Private  WindowB WindowA\"/>\n", pFile);
	fclose(pFile);
	szError.Clear();
	AssertTrue(TestHCP65LoadDeviceROM("Output", "PrivateDeviceROM.xml", &cROM, &szError));
	AssertString("", szError.Text());
	AssertInt(DEVICE_MAIN_BUS_WINDOW_A | DEVICE_MAIN_BUS_WINDOW_B | DEVICE_MAIN_BUS_PRIVATE, cROM.Read(DEVICE_ROM_MAIN_BUS_OFFSET));
	szMainBus.Init();
	DeviceROMMainBusText(DEVICE_MAIN_BUS_MASTER | DEVICE_MAIN_BUS_WINDOW_A | DEVICE_MAIN_BUS_WINDOW_B | DEVICE_MAIN_BUS_PRIVATE, &szMainBus);
	AssertString("Master WindowA WindowB Private", szMainBus.Text());
	DeviceROMMainBusText(0, &szMainBus);
	AssertString("", szMainBus.Text());
	szMainBus.Kill();

	//A word that isn't a flag's is named.
	pFile = fopen("Output" _FS_ "BadDeviceROM.xml", "wb");
	AssertNotNull(pFile);
	fputs("<?xml version=\"1.0\"?>\n<DeviceROM Name=\"Board\" Manufacturer=\"Maker\" DeviceBus=\"32KB\" MainBus=\"WindowA Privat\"/>\n", pFile);
	fclose(pFile);
	AssertFalse(TestHCP65LoadDeviceROM("Output", "BadDeviceROM.xml", &cROM, &szError));
	AssertString("Unknown MainBus: Privat (<DeviceROM> line 2)", szError.Text());

	szError.Kill();
	DataMemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
// Whether every byte of sector uiSector of the file szImage is uiByte.
//
//////////////////////////////////////////////////////////////////////////
static bool TestHCP65SDCardImageHas(const char* szImage, uint32 uiSector, uint8 uiByte)
{
	FILE*	pFile;
	uint8	auiSector[512];
	bool	bResult;
	int		i;

	pFile = fopen(szImage, "rb");
	if (!pFile)
	{
		return false;
	}
	bResult = (fseek(pFile, (long)uiSector * 512, SEEK_SET) == 0) && (fread(auiSector, 1, 512, pFile) == 512);
	fclose(pFile);
	for (i = 0; bResult && (i < 512); i++)
	{
		bResult = auiSector[i] == uiByte;
	}
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The SD Card Board's cards: an image file is a card only if it is whole
// sectors, is read from its file and saved as a copy of it, the file left
// as it was; a card put in from memory is saved from it.  The kernal tests
// write to cards (Files, Large with write-back).
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65SDCardImages(void)
{
	CHCP65SDCard	cSDCard;
	CFileUtil		cFileUtil;
	FILE*			pFile;
	uint8			auiImage[512 * 4];
	int				i;

	DataMemoryInit();
	cFileUtil.TouchDir("Output");
	for (i = 0; i < 4; i++)
	{
		memset(&auiImage[i * 512], i + 1, 512);
	}
	pFile = fopen("Output" _FS_ "SDCardImage.img", "wb");
	AssertNotNull(pFile);
	AssertSize(sizeof(auiImage), fwrite(auiImage, 1, sizeof(auiImage), pFile));
	fclose(pFile);
	pFile = fopen("Output" _FS_ "SDCardImageOdd.img", "wb");
	AssertNotNull(pFile);
	AssertSize(700, fwrite(auiImage, 1, 700, pFile));
	fclose(pFile);
	cFileUtil.Delete("Output" _FS_ "SDCardImageNone.img");

	cSDCard.Init();
	AssertFalse(cSDCard.InsertCard("Output" _FS_ "SDCardImageOdd.img", false, 0));
	AssertFalse(cSDCard.InsertCard("Output" _FS_ "SDCardImageNone.img", false, 0));
	AssertInt(0, cSDCard.NumSectors(0));
	AssertFalse(cSDCard.SaveCard("Output" _FS_ "SDCardImageCopy.img", 0));

	//From a file: saved as a copy, the file kept.
	AssertTrue(cSDCard.InsertCard("Output" _FS_ "SDCardImage.img", false, 1));
	AssertInt(4, cSDCard.NumSectors(1));
	AssertTrue(cSDCard.SaveCard("Output" _FS_ "SDCardImageCopy.img", 1));
	AssertTrue(cFileUtil.Compare("Output" _FS_ "SDCardImage.img", "Output" _FS_ "SDCardImageCopy.img"));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardImageCopy.img", 3, 4));

	//From memory: its own bytes saved.
	memset(&auiImage[512], 0x5A, 512);
	AssertTrue(cSDCard.InsertCard(auiImage, sizeof(auiImage), 2));
	AssertInt(4, cSDCard.NumSectors(2));
	AssertTrue(cSDCard.SaveCard("Output" _FS_ "SDCardImageMemory.img", 2));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardImageMemory.img", 0, 1));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardImageMemory.img", 1, 0x5A));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardImageMemory.img", 2, 3));
	AssertLong(sizeof(auiImage), cFileUtil.Size("Output" _FS_ "SDCardImageMemory.img"));

	AssertTrue(cSDCard.Flush());
	cSDCard.RemoveCard(1);
	AssertInt(0, cSDCard.NumSectors(1));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardImage.img", 1, 2));
	cSDCard.Kill();

	cFileUtil.Delete("Output" _FS_ "SDCardImageOdd.img");
	cFileUtil.Delete("Output" _FS_ "SDCardImageCopy.img");
	cFileUtil.Delete("Output" _FS_ "SDCardImageMemory.img");
	DataMemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
// The four DAT lines' CRC16s (x^16 + x^12 + x^5 + 1, starting at 0) over a
// sector, each line's worked out by itself a bit at a time as the SD
// standard describes it, then their bits gathered into the 16 nybbles the
// lines send, the first at the top.
//
//////////////////////////////////////////////////////////////////////////
static uint64 TestHCP65SDCardLinesCRC16(uint8* puiSector)
{
	uint64	uiResult;
	uint32	uiLine;
	uint32	i;
	uint32	uiBit;
	uint16	uiCRC;

	uiResult = 0;
	for (uiLine = 0; uiLine < 4; uiLine++)
	{
		uiCRC = 0;
		for (i = 0; i < 1024; i++)
		{
			uiBit = (puiSector[i / 2] >> (uiLine + ((i & 1) ? 0 : 4))) & 1;
			uiBit ^= uiCRC >> 15;
			uiCRC = (uint16)(uiCRC << 1);
			if (uiBit)
			{
				uiCRC ^= 0x1021;
			}
		}
		for (i = 0; i < 16; i++)
		{
			uiResult |= (uint64)((uiCRC >> i) & 1) << (i * 4 + uiLine);
		}
	}
	return uiResult;
}


//An SD Card Board whose card is told a block is coming, so a test can give it the block's stream.
class CTestHCP65SDCard : public CHCP65SDCard
{
public:
	bool	WriteBlock(uint32 uiSector, uint8* puiStream);
	void	SendCommand(uint8 uiIndex, uint32 uiArgument);
	bool	SendBlock(uint8* puiStream);
	void	Clocks(int iClocks);
	bool	IsState(EHCP65SDCardState eState);
	uint32	TakeErrors(void);
};


//////////////////////////////////////////////////////////////////////////
//
// Whether socket 0's card takes the block puiStream (521 bytes) for
// uiSector: its CRC status on DAT0 is 010, not 101.
//
//////////////////////////////////////////////////////////////////////////
bool CTestHCP65SDCard::WriteBlock(uint32 uiSector, uint8* puiStream)
{
	int		i;

	mbEnabled = true;
	mpsCard = &masSockets[0];
	mpsCard->uiWriteSector = uiSector;
	mpsCard->bWritePending = true;
	muiNumWriteNybbles = 0;
	for (i = 0; i < 521; i++)
	{
		WriteStream(puiStream[i]);
	}
	AssertFalse(mpsCard->bWritePending);
	AssertInt(!mpsCard->auiDAT0Bits[4], mpsCard->auiDAT0Bits[3]);
	AssertInt(mpsCard->auiDAT0Bits[3], mpsCard->auiDAT0Bits[5]);
	return mpsCard->auiDAT0Bits[4] == 1;
}


//////////////////////////////////////////////////////////////////////////
//
// Gives socket 0's card a command, its response taken and any it was given
// before.
//
//////////////////////////////////////////////////////////////////////////
void CTestHCP65SDCard::SendCommand(uint8 uiIndex, uint32 uiArgument)
{
	mbEnabled = true;
	mpsCard = &masSockets[0];
	Command(uiIndex, uiArgument);
}


//////////////////////////////////////////////////////////////////////////
//
// Gives the card a block's stream.  Whether it took it; false too if it
// ignored it.
//
//////////////////////////////////////////////////////////////////////////
bool CTestHCP65SDCard::SendBlock(uint8* puiStream)
{
	bool	bPending;
	int		i;

	bPending = mpsCard->bWritePending;
	for (i = 0; i < 521; i++)
	{
		WriteStream(puiStream[i]);
	}
	return bPending && (mpsCard->auiDAT0Bits[4] == 1);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestHCP65SDCard::Clocks(int iClocks)
{
	int		i;

	for (i = 0; i < iClocks; i++)
	{
		FallingEdge();
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CTestHCP65SDCard::IsState(EHCP65SDCardState eState)
{
	return mpsCard->eState == eState;
}


//////////////////////////////////////////////////////////////////////////
//
// The 32 bits of the last R1 response.
//
//////////////////////////////////////////////////////////////////////////
uint32 CTestHCP65SDCard::TakeErrors(void)
{
	return ((uint32)mpsCard->auiResponse[1] << 24) | ((uint32)mpsCard->auiResponse[2] << 16) | ((uint32)mpsCard->auiResponse[3] << 8) | mpsCard->auiResponse[4];
}


//////////////////////////////////////////////////////////////////////////
//
// The stream of a block write: the start nybble, puiSector's nybbles,
// uiCRC's and the end nybble.
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65SDCardStream(uint8* puiSector, uint64 uiCRC, uint8* puiStream)
{
	uint8	auiBytes[520];
	int		i;

	memcpy(auiBytes, puiSector, 512);
	for (i = 0; i < 8; i++)
	{
		auiBytes[512 + i] = (uint8)(uiCRC >> (56 - i * 8));
	}
	puiStream[0] = (uint8)(auiBytes[0] >> 4);
	for (i = 1; i < 520; i++)
	{
		puiStream[i] = (uint8)((auiBytes[i - 1] << 4) | (auiBytes[i] >> 4));
	}
	puiStream[520] = (uint8)((auiBytes[519] << 4) | 0xF);
}


//////////////////////////////////////////////////////////////////////////
//
// The card's CRC of the four DAT lines, kept interleaved in one, is the
// four CRC16s worked out a bit at a time: for sectors all 0, all FF, of
// one bit set and of random bytes.  The card takes a block with that CRC,
// and refuses one with any bit of the CRC wrong, a data bit wrong, or a
// wrong start or end nybble, leaving the sector as it was.
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65SDCardCRC(void)
{
	CTestHCP65SDCard	cSDCard;
	CRandom				cRandom;
	uint8				auiImage[512 * 2];
	uint8				auiSector[512];
	uint8				auiStream[521];
	uint64				uiCRC;
	int					iBad;
	int					iRefused;
	int					i;
	int					j;

	DataMemoryInit();
	cRandom.Init(1612);

	memset(auiSector, 0, 512);
	AssertTrue(CHCP65SDCard::LinesCRC16(auiSector, 512) == 0);
	AssertTrue(TestHCP65SDCardLinesCRC16(auiSector) == 0);
	memset(auiSector, 0xFF, 512);
	AssertTrue(CHCP65SDCard::LinesCRC16(auiSector, 512) != 0);
	AssertTrue(CHCP65SDCard::LinesCRC16(auiSector, 512) == TestHCP65SDCardLinesCRC16(auiSector));
	iBad = 0;
	for (i = 0; i < 4096; i++)
	{
		memset(auiSector, 0, 512);
		auiSector[i / 8] = (uint8)(1 << (i & 7));
		iBad += CHCP65SDCard::LinesCRC16(auiSector, 512) != TestHCP65SDCardLinesCRC16(auiSector);
	}
	AssertInt(0, iBad);
	for (i = 0; i < 1000; i++)
	{
		for (j = 0; j < 512; j++)
		{
			auiSector[j] = (uint8)cRandom.Next(0, 255);
		}
		iBad += CHCP65SDCard::LinesCRC16(auiSector, 512) != TestHCP65SDCardLinesCRC16(auiSector);
	}
	AssertInt(0, iBad);

	//The last random sector, sent for the card's sector 1 with something wrong.
	memset(auiImage, 0x5A, sizeof(auiImage));
	cSDCard.Init();
	AssertTrue(cSDCard.InsertCard(auiImage, sizeof(auiImage), 0));
	uiCRC = TestHCP65SDCardLinesCRC16(auiSector);
	iRefused = 0;
	for (i = 0; i < 64; i++)
	{
		TestHCP65SDCardStream(auiSector, uiCRC ^ ((uint64)1 << i), auiStream);
		iRefused += !cSDCard.WriteBlock(1, auiStream);
	}
	AssertInt(64, iRefused);
	TestHCP65SDCardStream(auiSector, uiCRC, auiStream);
	auiStream[300] ^= 0x10;
	AssertFalse(cSDCard.WriteBlock(1, auiStream));
	TestHCP65SDCardStream(auiSector, uiCRC, auiStream);
	auiStream[0] |= 0x80;
	AssertFalse(cSDCard.WriteBlock(1, auiStream));
	TestHCP65SDCardStream(auiSector, uiCRC, auiStream);
	auiStream[520] &= 0xFE;
	AssertFalse(cSDCard.WriteBlock(1, auiStream));
	AssertInt(0, cSDCard.NumSectorsWritten());
	AssertTrue(cSDCard.SaveCard("Output" _FS_ "SDCardCRC.img", 0));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardCRC.img", 1, 0x5A));

	//And with nothing wrong.
	TestHCP65SDCardStream(auiSector, uiCRC, auiStream);
	AssertTrue(cSDCard.WriteBlock(1, auiStream));
	AssertInt(1, cSDCard.NumSectorsWritten());
	memset(auiSector, 0xA5, 512);
	TestHCP65SDCardStream(auiSector, TestHCP65SDCardLinesCRC16(auiSector), auiStream);
	AssertTrue(cSDCard.WriteBlock(1, auiStream));
	AssertInt(2, cSDCard.NumSectorsWritten());
	AssertTrue(cSDCard.SaveCard("Output" _FS_ "SDCardCRC.img", 0));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardCRC.img", 0, 0x5A));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardCRC.img", 1, 0xA5));

	cSDCard.Kill();
	cRandom.Kill();
	DataMemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
// A run of blocks (CMD25) goes to one sector after another until CMD12,
// the card busy after each and after CMD12.  A block with a wrong CRC, or
// past the card's end, is refused, and those after it ignored; the ones
// before it are written.  The card takes no other write until CMD12.
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65SDCardWriteRun(void)
{
	CTestHCP65SDCard	cSDCard;
	uint8				auiImage[512 * 4];
	uint8				auiSector[512];
	uint8				aauiStreams[3][521];
	uint8				auiBad[521];
	int					i;

	DataMemoryInit();
	memset(auiImage, 0x5A, sizeof(auiImage));
	for (i = 0; i < 3; i++)
	{
		memset(auiSector, i + 1, 512);
		TestHCP65SDCardStream(auiSector, TestHCP65SDCardLinesCRC16(auiSector), aauiStreams[i]);
	}
	memcpy(auiBad, aauiStreams[1], 521);
	auiBad[100] ^= 1;

	cSDCard.Init();
	AssertTrue(cSDCard.InsertCard(auiImage, sizeof(auiImage), 0));
	cSDCard.SendCommand(7, 0);		//Selected: its address is still 0.
	AssertTrue(cSDCard.IsState(HSDCS_Transfer));

	//Two blocks: a command to write is refused in the run, and while the card is busy.
	cSDCard.SendCommand(25, 1);
	AssertInt(1, cSDCard.NumWriteRuns());
	AssertTrue(cSDCard.SendBlock(aauiStreams[0]));
	AssertTrue(cSDCard.IsState(HSDCS_Programming));
	AssertFalse(cSDCard.SendBlock(aauiStreams[2]));
	cSDCard.Clocks(20);
	AssertTrue(cSDCard.IsState(HSDCS_ReceivingData));
	cSDCard.SendCommand(24, 3);
	AssertTrue(cSDCard.SendBlock(aauiStreams[1]));
	cSDCard.Clocks(20);
	cSDCard.SendCommand(12, 0);
	AssertTrue(cSDCard.IsState(HSDCS_Programming));
	cSDCard.Clocks(100);
	AssertTrue(cSDCard.IsState(HSDCS_Transfer));
	AssertFalse(cSDCard.SendBlock(aauiStreams[2]));
	AssertInt(2, cSDCard.NumSectorsWritten());
	AssertTrue(cSDCard.SaveCard("Output" _FS_ "SDCardRun.img", 0));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardRun.img", 0, 0x5A));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardRun.img", 1, 1));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardRun.img", 2, 2));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardRun.img", 3, 0x5A));

	//The second block's CRC is wrong.
	cSDCard.SendCommand(25, 0);
	AssertTrue(cSDCard.SendBlock(aauiStreams[2]));
	cSDCard.Clocks(20);
	AssertFalse(cSDCard.SendBlock(auiBad));
	cSDCard.Clocks(20);
	AssertFalse(cSDCard.SendBlock(aauiStreams[2]));
	cSDCard.SendCommand(12, 0);
	cSDCard.Clocks(100);
	AssertInt(3, cSDCard.NumSectorsWritten());
	AssertTrue(cSDCard.SaveCard("Output" _FS_ "SDCardRun.img", 0));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardRun.img", 0, 3));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardRun.img", 1, 1));

	//Past the card's end: CMD12's response says so.
	cSDCard.SendCommand(25, 3);
	AssertTrue(cSDCard.SendBlock(aauiStreams[0]));
	cSDCard.Clocks(20);
	AssertFalse(cSDCard.SendBlock(aauiStreams[1]));
	cSDCard.Clocks(20);
	cSDCard.SendCommand(12, 0);
	AssertTrue((cSDCard.TakeErrors() & 0x80000000) != 0);
	cSDCard.Clocks(100);
	cSDCard.SendCommand(13, 0);
	AssertTrue((cSDCard.TakeErrors() & 0x80000000) == 0);
	AssertInt(4, cSDCard.NumSectorsWritten());
	AssertTrue(cSDCard.SaveCard("Output" _FS_ "SDCardRun.img", 0));
	AssertTrue(TestHCP65SDCardImageHas("Output" _FS_ "SDCardRun.img", 3, 1));

	cSDCard.Kill();
	DataMemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
// The ROM made from szSchematic's description, through the XML file the
// device ROM tool writes, is pcDevice's ROM.
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65DeviceROMSchematicMatches(const char* szSchematic, CHCP65Device* pcDevice, CDeviceROMSchematic* pcSchematic)
{
	CDeviceROM		cROM;
	CChars			szError;
	uint32			i;
	bool			bSame;

	szError.Init();
	AssertTrue(pcSchematic->Read(szSchematic, &szError));
	AssertString("", szError.Text());
	AssertTrue(pcSchematic->WriteXML("Output" _FS_ "Schematic.xml"));
	AssertTrue(TestHCP65LoadDeviceROM("Output", "Schematic.xml", &cROM, &szError));
	bSame = true;
	for (i = 0; i < DEVICE_ROM_SIZE; i++)
	{
		bSame &= cROM.Read(i) == pcDevice->Read(i);
	}
	AssertTrue(bSame);
	szError.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The Sound Board's and SD Card Board's KiCad schematics describe exactly
// the ROMs the emulator's boards have: the registers from their Device
// Decode Stage Bs, named by their strobes' nets, the buses from what A16,
// ~{Main Access} and ~{Memory A} and B reach, the name from the title block
// and the maker and driver from their device ROM chips' properties.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65DeviceROMFromSchematic(void)
{
	CDeviceROMSchematic	cSchematic;
	CHCP65Audio			cAudio;
	CHCP65SDCard		cSDCard;
	CHCP65PS2Board		cPS2;
	CHCP65VideoBoard	cVideo;
	CHCP65BlitterBoard	cBlitter;
	CHCP65GraphicsBoard	cGraphics;
	CHCP65CoprocessorBoard	cCoprocessor;
	CChars				szError;

	DataMemoryInit();

	cAudio.Init();
	cSchematic.Init();
	TestHCP65DeviceROMSchematicMatches(TEST_HCP65_KICAD _FS_ "Audio" _FS_ "Audio Board" _FS_ "Audio Board.kicad_sch", &cAudio, &cSchematic);
	AssertString("Sound Board", cSchematic.GetName());
	AssertInt(DEVICE_BUS_128KB, cSchematic.GetDeviceBus());
	AssertInt(0, cSchematic.GetMainBus());
	AssertSize(11, cSchematic.NumRegisters());
	AssertString("Flags", cSchematic.GetRegister(0)->szName);
	AssertString("Counter Address Low", cSchematic.GetRegister(3)->szName);
	AssertInt(DEVICE_REGISTER_READ, cSchematic.GetRegister(3)->uiDirection);
	AssertString("Start Address Low", cSchematic.GetRegister(4)->szName);
	cSchematic.Kill();
	cAudio.Kill();

	cSDCard.Init();
	cSchematic.Init();
	TestHCP65DeviceROMSchematicMatches(TEST_HCP65_KICAD _FS_ "SD Card" _FS_ "SD Card Board" _FS_ "SD Card Board.kicad_sch", &cSDCard, &cSchematic);
	AssertString("SD Card Board", cSchematic.GetName());
	AssertInt(DEVICE_BUS_32KB, cSchematic.GetDeviceBus());
	AssertInt(DEVICE_MAIN_BUS_MASTER, cSchematic.GetMainBus());
	AssertSize(15, cSchematic.NumRegisters());
	cSchematic.Kill();
	cSDCard.Kill();

	//A memory board has no Device Decode Stage A to read the rest by.
	szError.Init();
	cSchematic.Init();
	AssertFalse(cSchematic.Read(TEST_HCP65_KICAD _FS_ "Memory" _FS_ "Memory Board" _FS_ "Memory Board.kicad_sch", &szError));
	AssertString("The board must have one Device_Decode_Stage_A", szError.Text());
	cSchematic.Kill();
	szError.Kill();

	//The Video Board's emulated ROM is the schematic's.
	cVideo.Init();
	cSchematic.Init();
	TestHCP65DeviceROMSchematicMatches(TEST_HCP65_KICAD _FS_ "Video" _FS_ "Video Board - Signals" _FS_ "Video Board - Signals.kicad_sch", &cVideo, &cSchematic);
	cSchematic.Kill();
	cVideo.Kill();

	//The PS2 Board's emulated ROM is the schematic's.
	cPS2.Init();
	cSchematic.Init();
	TestHCP65DeviceROMSchematicMatches(TEST_HCP65_KICAD _FS_ "PS2" _FS_ "PS2 Board" _FS_ "PS2 Board.kicad_sch", &cPS2, &cSchematic);
	cSchematic.Kill();
	cPS2.Kill();

	//The Blitter Board's emulated ROM is the schematic's.
	cBlitter.Init();
	cSchematic.Init();
	TestHCP65DeviceROMSchematicMatches(TEST_HCP65_KICAD _FS_ "Blitter" _FS_ "Blitter Board" _FS_ "Blitter Board.kicad_sch", &cBlitter, &cSchematic);
	AssertString("Blitter Board", cSchematic.GetName());
	AssertString("BLITTER.DRV", cSchematic.GetDriver());
	AssertInt(DEVICE_BUS_32KB, cSchematic.GetDeviceBus());
	AssertInt(DEVICE_MAIN_BUS_MASTER, cSchematic.GetMainBus());
	AssertSize(18, cSchematic.NumRegisters());
	cSchematic.Kill();
	cBlitter.Kill();

	//The Graphics Board's emulated ROM is the schematic's.
	cGraphics.Init();
	cSchematic.Init();
	TestHCP65DeviceROMSchematicMatches(TEST_HCP65_KICAD _FS_ "Graphics" _FS_ "Graphics Board" _FS_ "Graphics Board.kicad_sch", &cGraphics, &cSchematic);
	AssertString("Graphics Board", cSchematic.GetName());
	AssertString("GRAPHICS.DRV", cSchematic.GetDriver());
	AssertInt(DEVICE_BUS_128KB, cSchematic.GetDeviceBus());
	AssertInt(DEVICE_MAIN_BUS_MASTER, cSchematic.GetMainBus());
	AssertSize(21, cSchematic.NumRegisters());
	cSchematic.Kill();
	cGraphics.Kill();

	//The LCD and SNES Board: its name from its device ROM chip's ROM_Name (the title block's is "HCP65 LCD and SNES
	//Board").  Its registers are decoded by the SNES Controller Clock, not a Device Decode Stage B, so the schematic
	//shows none of them.
	cSchematic.Init();
	szError.Init();
	AssertTrue(cSchematic.Read(TEST_HCP65_KICAD _FS_ "LCD" _FS_ "LCD Board" _FS_ "LCD Board.kicad_sch", &szError));
	AssertString("", szError.Text());
	AssertString(HCP65_LCD_BOARD_NAME, cSchematic.GetName());
	AssertString(HCP65_LCD_BOARD_DRIVER, cSchematic.GetDriver());
	AssertInt(DEVICE_BUS_32KB, cSchematic.GetDeviceBus());
	AssertInt(0, cSchematic.GetMainBus());
	AssertSize(0, cSchematic.NumRegisters());
	cSchematic.Kill();
	szError.Kill();

	//The PS2 Board: its name from its device ROM chip's ROM_Name (the title block's is "PS2 Board PS2"), and its
	//registers' names without KiCad's markup (the nets are "PS2 FIFO_{ 1}" and "Clear Interrupt _{1}").
	cSchematic.Init();
	szError.Init();
	AssertTrue(cSchematic.Read(TEST_HCP65_KICAD _FS_ "PS2" _FS_ "PS2 Board" _FS_ "PS2 Board.kicad_sch", &szError));
	AssertString("", szError.Text());
	AssertString("PS2 Board", cSchematic.GetName());
	AssertString("PS2.DRV", cSchematic.GetDriver());
	AssertSize(9, cSchematic.NumRegisters());
	AssertString("PS2 FIFO 1", cSchematic.GetRegister(2)->szName);
	AssertString("Clear Interrupt 1", cSchematic.GetRegister(3)->szName);
	cSchematic.Kill();
	szError.Kill();

	//The Coprocessor Board: the coprocessors' memory is windows A and B, swapped onto the main bus to load and collect
	//it, so its device ROM chip's ROM_MainBus says it is private.
	cSchematic.Init();
	szError.Init();
	AssertTrue(cSchematic.Read(TEST_HCP65_KICAD _FS_ "Coprocessor" _FS_ "Coprocessor Board - Main" _FS_ "Coprocessor Board - Main.kicad_sch", &szError));
	AssertString("", szError.Text());
	AssertString("Coprocessor Board", cSchematic.GetName());
	AssertString("COPROC.DRV", cSchematic.GetDriver());
	AssertInt(DEVICE_MAIN_BUS_WINDOW_A | DEVICE_MAIN_BUS_WINDOW_B | DEVICE_MAIN_BUS_PRIVATE, cSchematic.GetMainBus());
	cSchematic.Kill();
	szError.Kill();

	//The Coprocessor Board's emulated ROM is the schematic's.
	cCoprocessor.Init();
	cSchematic.Init();
	TestHCP65DeviceROMSchematicMatches(TEST_HCP65_KICAD _FS_ "Coprocessor" _FS_ "Coprocessor Board - Main" _FS_ "Coprocessor Board - Main.kicad_sch", &cCoprocessor, &cSchematic);
	AssertSize(11, cSchematic.NumRegisters());
	cSchematic.Kill();
	cCoprocessor.Kill();

	//The Video Board: its video memory is windows A and B too, but on the Video Board - Memory board, past a connector the
	//wiring isn't followed through, so ROM_MainBus gives all three words.
	cSchematic.Init();
	szError.Init();
	AssertTrue(cSchematic.Read(TEST_HCP65_KICAD _FS_ "Video" _FS_ "Video Board - Signals" _FS_ "Video Board - Signals.kicad_sch", &szError));
	AssertString("", szError.Text());
	AssertString("Video Board", cSchematic.GetName());
	AssertInt(DEVICE_BUS_128KB, cSchematic.GetDeviceBus());
	AssertInt(DEVICE_MAIN_BUS_WINDOW_A | DEVICE_MAIN_BUS_WINDOW_B | DEVICE_MAIN_BUS_PRIVATE, cSchematic.GetMainBus());
	AssertSize(27, cSchematic.NumRegisters());
	cSchematic.Kill();
	szError.Kill();

	DataMemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
// A device clock's ticks and CPU cycles at 25MHz, the UART's 1.8432MHz:
// a tick takes 13.56 cycles, so the first has happened by cycle 14.  A
// thousand hours' cycles times the rate would overflow 64 bits.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65DeviceTick(void)
{
	CHCP65	cHCP65;
	uint64	uiHours;

	cHCP65.Init(25000000);
	AssertLong(0, (int64)cHCP65.DeviceTick(13, 1843200));
	AssertLong(1, (int64)cHCP65.DeviceTick(14, 1843200));
	AssertLong(14, (int64)cHCP65.CycleOfDeviceTick(1, 1843200));
	AssertLong(1843200, (int64)cHCP65.DeviceTick(25000000, 1843200));
	AssertLong(25000000, (int64)cHCP65.CycleOfDeviceTick(1843200, 1843200));

	uiHours = 1000ULL * 3600;
	AssertLong((int64)(uiHours * 1843200), (int64)cHCP65.DeviceTick(uiHours * 25000000, 1843200));
	AssertLong((int64)(uiHours * 25000000), (int64)cHCP65.CycleOfDeviceTick(uiHours * 1843200, 1843200));
	AssertLong((int64)(uiHours * 25000000 + 14), (int64)cHCP65.CycleOfDeviceTick(uiHours * 1843200 + 1, 1843200));
	cHCP65.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// szFilename is written with uiSize bytes of nothing, or szText if it's
// given.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65WriteFile(const char* szFilename, const char* szText, size uiSize)
{
	FILE*	pFile;
	size	i;

	pFile = fopen(szFilename, "wb");
	AssertNotNull(pFile);
	if (szText)
	{
		fputs(szText, pFile);
	}
	for (i = 0; i < uiSize; i++)
	{
		fputc(0, pFile);
	}
	fclose(pFile);
}


//////////////////////////////////////////////////////////////////////////
//
// Changing the boards in the sockets, and writing what's in them.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65MainboardChangeBoards(void)
{
	CHCP65				cHCP65;
	CHCP65Mainboard		cMainboard;
	CHCP65Mainboard		cWritten;
	CChars				szError;
	CFileUtil			cFileUtil;
	const char*			aszTypes[HCP65_NUM_DEVICE_SLOTS];
	CHCP65Device*		pcSDCard;
	CHCP65Device*		pcUART;
	CHCP65Device*		pcAudio;
	CHCP65Device*		pcMemory;
	CHCP65Device*		pcNewAudio;
	CTextFile			cText;

	DataMemoryInit();
	szError.Init();
	cFileUtil.TouchDir("Output");
	TestHCP65WriteFile("Output" _FS_ "MainboardCard.img", NULL, 1024);
	TestHCP65WriteFile("Output" _FS_ "Mainboard.xml",
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!-- The test's Small Mainboard. -->\n"
		"<!-- Files are relative to this one. -->\n"
		"<Mainboard Type=\"Small\"><Processor Index=\"0\">"
		"<Board Socket=\"3\" Type=\"SD Card Board\"><Card Socket=\"1\" File=\"MainboardCard.img\"/></Board>"
		"<Board Socket=\"4\" Type=\"UART Board\"/>"
		"<Board Socket=\"16\" Type=\"Sound Board\"/>"
		"<Board Socket=\"18\" Type=\"Memory Board\"/>"
		"</Processor></Mainboard>", 0);

	//--card's image is in card socket 0: it isn't in the description, so it won't be written.
	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	cMainboard.Init();
	cMainboard.SetCard("Output" _FS_ "MainboardCard.img");
	AssertTrue(cMainboard.Read("Output" _FS_ "Mainboard.xml", &szError));
	AssertString("", szError.Text());
	AssertTrue(cMainboard.PlugIn(&cHCP65));
	pcSDCard = cMainboard.GetBoard(3);
	pcUART = cMainboard.GetBoard(4);
	pcAudio = cMainboard.GetBoard(16);
	pcMemory = cMainboard.GetBoard(18);
	AssertInt(2, ((CHCP65SDCard*)pcSDCard)->NumSectors(0));
	AssertInt(2, ((CHCP65SDCard*)pcSDCard)->NumSectors(1));

	//What fits where.  Sockets 3 and 4 are 32KB, 5, 6 and 7 aren't on the Small Mainboard.
	AssertSize(11, CHCP65Mainboard::NumBoardTypes());
	AssertFalse(cMainboard.CanHold(3, HCP65_GRAPHICS_NAME));
	AssertTrue(cMainboard.CanHold(3, HCP65_LCD_BOARD_NAME));
	AssertTrue(cMainboard.CanHold(16, HCP65_LCD_BOARD_NAME));
	AssertTrue(cMainboard.CanHold(16, HCP65_GRAPHICS_NAME));
	AssertTrue(cMainboard.CanHold(3, HCP65_SD_NAME));
	AssertTrue(cMainboard.CanHold(3, HCP65_MEMORY_BOARD_NAME));
	AssertFalse(cMainboard.CanHold(3, HCP65_AUDIO_NAME));
	AssertTrue(cMainboard.CanHold(16, HCP65_AUDIO_NAME));
	AssertFalse(cMainboard.CanHold(5, HCP65_SD_NAME));
	AssertFalse(cMainboard.CanHold(1, HCP65_SD_NAME));
	AssertFalse(cMainboard.CanHold(16, "No Such Board"));

	//One that won't fit stops all of them, before anything changes.
	memset(aszTypes, 0, sizeof(aszTypes));
	aszTypes[3] = HCP65_AUDIO_NAME;
	AssertFalse(cMainboard.ChangeBoards(&cHCP65, aszTypes, &szError));
	AssertFalse(szError.Empty());
	AssertTrue(pcSDCard == cMainboard.GetBoard(3));
	AssertTrue(pcUART == cMainboard.GetBoard(4));
	AssertTrue(pcAudio == cMainboard.GetBoard(16));
	AssertTrue(pcMemory == cHCP65.GetDevice(18));

	//The same boards again: nothing moves.
	memset(aszTypes, 0, sizeof(aszTypes));
	aszTypes[3] = HCP65_SD_NAME;
	aszTypes[4] = HCP65_UART_NAME;
	aszTypes[16] = HCP65_AUDIO_NAME;
	aszTypes[18] = HCP65_MEMORY_BOARD_NAME;
	AssertTrue(cMainboard.ChangeBoards(&cHCP65, aszTypes, &szError));
	AssertTrue(pcSDCard == cMainboard.GetBoard(3));
	AssertTrue(pcMemory == cMainboard.GetBoard(18));

	//Two swap and one moves: they are the same boards, and the SD Card Board has its cards.
	aszTypes[3] = HCP65_UART_NAME;
	aszTypes[4] = HCP65_SD_NAME;
	aszTypes[16] = NULL;
	aszTypes[17] = HCP65_AUDIO_NAME;
	AssertTrue(cMainboard.ChangeBoards(&cHCP65, aszTypes, &szError));
	AssertTrue(pcUART == cMainboard.GetBoard(3));
	AssertTrue(pcUART == cHCP65.GetDevice(3));
	AssertTrue(pcSDCard == cMainboard.GetBoard(4));
	AssertTrue(pcSDCard == cHCP65.GetDevice(4));
	AssertNull(cMainboard.GetBoard(16));
	AssertNull(cHCP65.GetDevice(16));
	AssertTrue(cMainboard.GetBoardType(16) == NULL);
	AssertTrue(pcAudio == cMainboard.GetBoard(17));
	AssertTrue(pcAudio == cHCP65.GetDevice(17));
	AssertTrue(pcAudio == cMainboard.FindBoard(HCP65_AUDIO_NAME));
	AssertTrue(pcMemory == cMainboard.GetBoard(18));
	AssertInt(2, ((CHCP65SDCard*)pcSDCard)->NumSectors(1));

	//The Memory Board taken out leaves no main memory, and comes back with what was on it.
	AssertNotNull(cHCP65.MainMemoryAt(0x123456));
	*cHCP65.MainMemoryAt(0x123456) = 0x5A;
	aszTypes[18] = NULL;
	AssertTrue(cMainboard.ChangeBoards(&cHCP65, aszTypes, &szError));
	AssertNull(cHCP65.MainMemoryAt(0x123456));
	cHCP65.Reset();
	aszTypes[18] = HCP65_MEMORY_BOARD_NAME;
	AssertTrue(cMainboard.ChangeBoards(&cHCP65, aszTypes, &szError));
	cHCP65.Reset();
	AssertTrue(pcMemory == cMainboard.GetBoard(18));
	AssertNotNull(cHCP65.MainMemoryAt(0x123456));
	AssertInt(0x5A, *cHCP65.MainMemoryAt(0x123456));

	//With none out, a new board is made; the one that was out goes in first.
	aszTypes[17] = NULL;
	AssertTrue(cMainboard.ChangeBoards(&cHCP65, aszTypes, &szError));
	aszTypes[17] = HCP65_AUDIO_NAME;
	aszTypes[19] = HCP65_AUDIO_NAME;
	AssertTrue(cMainboard.ChangeBoards(&cHCP65, aszTypes, &szError));
	AssertTrue(pcAudio == cMainboard.GetBoard(17));
	pcNewAudio = cMainboard.GetBoard(19);
	AssertNotNull(pcNewAudio);
	AssertTrue(pcNewAudio != pcAudio);
	AssertTrue(pcNewAudio == cHCP65.GetDevice(19));
	AssertString(HCP65_AUDIO_NAME, cMainboard.GetBoardType(19));

	//Written, the description reads back to the same boards with the card from its own <Card> and not --card's.  It
	//keeps the comments that were before <Mainboard>, and is indented with tabs, as descriptions are written by hand.
	szError.Set("");
	AssertTrue(cMainboard.Write("Output" _FS_ "MainboardWritten.xml", &szError));
	AssertString("", szError.Text());
	cText.Init();
	AssertTrue(cText.Read("Output" _FS_ "MainboardWritten.xml"));
	AssertString("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!-- The test's Small Mainboard. -->\n"
		"<!-- Files are relative to this one. -->\n"
		"<Mainboard Type=\"Small\">\n"
		"\t<Processor Index=\"0\">\n"
		"\t\t<Board Socket=\"3\" Type=\"UART Board\"/>\n"
		"\t\t<Board Socket=\"4\" Type=\"SD Card Board\">\n"
		"\t\t\t<Card Socket=\"1\" File=\"MainboardCard.img\"/>\n"
		"\t\t</Board>\n"
		"\t\t<Board Socket=\"17\" Type=\"Sound Board\"/>\n"
		"\t\t<Board Socket=\"18\" Type=\"Memory Board\"/>\n"
		"\t\t<Board Socket=\"19\" Type=\"Sound Board\"/>\n"
		"\t</Processor>\n"
		"</Mainboard>\n", cText.Text());
	cText.Kill();
	cWritten.Init();
	AssertTrue(cWritten.Read("Output" _FS_ "MainboardWritten.xml", &szError));
	AssertString("", szError.Text());
	AssertInt(HMB_Small, cWritten.GetType());
	AssertString(HCP65_UART_NAME, cWritten.GetBoardType(3));
	AssertString(HCP65_SD_NAME, cWritten.GetBoardType(4));
	AssertTrue(cWritten.GetBoardType(16) == NULL);
	AssertString(HCP65_AUDIO_NAME, cWritten.GetBoardType(17));
	AssertString(HCP65_MEMORY_BOARD_NAME, cWritten.GetBoardType(18));
	AssertString(HCP65_AUDIO_NAME, cWritten.GetBoardType(19));
	AssertInt(0, ((CHCP65SDCard*)cWritten.GetBoard(4))->NumSectors(0));
	AssertInt(2, ((CHCP65SDCard*)cWritten.GetBoard(4))->NumSectors(1));
	cWritten.Kill();

	cHCP65.Kill();
	cMainboard.Kill();
	szError.Kill();
	DataMemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
// The mainboard's ClockRate: given to each processor as PlugIn plugs its
// boards in (before them, so the LCD Board's controller has it), and
// written back; without it the processors keep Init's.  0 and words
// aren't rates.
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65MainboardClockRate(void)
{
	CHCP65Mainboard		cMainboard;
	CHCP65				cHCP65;
	CChars				szError;
	CTextFile			cText;

	szError.Init();
	TestHCP65WriteFile("Output" _FS_ "MainboardClockRate.xml", "<Mainboard Type=\"Small\" ClockRate=\"12500000\"/>", 0);
	cMainboard.Init();
	AssertTrue(cMainboard.Read("Output" _FS_ "MainboardClockRate.xml", &szError));
	AssertString("", szError.Text());
	AssertInt(12500000, (int)cMainboard.GetClockRate());
	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	AssertTrue(cMainboard.PlugIn(&cHCP65));
	AssertLong(12500000, (int64)cHCP65.GetClockRate());
	AssertTrue(cMainboard.Write("Output" _FS_ "MainboardClockRateWritten.xml", &szError));
	cText.Init();
	AssertTrue(cText.Read("Output" _FS_ "MainboardClockRateWritten.xml"));
	AssertTrue(cText.mcText.Contains("<Mainboard Type=\"Small\" ClockRate=\"12500000\""));
	cText.Kill();
	cHCP65.Kill();
	cMainboard.Kill();

	TestHCP65WriteFile("Output" _FS_ "MainboardClockRate.xml", "<Mainboard Type=\"Small\"/>", 0);
	cMainboard.Init();
	AssertTrue(cMainboard.Read("Output" _FS_ "MainboardClockRate.xml", &szError));
	AssertInt(0, (int)cMainboard.GetClockRate());
	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	AssertTrue(cMainboard.PlugIn(&cHCP65));
	AssertLong(TEST_HCP65_MACHINE_CLOCK_RATE, (int64)cHCP65.GetClockRate());
	AssertTrue(cMainboard.Write("Output" _FS_ "MainboardClockRateWritten.xml", &szError));
	cText.Init();
	AssertTrue(cText.Read("Output" _FS_ "MainboardClockRateWritten.xml"));
	AssertFalse(cText.mcText.Contains("ClockRate"));
	cText.Kill();
	cHCP65.Kill();
	cMainboard.Kill();

	TestHCP65WriteFile("Output" _FS_ "MainboardClockRate.xml", "<Mainboard Type=\"Small\" ClockRate=\"0\"/>", 0);
	cMainboard.Init();
	AssertFalse(cMainboard.Read("Output" _FS_ "MainboardClockRate.xml", &szError));
	AssertTrue(szError.Contains("ClockRate"));
	cMainboard.Kill();
	TestHCP65WriteFile("Output" _FS_ "MainboardClockRate.xml", "<Mainboard Type=\"Small\" ClockRate=\"fast\"/>", 0);
	cMainboard.Init();
	AssertFalse(cMainboard.Read("Output" _FS_ "MainboardClockRate.xml", &szError));
	cMainboard.Kill();
	szError.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The Full Mainboard: MPU0 always fitted, MPU1 and MPU2 only when
// described, MPU1's and MPU2's sockets 16 and 17 only and no board with a
// memory window there, and no board that drives main memory in MPU0's
// socket 6; each processor's boards are its own, and the description is
// written back as read.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65MainboardFull(void)
{
	CHCP65Mainboard		cMainboard;
	CHCP65Mainboard		cWritten;
	CHCP65				acHCP65[HCP65_MAINBOARD_MAX_PROCESSORS];
	CHCP65MainMemory	cMain;
	CChars				szError;
	CFileUtil			cFileUtil;
	const char*			aszTypes[HCP65_NUM_DEVICE_SLOTS];
	const char*			szType;
	bool				bDrives;
	int					i;

	DataMemoryInit();
	szError.Init();
	cFileUtil.TouchDir("Output");

	//A Memory Board in MPU1's socket: it has no window selects.
	TestHCP65WriteFile("Output" _FS_ "MainboardFullBad.xml",
		"<Mainboard Type=\"Full\"><Processor Index=\"1\"><Board Socket=\"16\" Type=\"Memory Board\"/></Processor></Mainboard>", 0);
	cMainboard.Init();
	AssertFalse(cMainboard.Read("Output" _FS_ "MainboardFullBad.xml", &szError));
	AssertTrue(szError.Contains("memory windows"));
	cMainboard.Kill();

	//Socket 3 is MPU0's only.
	TestHCP65WriteFile("Output" _FS_ "MainboardFullBad.xml",
		"<Mainboard Type=\"Full\"><Processor Index=\"2\"><Board Socket=\"3\" Type=\"UART Board\"/></Processor></Mainboard>", 0);
	cMainboard.Init();
	AssertFalse(cMainboard.Read("Output" _FS_ "MainboardFullBad.xml", &szError));
	AssertTrue(szError.Contains("no such device socket"));
	cMainboard.Kill();

	TestHCP65WriteFile("Output" _FS_ "MainboardFullBad.xml",
		"<Mainboard Type=\"Full\"><Processor Index=\"0\"><Board Socket=\"6\" Type=\"SD Card Board\"/></Processor></Mainboard>", 0);
	szError.Set("");
	cMainboard.Init();
	AssertFalse(cMainboard.Read("Output" _FS_ "MainboardFullBad.xml", &szError));
	AssertTrue(szError.Contains("can't drive main memory"));
	cMainboard.Kill();

	TestHCP65WriteFile("Output" _FS_ "MainboardFull.xml",
		"<Mainboard Type=\"Full\">"
		"<Processor Index=\"0\"><Board Socket=\"5\" Type=\"UART Board\"/><Board Socket=\"18\" Type=\"Memory Board\"/></Processor>"
		"<Processor Index=\"2\"><Board Socket=\"16\" Type=\"UART Board\"/></Processor>"
		"</Mainboard>", 0);
	szError.Set("");
	cMainboard.Init();
	AssertTrue(cMainboard.Read("Output" _FS_ "MainboardFull.xml", &szError));
	AssertString("", szError.Text());
	AssertInt(HMB_Full, cMainboard.GetType());
	AssertTrue(cMainboard.IsFitted(0));
	AssertFalse(cMainboard.IsFitted(1));
	AssertTrue(cMainboard.IsFitted(2));
	AssertFalse(cMainboard.IsFitted(3));
	AssertNotNull(cMainboard.GetBoard(5));
	AssertNull(cMainboard.GetBoard(16));
	AssertNotNull(cMainboard.GetBoard(16, 2));
	AssertTrue(cMainboard.GetBoard(16, 2) != cMainboard.GetBoard(5));
	AssertString(HCP65_UART_NAME, cMainboard.GetBoardType(16, 2));
	AssertTrue(cMainboard.FindBoard(HCP65_UART_NAME) == cMainboard.GetBoard(5));

	AssertTrue(cMainboard.CanHold(5, HCP65_SD_NAME));
	AssertFalse(cMainboard.CanHold(6, HCP65_SD_NAME));
	AssertTrue(cMainboard.CanHold(17, HCP65_AUDIO_NAME, 2));
	AssertFalse(cMainboard.CanHold(17, HCP65_AUDIO_NAME, 1));
	AssertFalse(cMainboard.CanHold(18, HCP65_AUDIO_NAME, 2));
	AssertFalse(cMainboard.CanHold(17, HCP65_VIDEO_BOARD_NAME, 2));
	AssertFalse(cMainboard.CanHold(17, HCP65_COPROCESSOR_BOARD_NAME, 2));
	AssertTrue(cMainboard.CanHold(17, HCP65_COPROCESSOR_BOARD_NAME, 0));

	//The three processors share main memory; MPU0 has the Memory Board.
	cMain.Init();
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		acHCP65[i].Init(TEST_HCP65_MACHINE_CLOCK_RATE);
		AssertTrue(cMain.AddProcessor(&acHCP65[i]));
		acHCP65[i].SetMainMemory(&cMain);
	}
	AssertTrue(cMainboard.PlugIn(&acHCP65[0], 0));
	AssertTrue(cMainboard.PlugIn(&acHCP65[2], 2));
	AssertTrue(cMainboard.GetBoard(16, 2) == acHCP65[2].GetDevice(16));
	AssertNull(acHCP65[0].GetDevice(16));
	AssertNotNull(acHCP65[2].MainMemoryAt(0x200000));

	//Only MPU0 has the main memory channel (Mainboard Full's B4, "(MPU0 Device 1)"): MPU2's device 1 is an empty slot,
	//reading $FF, and a write to it maps nothing, where MPU0's moves the Memory Board's window.
	AssertNotNull(acHCP65[0].GetMemoryChannel());
	AssertNull(acHCP65[2].GetMemoryChannel());
	AssertNull(acHCP65[2].GetDevice(HCP65_MEMORY_CHANNEL_SLOT));
	AssertInt(0xFF, acHCP65[2].Read(0x108000));
	acHCP65[0].Write(0x108000, 0x40);
	AssertNull(acHCP65[2].MainMemoryAt(0x200000));
	AssertNotNull(acHCP65[2].MainMemoryAt(0x600000));
	acHCP65[2].Write(0x108000, 0x00);
	AssertNull(acHCP65[2].MainMemoryAt(0x200000));
	AssertNotNull(acHCP65[2].MainMemoryAt(0x600000));
	acHCP65[0].Write(0x108000, 0x00);
	AssertNotNull(acHCP65[2].MainMemoryAt(0x200000));

	//MPU1 gets a board once fitted, and MPU2's moves to socket 17.
	memset(aszTypes, 0, sizeof(aszTypes));
	aszTypes[17] = HCP65_AUDIO_NAME;
	AssertFalse(cMainboard.ChangeBoards(&acHCP65[1], aszTypes, &szError, 1));
	szError.Set("");
	cMainboard.SetFitted(1, true);
	AssertTrue(cMainboard.ChangeBoards(&acHCP65[1], aszTypes, &szError, 1));
	AssertTrue(cMainboard.GetBoard(17, 1) == acHCP65[1].GetDevice(17));
	memset(aszTypes, 0, sizeof(aszTypes));
	aszTypes[17] = HCP65_UART_NAME;
	AssertTrue(cMainboard.ChangeBoards(&acHCP65[2], aszTypes, &szError, 2));
	AssertNull(cMainboard.GetBoard(16, 2));
	AssertNotNull(cMainboard.GetBoard(17, 2));
	cMainboard.SetFitted(2, false);
	AssertTrue(cMainboard.IsFitted(2));

	//Written and read back.
	AssertTrue(cMainboard.Write("Output" _FS_ "MainboardFullWritten.xml", &szError));
	cWritten.Init();
	AssertTrue(cWritten.Read("Output" _FS_ "MainboardFullWritten.xml", &szError));
	AssertString("", szError.Text());
	AssertTrue(cWritten.IsFitted(1));
	AssertTrue(cWritten.IsFitted(2));
	AssertString(HCP65_AUDIO_NAME, cWritten.GetBoardType(17, 1));
	AssertString(HCP65_UART_NAME, cWritten.GetBoardType(17, 2));
	AssertString(HCP65_UART_NAME, cWritten.GetBoardType(5, 0));
	AssertString(HCP65_MEMORY_BOARD_NAME, cWritten.GetBoardType(18, 0));
	AssertLong(0, (int64)cWritten.GetBurst());
	cWritten.Kill();

	//Interleave: the exact mode, a burst, or nonsense; and only on the Full Mainboard.
	TestHCP65WriteFile("Output" _FS_ "MainboardFullBad.xml", "<Mainboard Type=\"Full\" Interleave=\"Instruction\"/>", 0);
	cWritten.Init();
	AssertTrue(cWritten.Read("Output" _FS_ "MainboardFullBad.xml", &szError));
	AssertLong(HCP65_MACHINE_INSTRUCTION, (int64)cWritten.GetBurst());
	cWritten.SetBurst(64);
	AssertTrue(cWritten.Write("Output" _FS_ "MainboardFullWritten.xml", &szError));
	cWritten.Kill();
	cWritten.Init();
	AssertTrue(cWritten.Read("Output" _FS_ "MainboardFullWritten.xml", &szError));
	AssertLong(64, (int64)cWritten.GetBurst());
	cWritten.Kill();
	TestHCP65WriteFile("Output" _FS_ "MainboardFullBad.xml", "<Mainboard Type=\"Full\" Interleave=\"Often\"/>", 0);
	cWritten.Init();
	AssertFalse(cWritten.Read("Output" _FS_ "MainboardFullBad.xml", &szError));
	cWritten.Kill();
	TestHCP65WriteFile("Output" _FS_ "MainboardFullBad.xml", "<Mainboard Type=\"Small\" Interleave=\"64\"/>", 0);
	cWritten.Init();
	AssertFalse(cWritten.Read("Output" _FS_ "MainboardFullBad.xml", &szError));
	AssertTrue(szError.Contains("interleave"));
	cWritten.Kill();
	szError.Set("");

	//ClockRate: every processor's clock as the boards go in, kept when written; without it each keeps its own.
	TestHCP65MainboardClockRate();

	//What fits where, for the Board Configuration dialog, whatever the mainboard is now.
	AssertTrue(CHCP65Mainboard::Fits(HMB_Full, 1, 16, HCP65_UART_NAME));
	AssertFalse(CHCP65Mainboard::Fits(HMB_Full, 1, 16, HCP65_VIDEO_BOARD_NAME));
	AssertFalse(CHCP65Mainboard::Fits(HMB_Full, 1, 3, HCP65_UART_NAME));
	AssertTrue(CHCP65Mainboard::Fits(HMB_Full, 0, 5, HCP65_UART_NAME));
	AssertFalse(CHCP65Mainboard::Fits(HMB_Full, 0, 3, HCP65_VIDEO_BOARD_NAME));
	AssertTrue(CHCP65Mainboard::Fits(HMB_Full, 0, 16, HCP65_VIDEO_BOARD_NAME));
	AssertTrue(CHCP65Mainboard::Fits(HMB_Full, 0, 18, HCP65_MEMORY_BOARD_NAME));
	AssertFalse(CHCP65Mainboard::Fits(HMB_Small, 0, 5, HCP65_UART_NAME));
	AssertFalse(CHCP65Mainboard::Fits(HMB_Small, 1, 16, HCP65_UART_NAME));
	AssertFalse(CHCP65Mainboard::Fits(HMB_Full, 0, 16, "Nonsense Board"));

	//Mainboard Full's socket 6 takes what socket 5 does but the boards that drive main memory; the Any Mainboard's takes all.
	for (i = 0; i < (int)CHCP65Mainboard::NumBoardTypes(); i++)
	{
		szType = CHCP65Mainboard::GetBoardTypeName(i);
		bDrives = (strcmp(szType, HCP65_SD_NAME) == 0) || (strcmp(szType, HCP65_GRAPHICS_NAME) == 0) || (strcmp(szType, HCP65_BLITTER_NAME) == 0);
		AssertBool(CHCP65Mainboard::Fits(HMB_Full, 0, 5, szType) && !bDrives, CHCP65Mainboard::Fits(HMB_Full, 0, 6, szType));
		AssertBool(CHCP65Mainboard::Fits(HMB_Any, 0, 5, szType), CHCP65Mainboard::Fits(HMB_Any, 0, 6, szType));
	}
	AssertTrue(CHCP65Mainboard::Fits(HMB_Full, 0, 6, HCP65_MEMORY_BOARD_NAME));
	AssertTrue(CHCP65Mainboard::Fits(HMB_Full, 0, 6, HCP65_UART_NAME));

	//SetType: not while a board is in a socket; then the processor devices come and go with Mainboard Full.
	AssertFalse(cMainboard.SetType(HMB_Small));
	AssertTrue(cMainboard.GetType() == HMB_Full);
	cWritten.Init();
	AssertTrue(cWritten.SetType(HMB_Full));
	AssertTrue(cWritten.GetType() == HMB_Full);
	AssertNotNull(cWritten.GetProcessorDevice(0));
	AssertNotNull(cWritten.GetProcessorDevice(2));
	AssertFalse(cWritten.IsFitted(1));
	cWritten.SetFitted(1, true);
	AssertTrue(cWritten.SetType(HMB_Small));
	AssertNull(cWritten.GetProcessorDevice(0));
	AssertFalse(cWritten.IsFitted(1));
	AssertFalse(cWritten.SetType((EHCP65Mainboard)99));
	AssertTrue(cWritten.GetType() == HMB_Small);
	cWritten.Kill();

	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		acHCP65[i].Kill();
	}
	cMain.Kill();
	cMainboard.Kill();
	szError.Kill();
	DataMemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
// Mainboard Full's Processor Full and Small Devices: each processor's
// identifier; MPU1 and MPU2 held in reset after MPU0's, until MPU0 lets
// them go; MPU1 asking for MPU0's attention, MPU0 interrupting MPU1 and
// sending it an NMI (its Break 2, on the edge).
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65ProcessorDevices(void)
{
	CHCP65Mainboard		cMainboard;
	CHCP65				acHCP65[HCP65_MAINBOARD_MAX_PROCESSORS];
	CHCP65MainMemory	cMain;
	CChars				szError;
	CFileUtil			cFileUtil;
	CHCP65Device*		pcFull;
	CHCP65Device*		pcSmall;
	CHCP65Registers*	pcRegisters;
	int					i;

	static const uint8 auiAsk[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xA9, 0x01,					//8002 lda #$01
		0x8F, 0x00, 0x80, 0x13,		//8004 sta $138000	The Small Device's request.
		0x80, 0xFE };				//8008 bra $8008

	DataMemoryInit();
	szError.Init();
	cFileUtil.TouchDir("Output");
	TestHCP65WriteFile("Output" _FS_ "MainboardProcessors.xml",
		"<Mainboard Type=\"Full\">"
		"<Processor Index=\"0\"><Board Socket=\"18\" Type=\"Memory Board\"/></Processor>"
		"<Processor Index=\"1\"/>"
		"<Processor Index=\"2\"/>"
		"</Mainboard>", 0);
	cMainboard.Init();
	AssertTrue(cMainboard.Read("Output" _FS_ "MainboardProcessors.xml", &szError));
	AssertString("", szError.Text());
	pcFull = cMainboard.GetProcessorDevice(0);
	pcSmall = cMainboard.GetProcessorDevice(1);
	AssertNotNull(pcFull);
	AssertNotNull(pcSmall);
	AssertTrue(pcSmall != cMainboard.GetProcessorDevice(2));
	AssertNull(cMainboard.GetBoard(HCP65_PROCESSOR_DEVICE_SOCKET));

	cMain.Init();
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		acHCP65[i].Init(TEST_HCP65_MACHINE_CLOCK_RATE);
		AssertTrue(cMain.AddProcessor(&acHCP65[i]));
		acHCP65[i].SetMainMemory(&cMain);
	}
	TestHCP65Program(&acHCP65[1], auiAsk, sizeof(auiAsk));
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		AssertTrue(cMainboard.PlugIn(&acHCP65[i], i));
	}
	AssertTrue(pcFull == acHCP65[0].GetDevice(HCP65_PROCESSOR_DEVICE_SOCKET));
	AssertTrue(pcSmall == acHCP65[1].GetDevice(HCP65_PROCESSOR_DEVICE_SOCKET));

	//NMI State's D6 and D7 are the mainboard's straps.
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		acHCP65[i].Reset();
		AssertInt(i << 6, acHCP65[i].GetRegisters()->Read(HCP65_REGISTER_NMI_STATE) & 0xC0);
	}

	//After MPU0's reset the others are held, and the Full Device is too until the kernal enables device 7.
	AssertTrue(acHCP65[1].IsHeldInReset());
	AssertTrue(acHCP65[2].IsHeldInReset());
	AssertFalse(acHCP65[0].IsHeldInReset());
	AssertLong(1000, (int64)acHCP65[1].Run(1000));
	AssertInt(0, acHCP65[1].GetMPURAM()[0x8300]);
	AssertInt(0x07, pcFull->Read(HCP65_PROCESSOR_FULL_RESETS));
	pcFull->Write(HCP65_PROCESSOR_FULL_RESETS, 0);
	AssertTrue(acHCP65[1].IsHeldInReset());
	acHCP65[0].SetDeviceEnables(1 << HCP65_PROCESSOR_DEVICE_SOCKET);

	//Released, MPU1 starts from its reset vector; MPU2 stays held.
	pcFull->Write(HCP65_PROCESSOR_FULL_RESETS, 0x02);
	AssertFalse(acHCP65[1].IsHeldInReset());
	AssertTrue(acHCP65[2].IsHeldInReset());
	AssertInt(0x02, pcFull->Read(HCP65_PROCESSOR_FULL_RESETS + 0x20));
	AssertInt(HCP65_PROCESSOR_DEVICE_OPEN_BUS, pcFull->Read(4));
	AssertInt(0, pcFull->Read(HCP65_PROCESSOR_FULL_REQUESTS));
	AssertFalse(pcFull->IsInterrupting());
	AssertInt(0x80, acHCP65[0].GetRegisters()->Read(0) & 0x80);

	//MPU1 asks: MPU0's device 7 interrupts.  The Small Device is held until MPU1's kernal enables it.
	acHCP65[1].Run(200);
	AssertInt(0, pcFull->Read(HCP65_PROCESSOR_FULL_REQUESTS));
	acHCP65[1].Reset();
	acHCP65[1].SetDeviceEnables(1 << HCP65_PROCESSOR_DEVICE_SOCKET);
	acHCP65[1].Run(200);
	AssertInt(0x01, pcSmall->Read(HCP65_PROCESSOR_SMALL_REQUEST));
	AssertInt(0x01, pcFull->Read(HCP65_PROCESSOR_FULL_REQUESTS));
	AssertTrue(pcFull->IsInterrupting());
	AssertInt(0, acHCP65[0].GetRegisters()->Read(0) & 0x80);

	//MPU0 interrupts MPU1 through its device 7 line, and MPU1 alone.
	AssertFalse(pcSmall->IsInterrupting());
	pcFull->Write(HCP65_PROCESSOR_FULL_IRQS, 0x01);
	AssertTrue(pcSmall->IsInterrupting());
	AssertFalse(cMainboard.GetProcessorDevice(2)->IsInterrupting());
	AssertInt(0, acHCP65[1].GetRegisters()->Read(0) & 0x80);
	pcFull->Write(HCP65_PROCESSOR_FULL_IRQS, 0);
	AssertFalse(pcSmall->IsInterrupting());

	//An NMI latches MPU1's Break 2 on its edge only.
	pcRegisters = acHCP65[1].GetRegisters();
	AssertInt(0, pcRegisters->Read(HCP65_REGISTER_NMI_STATE) & HCP65_NMI_BREAK_2);
	pcFull->Write(HCP65_PROCESSOR_FULL_NMIS, 0x01);
	AssertInt(HCP65_NMI_BREAK_2, pcRegisters->Read(HCP65_REGISTER_NMI_STATE) & HCP65_NMI_BREAK_2);
	AssertInt(0, acHCP65[2].GetRegisters()->Read(HCP65_REGISTER_NMI_STATE) & HCP65_NMI_BREAK_2);
	pcRegisters->Write(HCP65_REGISTER_NMI_STATE, HCP65_NMI_BREAK_2);
	pcFull->Write(HCP65_PROCESSOR_FULL_NMIS, 0x01);
	AssertInt(0, pcRegisters->Read(HCP65_REGISTER_NMI_STATE) & HCP65_NMI_BREAK_2);
	pcFull->Write(HCP65_PROCESSOR_FULL_NMIS, 0);
	pcFull->Write(HCP65_PROCESSOR_FULL_NMIS, 0x01);
	AssertInt(HCP65_NMI_BREAK_2, pcRegisters->Read(HCP65_REGISTER_NMI_STATE) & HCP65_NMI_BREAK_2);
	AssertInt(0x01, pcFull->Read(HCP65_PROCESSOR_FULL_NMIS));

	//MPU1's reset takes back its request; MPU0's holds both again.
	acHCP65[1].Reset();
	AssertInt(0, pcFull->Read(HCP65_PROCESSOR_FULL_REQUESTS));
	AssertFalse(pcFull->IsInterrupting());
	acHCP65[0].Reset();
	AssertTrue(acHCP65[1].IsHeldInReset());
	AssertTrue(acHCP65[2].IsHeldInReset());
	AssertInt(0x07, pcFull->Read(HCP65_PROCESSOR_FULL_RESETS));
	AssertInt(0, pcFull->Read(HCP65_PROCESSOR_FULL_NMIS));

	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		acHCP65[i].Kill();
	}
	cMain.Kill();
	cMainboard.Kill();
	szError.Kill();
	DataMemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
// Three processors run together: in bursts, and in the exact mode an
// instruction at a time, keeping one clock; one held in reset or stopped
// lets the time pass.  A breakpoint in one ends the machine's run.
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65MachineClocks(CHCP65Machine* pcMachine, uint64 uiSlack)
{
	int		i;
	uint64	uiCycles;

	for (i = 0; i < pcMachine->NumProcessors(); i++)
	{
		uiCycles = pcMachine->GetProcessor(i)->NumCycles();
		AssertTrue(uiCycles >= pcMachine->NumCycles());
		AssertTrue(uiCycles <= pcMachine->NumCycles() + uiSlack);
	}
}


void TestHCP65MachineInterleave(void)
{
	CHCP65Machine		cMachine;
	CHCP65				acHCP65[HCP65_MAINBOARD_MAX_PROCESSORS];
	CHCP65MemoryBoard	cMemory;
	int					i;
	uint8				uiFirst;
	uint8				uiSecond;

	static const uint8 auiCount[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xEE, 0x00, 0x83,			//8002 inc $8300
		0x80, 0xFB };				//8005 bra $8002

	static const uint8 auiStop[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xDB };						//8002 stp

	cMachine.Init();
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		acHCP65[i].Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	}
	TestHCP65AddMemory(&acHCP65[0], &cMemory);
	TestHCP65Program(&acHCP65[0], auiCount, sizeof(auiCount));
	TestHCP65Program(&acHCP65[1], auiCount, sizeof(auiCount));
	TestHCP65Program(&acHCP65[2], auiStop, sizeof(auiStop));
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		AssertTrue(cMachine.AddProcessor(&acHCP65[i]));
	}
	AssertInt(3, cMachine.NumProcessors());
	AssertTrue(cMachine.GetMainMemory() == acHCP65[2].GetMainMemory());
	AssertNotNull(acHCP65[2].MainMemoryAt(0x200000));
	AssertLong(HCP65_MACHINE_BURST, (int64)cMachine.GetBurst());
	cMachine.Reset();

	//In bursts: both count, MPU2 stops and keeps time.
	AssertLong(2000, (int64)cMachine.Run(2000));
	AssertInt(-1, cMachine.GetStoppedProcessor());
	AssertLong(2000, (int64)cMachine.NumCycles());
	TestHCP65MachineClocks(&cMachine, 8);
	AssertTrue(acHCP65[2].IsStopped());
	uiFirst = acHCP65[0].GetMPURAM()[0x8300];
	uiSecond = acHCP65[1].GetMPURAM()[0x8300];
	AssertTrue(uiFirst > 100);
	AssertTrue((uiFirst - uiSecond <= 1) && (uiSecond - uiFirst <= 1));

	//Held in reset, MPU1 lets the time pass too.
	acHCP65[1].SetHeldInReset(true);
	cMachine.Run(1000);
	AssertInt(uiSecond, acHCP65[1].GetMPURAM()[0x8300]);
	TestHCP65MachineClocks(&cMachine, 8);
	acHCP65[1].SetHeldInReset(false);

	//The exact mode: no processor more than an instruction ahead.
	cMachine.SetBurst(HCP65_MACHINE_INSTRUCTION);
	for (i = 0; i < 50; i++)
	{
		cMachine.Run(17);
		TestHCP65MachineClocks(&cMachine, 8);
	}

	//MPU1 at a breakpoint ends the run; the next run goes on from it.
	cMachine.SetBurst(0);
	AssertLong(HCP65_MACHINE_BURST, (int64)cMachine.GetBurst());
	acHCP65[1].GetModeBreakpoints(true)->Add(0x8005, true);
	AssertTrue(cMachine.Run(10000) < 10000);
	AssertInt(1, cMachine.GetStoppedProcessor());
	AssertTrue(acHCP65[1].IsAtBreakpoint());
	AssertInt(0x8005, acHCP65[1].GetMPU()->GetProgramAddress() & 0xFFFF);
	acHCP65[1].GetModeBreakpoints(true)->Remove(0x8005);
	cMachine.Run(1000);
	AssertInt(-1, cMachine.GetStoppedProcessor());

	cMachine.Kill();
	AssertNull(acHCP65[2].MainMemoryAt(0x200000));
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		acHCP65[i].Kill();
	}
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Each write to a watched address ends the machine's run, whichever
// instruction of a burst makes it: bursts of every length put it at each
// place in one, the last (the only one of the exact mode's) with none of
// the burst's cycles left.
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65MachineStops(void)
{
	CHCP65Machine		cMachine;
	CHCP65				cHCP65;
	int					iBurst;
	int					i;

	static const uint8 auiWrites[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xEE, 0x00, 0x83,			//8002 inc $8300
		0x80, 0xFB };				//8005 bra $8002

	for (iBurst = HCP65_MACHINE_INSTRUCTION; iBurst <= 40; iBurst++)
	{
		cMachine.Init();
		cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
		TestHCP65Program(&cHCP65, auiWrites, sizeof(auiWrites));
		AssertTrue(cMachine.AddProcessor(&cHCP65));
		cMachine.SetBurst(iBurst);
		cMachine.Reset();
		cHCP65.GetModeDataWatches(true)->GetWrites()->Add(0x8300, true);
		cHCP65.GetMPU()->WatchesChanged();
		for (i = 1; i <= 20; i++)
		{
			cMachine.Run(10000);
			AssertInt(0, cMachine.GetStoppedProcessor());
			AssertTrue(cHCP65.GetMPU()->IsAtWatch());
			AssertInt(i, cHCP65.GetMPURAM()[0x8300]);
		}
		cMachine.Kill();
		cHCP65.Kill();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A Mainboard Full machine from its description, as the emulator app makes
// it, running one program on all three (every Processor Board has the same
// ROM).  Each enables NMIs and device 7 and reads which processor it is
// from NMI State.  MPU0 releases MPU1 and MPU2, which each write their number to
// main memory and ask MPU0 through their Processor Small Devices; once both
// have asked MPU0 reads what they wrote, sends MPU1 an NMI and MPU2 an IRQ,
// and stops.  MPU1 takes the NMI (its handler stops); MPU2 has IRQs off, so
// its device 7 line stays low.  MPU1's and MPU2's stores, made together,
// take main memory in turn: neither latches Contention.
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65MainboardFullRun(const char* szInterleave)
{
	CHCP65Mainboard		cMainboard;
	CHCP65Machine		cMachine;
	CHCP65				acHCP65[HCP65_MAINBOARD_MAX_PROCESSORS];
	CChars				szError;
	CChars				szDescription;
	uint8*				puiROM;
	uint8*				puiRAM;
	int					i;

	static const uint8 auiProgram[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xA9, 0x10,					//8002 lda #$10
		0x8F, 0x07, 0x00, 0x10,		//8004 sta $100007	NMI State: enable (the reset's vector pull masked it).
		0xA9, 0x80,					//8008 lda #$80
		0x8F, 0x03, 0x00, 0x10,		//800A sta $100003	Device Enable Low: device 7.
		0xAF, 0x07, 0x00, 0x10,		//800E lda $100007	NMI State: D6 and D7 say which processor.
		0x29, 0xC0,					//8012 and #$C0
		0xD0, 0x2C,					//8014 bne $8042
		0xA9, 0x00,					//8016 lda #$00		MPU0: MPU1 and MPU2 released.
		0x8F, 0x01, 0x80, 0x13,		//8018 sta $138001
		0xAF, 0x00, 0x80, 0x13,		//801C lda $138000	Until both have asked.
		0xC9, 0x03,					//8020 cmp #$03
		0xD0, 0xF8,					//8022 bne $801C
		0x8D, 0x00, 0x83,			//8024 sta $8300
		0xAF, 0x01, 0x00, 0x20,		//8027 lda $200001
		0x8D, 0x01, 0x83,			//802B sta $8301
		0xAF, 0x02, 0x00, 0x20,		//802E lda $200002
		0x8D, 0x02, 0x83,			//8032 sta $8302
		0xA9, 0x01,					//8035 lda #$01
		0x8F, 0x02, 0x80, 0x13,		//8037 sta $138002	An NMI to MPU1.
		0xA9, 0x02,					//803B lda #$02
		0x8F, 0x03, 0x80, 0x13,		//803D sta $138003	An IRQ to MPU2.
		0xDB,						//8041 stp
		0x4A, 0x4A, 0x4A,			//8042 lsr  lsr  lsr	MPU1 and MPU2: 1 or 2.
		0x4A, 0x4A, 0x4A,			//8045 lsr  lsr  lsr
		0xAA,						//8048 tax
		0x9F, 0x00, 0x00, 0x20,		//8049 sta $200000,x
		0xA9, 0x01,					//804D lda #$01
		0x8F, 0x00, 0x80, 0x13,		//804F sta $138000	The Small Device's request.
		0x80, 0xFE };				//8053 bra $8053

	DataMemoryInit();
	szError.Init();
	szDescription.Init("<Mainboard Type=\"Full\"");
	if (szInterleave)
	{
		szDescription.Append(" Interleave=\"");
		szDescription.Append(szInterleave);
		szDescription.Append("\"");
	}
	szDescription.Append("><Processor Index=\"0\"><Board Socket=\"18\" Type=\"Memory Board\"/></Processor>"
		"<Processor Index=\"1\"/><Processor Index=\"2\"/></Mainboard>");
	TestHCP65WriteFile("Output" _FS_ "MainboardFullMachine.xml", szDescription.Text(), 0);
	szDescription.Kill();
	cMainboard.Init();
	AssertTrue(cMainboard.Read("Output" _FS_ "MainboardFullMachine.xml", &szError));
	AssertString("", szError.Text());

	cMachine.Init();
	cMachine.SetBurst(cMainboard.GetBurst());
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		acHCP65[i].Init(TEST_HCP65_MACHINE_CLOCK_RATE);
		TestHCP65Program(&acHCP65[i], auiProgram, sizeof(auiProgram));
		puiROM = acHCP65[i].GetMPUROM();	//NMI: $8100, a stp; RAM is at 0 after the xce.
		puiRAM = acHCP65[i].GetMPURAM();
		puiROM[0xFFEA] = puiRAM[0xFFEA] = 0x00;
		puiROM[0xFFEB] = puiRAM[0xFFEB] = 0x81;
		puiRAM[0x8100] = 0xDB;
		AssertTrue(cMainboard.PlugIn(&acHCP65[i], i));
		AssertTrue(cMachine.AddProcessor(&acHCP65[i]));
	}
	cMachine.Reset();
	AssertTrue(acHCP65[1].IsHeldInReset());
	AssertTrue(acHCP65[2].IsHeldInReset());

	cMachine.Run(20000);
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		AssertFalse(acHCP65[i].IsContention());
		AssertInt(i << 6, acHCP65[i].GetRegisters()->Read(HCP65_REGISTER_NMI_STATE) & 0xC0);
	}
	AssertTrue(acHCP65[0].IsStopped());
	AssertInt(0x03, acHCP65[0].GetMPURAM()[0x8300]);
	AssertInt(1, acHCP65[0].GetMPURAM()[0x8301]);
	AssertInt(2, acHCP65[0].GetMPURAM()[0x8302]);
	AssertFalse(acHCP65[1].IsHeldInReset());
	AssertFalse(acHCP65[2].IsHeldInReset());

	//MPU1 took the NMI; MPU2 has the IRQ waiting on its device 7 line.
	AssertTrue(acHCP65[1].IsStopped());
	AssertInt(0x8101, acHCP65[1].GetMPU()->GetProgramAddress() & 0xFFFF);
	AssertInt(HCP65_NMI_BREAK_2, acHCP65[1].GetRegisters()->Read(HCP65_REGISTER_NMI_STATE) & HCP65_NMI_SOURCES);
	AssertFalse(acHCP65[2].IsStopped());
	AssertInt(0x8053, acHCP65[2].GetMPU()->GetProgramAddress() & 0xFFFF);
	AssertInt(0, acHCP65[2].GetRegisters()->Read(HCP65_REGISTER_DEVICE_INTERRUPT_LOW) & 0x80);
	AssertInt(0x80, acHCP65[1].GetRegisters()->Read(HCP65_REGISTER_DEVICE_INTERRUPT_LOW) & 0x80);
	AssertInt(0, acHCP65[2].GetRegisters()->Read(HCP65_REGISTER_NMI_STATE) & HCP65_NMI_SOURCES);
	TestHCP65MachineClocks(&cMachine, 8);

	cMachine.Kill();
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		acHCP65[i].Kill();
	}
	cMainboard.Kill();
	szError.Kill();
	DataMemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
// The same in bursts and in the exact mode.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65MainboardFullMachine(void)
{
	TestHCP65MainboardFullRun(NULL);
	TestHCP65MainboardFullRun("Instruction");
	TestHCP65MainboardFullRun("7");
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65Machine(void)
{
	BeginTests();

	TestHCP65DeviceROM();
	TestHCP65DeviceROMFromXML();
	TestHCP65DeviceROMFromSchematic();
	TestHCP65SDCardImages();
	TestHCP65SDCardCRC();
	TestHCP65SDCardWriteRun();
	TestHCP65BootAndUserMode();
	TestHCP65DeviceTick();
	TestHCP65Timer();
	TestHCP65NMIMask();
	TestHCP65Bank0Claim();
	TestHCP65BadAccess();
	TestHCP65Contention();
	TestHCP65SharedMainMemory();
	TestHCP65MainboardChangeBoards();
	TestHCP65MainboardFull();
	TestHCP65ProcessorDevices();
	TestHCP65MachineInterleave();
	TestHCP65MachineStops();
	TestHCP65MainboardFullMachine();

	TestStatistics();
}
