#include "BaseLib/TypeNames.h"
#include "BaseLib/TypeConverter.h"
#include "BaseLib/NumberControl.h"
#include "BaseLib/LeakDetector.h"
#include "BaseLib/GlobalMemory.h"
#include "TestLib/Assert.h"
#include "TestLib/AssertStatistics.h"
#include "TestLib/TestFiles.h"
#include "HCP65ProgramBuild.h"


void TestHCP65Machine(void);
void TestHCP65MemoryBoard(void);
void TestHCP65Audio(void);
void TestHCP65UART(void);
void TestHCP65VIA(void);
void TestHCP65PS2(void);
void TestHCP65Video(void);
void TestWinHCP65(void);
void TestRaster65(void);
void TestHCP65Blitter(void);
void TestHCP65Graphics(void);
void TestHCP65LCD(void);
void TestHCP65Coprocessor(void);
void TestHCP65Clock(void);
void TestHCP65Debugger(void);
void TestHCP65Font(void);
void TestHCP65Kernal(void);


//The files, in the order they run: the kernal tests' groups can be run in parts (TestFiles.h; CommonLibraries'
//Tests/RunParallel.py).
static const STestFile gasTestFiles[] =
{
	{ TestHCP65Font, "TestHCP65Font", false },
	{ TestHCP65Machine, "TestHCP65Machine", false },
	{ TestHCP65MemoryBoard, "TestHCP65MemoryBoard", false },
	{ TestHCP65Audio, "TestHCP65Audio", false },
	{ TestHCP65UART, "TestHCP65UART", false },
	{ TestHCP65VIA, "TestHCP65VIA", false },
	{ TestHCP65PS2, "TestHCP65PS2", false },
	{ TestHCP65Video, "TestHCP65Video", false },
	{ TestWinHCP65, "TestWinHCP65", false },
	{ TestRaster65, "TestRaster65", false },
	{ TestHCP65Blitter, "TestHCP65Blitter", false },
	{ TestHCP65Graphics, "TestHCP65Graphics", false },
	{ TestHCP65LCD, "TestHCP65LCD", false },
	{ TestHCP65Coprocessor, "TestHCP65Coprocessor", false },
	{ TestHCP65Clock, "TestHCP65Clock", false },
	{ TestHCP65Debugger, "TestHCP65Debugger", false },
	{ TestHCP65Kernal, "TestHCP65Kernal", true },
};
#define NUM_TEST_FILES	(sizeof(gasTestFiles) / sizeof(gasTestFiles[0]))


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int __cdecl main(int argc, char** argv)
{
	int	iTotalTestsFailed;

	iTotalTestsFailed = TestFilesArguments(argc, argv, "TestHCP65Lib", gasTestFiles, NUM_TEST_FILES);
	if (iTotalTestsFailed >= 0)
	{
		return iTotalTestsFailed;
	}

	BreakOnAllocation(0);
	InitTotalStatistics();

	TypesInit();
	TypeConverterInit();
	NumberInit();
	MemoryInit();

	TestFilesRun(gasTestFiles, NUM_TEST_FILES);
	HCP65KillProgramJobs();

	MemoryKill();
	NumberKill();
	TypeConverterKill();
	TypesKill();

	iTotalTestsFailed = TestTotalStatistics();

	LeakDetection();
	return iTotalTestsFailed;
}
