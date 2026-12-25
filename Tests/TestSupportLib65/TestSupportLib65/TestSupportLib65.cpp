#include "BaseLib/Define.h"
#include "../../TestBaseLib65/TestBaseLib65/TestProject65.h"


void TestSupportLib65Tests(void);


//////////////////////////////////////////////////////////////////////////
//
// SupportLib's own tests (TestSupportLib), compiled from their real source with CppCompilerLib's 65C64 generator and
// run on MicroprocessorLib's 65C64, or with "W65C816" ("816" for short) compiled for the W65C816 and run on its fast
// core.
//
//////////////////////////////////////////////////////////////////////////
int __cdecl main(int argc, char** argv)
{
	return TestProject65Main(argc, argv, TestSupportLib65Tests);
}

