#include <string.h>
#include "TestLib/Assert.h"
#include "AssemblerLib/AsmProfile.h"
#include "Assembler65Lib/Asm65ProfileRecorder.h"


//////////////////////////////////////////////////////////////////////////
//
// A recorder that wasn't told to count records nothing and adds nothing to
// the profile; one that was, counts.
//
//////////////////////////////////////////////////////////////////////////
static void TestAsm65ProfileRecorderCount(void)
{
	CAsmProfile				cProfile;
	CAsm65ProfileRecorder	cRecorder;
	SAsmProfileStep			sStep;
	const char*				szMap;

	szMap = "Sections\n  0x00001000 0x00000010 text._Main\n\nSymbols\n";
	memset(&sStep, 0, sizeof(SAsmProfileStep));
	sStep.uiAddress = 0x1000;
	sStep.uiCycles = 5;

	cProfile.Init();
	cRecorder.Init(&cProfile, szMap, NULL, "axy");
	cRecorder.Record(&sStep);
	cRecorder.End();
	AssertLong(0, cProfile.NumCycles());
	cRecorder.Kill();

	cRecorder.Init(&cProfile, szMap, NULL, "axy");
	cRecorder.Count();
	cRecorder.Record(&sStep);
	cRecorder.End();
	AssertLong(5, cProfile.NumCycles());
	cRecorder.Kill();
	cProfile.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65ProfileRecorder(void)
{
	BeginTests();

	TestAsm65ProfileRecorderCount();

	TestStatistics();
}
