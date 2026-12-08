#include <string.h>
#include "BaseLib/LeakDetector.h"
#include "BaseLib/TypeNames.h"
#include "BaseLib/TypeConverter.h"
#include "BaseLib/NumberControl.h"
#include "MicroprocessorLib/65C64InstructionFactory.h"
#include "TestLib/Assert.h"
#include "TestLib/AssertStatistics.h"
#include "../../../../CommonLibraries/Tests/TestBaseLib65/TestBaseLib65/TestTarget65.h"
#include "TestLibc65Context.h"


void TestLibc65String(void);
void TestLibc65Ctype(void);
void TestLibc65Stdlib(void);
void TestLibc65Time(void);
void TestLibc65Stdarg(void);
void TestLibc65Limits(void);
void TestLibc65Freestanding(void);
void TestLibc65Reentrant(void);
void TestLibc65Exception(void);
void TestLibc65Stdio(void);
void TestLibc65SoftFloat(void);


//////////////////////////////////////////////////////////////////////////
//
// Libc65 is compiled with CppCompilerLib's 65C64 generator and run on MicroprocessorLib's 65C64, or with "W65C816"
// ("816" for short) for the W65C816 compiler and run on its fast core.
//
//////////////////////////////////////////////////////////////////////////
int __cdecl main(int argc, char** argv)
{
	int	iTotalTestsFailed;

	if (!TestTarget65Choose(argc, argv, &gpcTestLibc65Target))
	{
		return 2;
	}
	BreakOnAllocation(0);
	InitTotalStatistics();

	TypesInit();
	TypeConverterInit();
	NumberInit();
	C65C64InstructionFactory::GetInstance()->Init();

	TestLibc65String();
	TestLibc65Ctype();
	TestLibc65Stdlib();
	TestLibc65Time();
	TestLibc65Stdarg();
	TestLibc65Limits();
	TestLibc65Freestanding();
	TestLibc65Reentrant();
	TestLibc65Exception();
	TestLibc65Stdio();
	TestLibc65SoftFloat();

	C65C64InstructionFactory::GetInstance()->Kill();
	NumberKill();
	TypeConverterKill();
	TypesKill();

	iTotalTestsFailed = TestTotalStatistics();

	LeakDetection();
	return iTotalTestsFailed;
}

