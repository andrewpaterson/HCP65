#include "BaseLib/Define.h"
#include "TestProject65.h"


void TestBaseLib65Tests(void);
void TestFatW65C816Layout(void);


//////////////////////////////////////////////////////////////////////////
//
// The FAT structures' layout on the W65C816, then BaseLib's tests.
//
//////////////////////////////////////////////////////////////////////////
static void TestBaseLib65All(void)
{
	TestFatW65C816Layout();
	TestBaseLib65Tests();
}


//////////////////////////////////////////////////////////////////////////
//
// BaseLib's own tests (TestBaseLib), compiled from their real source with CppCompilerLib's 65C64 generator and run on
// MicroprocessorLib's 65C64, or with "W65C816" ("816" for short) compiled for the W65C816 and run on its fast core.
//
//////////////////////////////////////////////////////////////////////////
int __cdecl main(int argc, char** argv)
{
	return TestProject65Main(argc, argv, TestBaseLib65All);
}

