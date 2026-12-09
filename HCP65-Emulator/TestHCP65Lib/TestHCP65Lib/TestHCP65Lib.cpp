#include "BaseLib/TypeNames.h"
#include "BaseLib/TypeConverter.h"
#include "BaseLib/NumberControl.h"
#include "BaseLib/LeakDetector.h"
#include "BaseLib/GlobalMemory.h"
#include "TestLib/Assert.h"
#include "TestLib/AssertStatistics.h"
#include "HCP65ProgramBuild.h"


void TestHCP65Machine(void);
void TestHCP65MemoryBoard(void);
void TestHCP65Audio(void);
void TestHCP65UART(void);
void TestHCP65VIA(void);
void TestHCP65PS2(void);
void TestHCP65Video(void);
void TestHCP65Blitter(void);
void TestHCP65Graphics(void);
void TestHCP65LCD(void);
void TestHCP65Coprocessor(void);
void TestHCP65Debugger(void);
void TestHCP65Font(void);
void TestHCP65Kernal(void);


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int __cdecl main(int argc, char** argv)
{
	int	iTotalTestsFailed;

	BreakOnAllocation(0);
	InitTotalStatistics();

	TypesInit();
	TypeConverterInit();
	NumberInit();
	MemoryInit();

	TestHCP65Font();
	TestHCP65Machine();
	TestHCP65MemoryBoard();
	TestHCP65Audio();
	TestHCP65UART();
	TestHCP65VIA();
	TestHCP65PS2();
	TestHCP65Video();
	TestHCP65Blitter();
	TestHCP65Graphics();
	TestHCP65LCD();
	TestHCP65Coprocessor();
	TestHCP65Debugger();
	TestHCP65Kernal();
	HCP65KillProgramJobs();

	MemoryKill();
	NumberKill();
	TypeConverterKill();
	TypesKill();

	iTotalTestsFailed = TestTotalStatistics();

	LeakDetection();
	return iTotalTestsFailed;
}
