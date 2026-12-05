#include <stdio.h>
#include "BaseLib/Chars.h"
#include "TestLib/Assert.h"
#include "TestLibc65Context.h"


//A freestanding header's program (Input/Freestanding): what its main returns, or the status it ends with, wherever
//the header is right; ../FreestandingHostCheck.py says what that is with the host's compiler and its own headers.
struct STestLibc65Freestanding
{
	const char*		szFile;
	int32			iExpected;
	const char**	aszUnits;	//The Libc65 units it is linked with.
};


static const char*	gaszFreestandingNone[] = { NULL };
static const char*	gaszFreestandingFloat[] = { "softfloat.cpp", "softfloat.asm", "string.asm", NULL };


//The headers of a freestanding C++14 implementation ([compliance] Table 16; CppCompilerLib's Cpp14CompliancePlan.txt
//D1), a program or more each.
static const STestLibc65Freestanding gasTestLibc65Freestanding[] =
{
	{ "cstddef.cpp",								511,	gaszFreestandingNone },
	{ "climits.cpp",								31,		gaszFreestandingNone },
	{ "cfloat.cpp",									511,	gaszFreestandingFloat },
	{ "limits.cpp",									32767,	gaszFreestandingFloat },
	{ "cstdint.cpp",								255,	gaszFreestandingNone },
	{ "cstdarg_cstdbool_cstdalign_ciso646.cpp",		11116,	gaszFreestandingNone },
};


//////////////////////////////////////////////////////////////////////////
//
// The text of a file of Input/Freestanding into pszSource.  False if it
// can't be read.
//
//////////////////////////////////////////////////////////////////////////
static bool TestLibc65FreestandingRead(const char* szFile, CChars* pszSource)
{
	CChars	szPath;
	FILE*	pFile;
	char	ac[4096];
	size	uiRead;

	szPath.Init("Input" _FS_ "Freestanding" _FS_);
	szPath.Append(szFile);
	pFile = fopen(szPath.Text(), "rb");
	szPath.Kill();
	if (!pFile)
	{
		return false;
	}
	for (uiRead = fread(ac, 1, sizeof(ac), pFile); uiRead > 0; uiRead = fread(ac, 1, sizeof(ac), pFile))
	{
		pszSource->Append(ac, uiRead);
	}
	fclose(pFile);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Each freestanding header's program compiled for the target with
// Libc65's headers, linked and run: it returns what the table says.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65FreestandingHeaders(void)
{
	const STestLibc65Freestanding*	psProgram;
	STestLibc65Run					sRun;
	CChars							szSource;
	CChars							szNotRight;
	size							i;
	int32							iResult;

	szNotRight.Init();
	for (i = 0; i < sizeof(gasTestLibc65Freestanding) / sizeof(STestLibc65Freestanding); i++)
	{
		psProgram = &gasTestLibc65Freestanding[i];
		szSource.Init();
		if (!TestLibc65FreestandingRead(psProgram->szFile, &szSource))
		{
			szNotRight.Append(psProgram->szFile)->Append(" (not read) ");
			szSource.Kill();
			continue;
		}
		if (!TestLibc65Begin(&sRun, psProgram->aszUnits, "", szSource.Text()))
		{
			szNotRight.Append(psProgram->szFile)->Append(" (not built) ");
		}
		else if (!TestLibc65Run(&sRun, 20000000))
		{
			szNotRight.Append(psProgram->szFile)->Append(" (not finished) ");
		}
		else
		{
			iResult = TestLibc65Return(&sRun);
			if (iResult != psProgram->iExpected)
			{
				szNotRight.Append(psProgram->szFile)->Append(" (")->Append((int)iResult)->Append(", not ")->Append((int)psProgram->iExpected)->Append(") ");
			}
		}
		TestLibc65End(&sRun);
		szSource.Kill();
	}
	AssertString("", szNotRight.Text());
	szNotRight.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65Freestanding(void)
{
	BeginTests();

	TestLibc65FreestandingHeaders();

	TestStatistics();
}
