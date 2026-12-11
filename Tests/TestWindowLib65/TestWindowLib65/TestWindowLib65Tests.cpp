#include "TestLib/Assert.h"
#include "../../TestBaseLib65/TestBaseLib65/TestProject65.h"


//////////////////////////////////////////////////////////////////////////
//
// TestWindowLib's tests, with WindowLib, its reference native layer (WinRefLib: a window that is an image), InputLib,
// SupportLib, StandardLib, BaseLib and TestLib, each run on the 65C64 or the W65C816 (see TestProject65.cpp).
//
//////////////////////////////////////////////////////////////////////////


static const char* gaszTestWindowLib65Libraries[] = { "TestLib", "WinRefLib", "WindowLib", "InputLib", "SupportLib", "StandardLib", "BaseLib", NULL };


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestWindowLib65Tests(void)
{
	STestProject65	sProject;

	BeginTests();

	sProject.szTestProject = "TestWindowLib";
	sProject.aszLibraries = gaszTestWindowLib65Libraries;
	sProject.uiMinPrograms = 58;
	sProject.iMinTestsRun = 10283;
	sProject.uiMinProgramsW65C816 = 51;
	sProject.iMinTestsRunW65C816 = 8363;
	TestProject65RunTests(&sProject);

	TestStatistics();
}
