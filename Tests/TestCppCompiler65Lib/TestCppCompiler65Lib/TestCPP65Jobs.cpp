#include "BaseLib/FileUtil.h"
#include "BaseLib/FileBasic.h"
#include "BaseLib/DiskFile.h"
#include "BaseLib/TextFile.h"
#include "BaseLib/GlobalMemory.h"
#include "ThreadLib/WorkerThreadJobs.h"
#include "CppCompiler65Lib/CPP65Builder.h"
#include "TestLib/Assert.h"
#include "TestCPP65Context.h"
#include "CppCompilerLib/CPPTargetHost.h"


#define TEST_CPP65_JOBS_THREADS		4


//////////////////////////////////////////////////////////////////////////
//
// Starts a build of the units for pcTarget, its units compiled by pcJobs
// (NULL for one at a time).
//
//////////////////////////////////////////////////////////////////////////
static bool TestCPP65JobsBegin(CCPP65Builder* pcBuilder, CCPPTarget* pcTarget, CJobs* pcJobs, const char** aszUnits)
{
	CChars		szLibc65;
	CFileUtil	cFileUtil;
	bool		bResult;

	pcBuilder->Init();
	pcBuilder->SetTarget(pcTarget);
	pcBuilder->SetJobs(pcJobs);
	TestCPP65AddIncludeDirectories(pcBuilder);
	bResult = pcBuilder->AddStartUp();
	if (pcTarget == TestCPPTargetW65C816())
	{
		szLibc65.Init(".." _FS_ ".." _FS_ ".." _FS_ ".." _FS_ "HCP65" _FS_ "Libraries" _FS_ "Libc65");
		cFileUtil.FullPath(&szLibc65);
		pcBuilder->AddMathTables(szLibc65.Text());
		szLibc65.Kill();
	}
	TestCPP65AddUnits(pcBuilder, aszUnits, pcTarget == TestCPPTarget65C64());
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The two builders built the same program: the same map, errors, warnings
// and bytes.  (How many header declarations were left unparsed isn't the
// same: units parsed at the same time find fewer in the header index.)
//
//////////////////////////////////////////////////////////////////////////
static void TestCPP65JobsAssertSameProgram(CCPP65Builder* pcSerial, CCPP65Builder* pcParallel)
{
	CAsm65Output*	pcSerialOutput;
	CAsm65Output*	pcParallelOutput;
	SAsm65Segment*	psSerial;
	SAsm65Segment*	psParallel;
	size			i;

	AssertString(pcSerial->GetErrors(), pcParallel->GetErrors());
	AssertString(pcSerial->GetWarnings(), pcParallel->GetWarnings());
	AssertString(pcSerial->GetMap(), pcParallel->GetMap());
	pcSerialOutput = pcSerial->GetOutput();
	pcParallelOutput = pcParallel->GetOutput();
	AssertSize(pcSerialOutput->NumSegments(), pcParallelOutput->NumSegments());
	for (i = 0; (i < pcSerialOutput->NumSegments()) && (i < pcParallelOutput->NumSegments()); i++)
	{
		psSerial = pcSerialOutput->GetSegment(i);
		psParallel = pcParallelOutput->GetSegment(i);
		AssertInt(psSerial->uiAddress, psParallel->uiAddress);
		AssertSize(psSerial->cBytes.NumElements(), psParallel->cBytes.NumElements());
		if (psSerial->cBytes.NumElements() == psParallel->cBytes.NumElements())
		{
			AssertTrue(memcmp(psSerial->cBytes.GetData(), psParallel->cBytes.GetData(), psSerial->cBytes.NumElements()) == 0);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// As TestCPP65JobsAssertSameProgram, with as many units compiled again.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPP65JobsAssertSame(CCPP65Builder* pcSerial, CCPP65Builder* pcParallel)
{
	TestCPP65JobsAssertSameProgram(pcSerial, pcParallel);
	AssertSize(pcSerial->NumCompiledAgain(), pcParallel->NumCompiledAgain());
}


//////////////////////////////////////////////////////////////////////////
//
// The JobsProject compiled a unit at a time and by four threads gives the
// same program.  First.cpp is compiled again (Twice, in
// Last.cpp, was exported after it), and so is Middle.cpp: the Outer it
// inlines (exported in First.cpp's first turn) calls Twice too.  Main.cpp,
// after Last.cpp, finds all of them.  Middle.cpp calls a member template
// defined outside its class with its declaration's default argument, which
// its second compile finds on the definition
// (CCPPInstantiator::DeclaredDefaultArguments).
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65JobsProject(void)
{
	static const char*	aszUnits[] = { "Input/CPP65/JobsProject/First.cpp", "Input/CPP65/JobsProject/Middle.cpp", "Input/CPP65/JobsProject/Last.cpp", "Input/CPP65/JobsProject/Main.cpp", NULL };
	CWorkerThreadJobs	cJobs;
	CCPP65Builder		cSerial;
	CCPP65Builder		cParallel;
	CCPP65Builder		cForced;
	STestCPP65Run		sRun;
	CCPPTarget*			pcTarget;
	int					i;
	bool				bSerial;
	bool				bParallel;

	cJobs.Init(TEST_CPP65_JOBS_THREADS);
	AssertInt(TEST_CPP65_JOBS_THREADS, cJobs.NumThreads());
	for (i = 0; i < 2; i++)
	{
		pcTarget = (i == 0) ? TestCPPTarget65C64() : TestCPPTargetW65C816();
		bSerial = TestCPP65JobsBegin(&cSerial, pcTarget, NULL, aszUnits);
		bSerial &= cSerial.Link();
		AssertString("", cSerial.GetErrors());
		AssertTrue(bSerial);

		bParallel = TestCPP65JobsBegin(&cParallel, pcTarget, &cJobs, aszUnits);
		bParallel &= cParallel.Link();
		AssertString("", cParallel.GetErrors());
		AssertTrue(bParallel);

		TestCPP65JobsAssertSame(&cSerial, &cParallel);
		AssertSize(2, cParallel.NumCompiledAgain());

		//Every unit generated again in its turn, as if it had missed a function exported while it inlined.
		TestCPP65JobsBegin(&cForced, pcTarget, &cJobs, aszUnits);
		cForced.SetForceImportsMissed(true);
		AssertTrue(cForced.Link());
		AssertString("", cForced.GetErrors());
		TestCPP65JobsAssertSame(&cSerial, &cForced);
		//Each of the four units' turns, and the two compiled again.
		AssertSize(4 + 2, cForced.NumImportsMissed());
		cForced.Kill();

		if (bParallel && (pcTarget == TestCPPTarget65C64()))
		{
			TestCPP65BeginBuilt(&sRun, &cParallel);
			AssertTrue(TestCPP65Run(&sRun, 1000000) < 1000000);
			AssertInt((5 * 2 + 1) * 3, (int32)TestCPP65MPU(&sRun)->GetA());
			TestCPP65End(&sRun);
		}
		cParallel.Kill();
		cSerial.Kill();
	}
	cJobs.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A unit generated again (it missed a function exported while it inlined)
// is generated from the syntax tree the first time left, in which each
// template's definition has been given its declaration's default arguments:
// they aren't taken for ones the definition gives, which are refused.  A
// member template defined outside its class, and a function template
// declared and then defined.  [dcl.fct.default] 4 and 6
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65JobsAgainDefaultArguments(void)
{
	static const char*	aszUnits[] = { "Input/CPP65/AgainProject/Main.cpp", NULL };
	CCPP65Builder		cOnce;
	CCPP65Builder		cTwice;
	STestCPP65Run		sRun;
	CCPPTarget*			pcTarget;
	int					i;
	bool				bBuilt;

	for (i = 0; i < 2; i++)
	{
		pcTarget = (i == 0) ? TestCPPTarget65C64() : TestCPPTargetW65C816();
		TestCPP65JobsBegin(&cOnce, pcTarget, NULL, aszUnits);
		AssertTrue(cOnce.Link());
		AssertString("", cOnce.GetErrors());

		TestCPP65JobsBegin(&cTwice, pcTarget, NULL, aszUnits);
		cTwice.SetForceImportsMissed(true);
		bBuilt = cTwice.Link();
		AssertString("", cTwice.GetErrors());
		AssertTrue(bBuilt);
		AssertSize(1, cTwice.NumImportsMissed());
		TestCPP65JobsAssertSame(&cOnce, &cTwice);

		if (bBuilt && (pcTarget == TestCPPTarget65C64()))
		{
			TestCPP65BeginBuilt(&sRun, &cTwice);
			AssertTrue(TestCPP65Run(&sRun, 1000000) < 1000000);
			AssertInt(5 + 9 + 1 + 40 + 60, (int32)TestCPP65MPU(&sRun)->GetA());
			TestCPP65End(&sRun);
		}
		cTwice.Kill();
		cOnce.Kill();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// BaseLib's index tree units (their headers' declarations shared by the
// units through the header index) compiled a unit at a time and by four
// threads are the same, for both targets.
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65JobsBaseLib(void)
{
	static const char*	aszUnits[] = { "BaseLib/IndexTreeFile.cpp", "BaseLib/IndexTreeEvictedList.cpp", "BaseLib/IndexTreeEvicting.cpp", "BaseLib/IndexTreeEvictionStrategy.cpp", NULL };
	CWorkerThreadJobs	cJobs;
	CCPP65Builder		cSerial;
	CCPP65Builder		cParallel;
	CCPP65Builder*		pcBuilder;
	CCPPTarget*			pcTarget;
	int					i;
	int					j;

	cJobs.Init(TEST_CPP65_JOBS_THREADS);
	for (i = 0; i < 2; i++)
	{
		pcTarget = (i == 0) ? TestCPPTarget65C64() : TestCPPTargetW65C816();
		for (j = 0; j < 2; j++)
		{
			pcBuilder = (j == 0) ? &cSerial : &cParallel;
			TestCPP65JobsBegin(pcBuilder, pcTarget, (j == 0) ? NULL : &cJobs, aszUnits);
			pcBuilder->SetRemoveUnused(false);
			pcBuilder->AddSource("Main.cpp", "int main() { return 0; }\n");
			pcBuilder->Link();
			AssertString("", pcBuilder->GetErrors());
		}
		AssertTrue(cSerial.NumLazySkipped() > 0);
		TestCPP65JobsAssertSame(&cSerial, &cParallel);
		cParallel.Kill();
		cSerial.Kill();
	}
	cJobs.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// With unit reports each unit is reported once as it finishes, by name,
// and the two units compiled again are reported again.
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65JobsUnitReports(void)
{
	static const char*		aszUnits[] = { "Input/CPP65/JobsProject/First.cpp", "Input/CPP65/JobsProject/Middle.cpp", "Input/CPP65/JobsProject/Last.cpp", "Input/CPP65/JobsProject/Main.cpp", NULL };
	CWorkerThreadJobs		cJobs;
	CCPP65Builder			cBuilder;
	CArrayCPP65UnitReports	asReports;
	SCPP65UnitReport*		psReport;
	CCPPTarget*				pcTarget;
	int						i;
	size					j;
	size					uiFirst;
	size					uiAgain;
	CArrayChars				aszNames;

	cJobs.Init(TEST_CPP65_JOBS_THREADS);
	for (i = 0; i < 2; i++)
	{
		pcTarget = (i == 0) ? TestCPPTarget65C64() : TestCPPTargetW65C816();
		TestCPP65JobsBegin(&cBuilder, pcTarget, &cJobs, aszUnits);
		cBuilder.SetUnitReports(true);
		AssertTrue(cBuilder.Link());
		AssertString("", cBuilder.GetErrors());

		asReports.Init();
		cBuilder.TakeUnitReports(&asReports);
		aszNames.Init();
		uiFirst = 0;
		uiAgain = 0;
		for (j = 0; j < asReports.NumElements(); j++)
		{
			psReport = asReports.Get(j);
			AssertString("", psReport->szErrors.Text());
			if (psReport->bAgain)
			{
				uiAgain++;
			}
			else
			{
				uiFirst++;
				aszNames.Add(psReport->szName.Text());
			}
		}
		AssertSize(4, uiFirst);
		AssertSize(2, uiAgain);
		AssertTrue(aszNames.Contains("First.cpp"));
		AssertTrue(aszNames.Contains("Middle.cpp"));
		AssertTrue(aszNames.Contains("Last.cpp"));
		AssertTrue(aszNames.Contains("Main.cpp"));
		aszNames.Kill();
		CCPP65Builder::KillUnitReports(&asReports);

		//Taken: none are left.
		asReports.Init();
		cBuilder.TakeUnitReports(&asReports);
		AssertSize(0, asReports.NumElements());
		CCPP65Builder::KillUnitReports(&asReports);
		cBuilder.Kill();
	}
	cJobs.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Changes a byte in the middle of the file.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPP65JobsDamageFile(const char* szFile)
{
	CFileBasic	cFile;
	uint8		uiByte;
	filePos		iMiddle;

	cFile.Init(DiskFile(szFile));
	AssertTrue(cFile.Open(EFM_ReadWrite));
	iMiddle = cFile.Size() / 2;
	AssertTrue(cFile.Seek(iMiddle));
	AssertTrue(cFile.ReadInt8(&uiByte));
	uiByte ^= 0x10;
	AssertTrue(cFile.Seek(iMiddle));
	AssertTrue(cFile.WriteInt8(uiByte));
	AssertTrue(cFile.Close());
	cFile.Kill();
}


//A project written to Output for TestCPP65JobsUnitsDirectory, whose sources change from one build to the next.
#define TEST_CPP65_JOBS_UNITS_DIRECTORY	"Output" _FS_ "CPP65JobsUnits"
#define TEST_CPP65_JOBS_UNITS_KEPT		TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "Program.objects"
#define TEST_CPP65_JOBS_UNITS_LISTING	TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_ "Units" _FS_ "Main.lst"


struct STestCPP65JobsSource
{
	const char*	szName;
	const char*	szText;
};


//////////////////////////////////////////////////////////////////////////
//
// Writes the sources (up to one with no name) over those there.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPP65JobsWriteSources(const STestCPP65JobsSource* psSources)
{
	CTextFile	cFile;
	CChars		szPath;
	size		i;

	for (i = 0; psSources[i].szName; i++)
	{
		szPath.Init(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_);
		szPath.Append(psSources[i].szName);
		cFile.Init(psSources[i].szText);
		AssertTrue(cFile.Write(szPath.Text()));
		cFile.Kill();
		szPath.Kill();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Builds the project written, with szMadeWith's units directory (none if it
// is NULL), and its listings in Output's <szListings>.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPP65JobsBuildSources(CCPP65Builder* pcBuilder, CCPPTarget* pcTarget, CJobs* pcJobs, const char* szMadeWith, const char* szListings)
{
	static const char*	aszNone[] = { NULL };
	static const char*	aszUnits[] = { "First.cpp", "Middle.cpp", "Last.cpp", "Main.cpp" };
	CChars				szDirectory;
	CFileUtil			cFileUtil;
	size				i;

	TestCPP65JobsBegin(pcBuilder, pcTarget, pcJobs, aszNone);
	pcBuilder->SetListingDirectory(szListings);
	if (szMadeWith)
	{
		pcBuilder->SetUnitsDirectory(TEST_CPP65_JOBS_UNITS_KEPT, szMadeWith);
	}
	szDirectory.Init(TEST_CPP65_JOBS_UNITS_DIRECTORY);
	cFileUtil.FullPath(&szDirectory);
	for (i = 0; i < 4; i++)
	{
		pcBuilder->AddUnit("Units", szDirectory.Text(), aszUnits[i]);
	}
	szDirectory.Kill();
	AssertTrue(pcBuilder->Link());
	AssertString("", pcBuilder->GetErrors());
}


//////////////////////////////////////////////////////////////////////////
//
// The project as it is written now, built with the units directory and
// without, is the same program, with the same listings; with it units were
// compiled uiCompiles times, and uiReused of the four weren't at all.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPP65JobsAssertUnits(CCPPTarget* pcTarget, CJobs* pcJobs, const char* szMadeWith, size uiCompiles, size uiReused)
{
	static const char*	aszListings[] = { "Units" _FS_ "First.lst", "Units" _FS_ "Middle.lst", "Units" _FS_ "Last.lst", "Units" _FS_ "Main.lst" };
	CCPP65Builder		cWithout;
	CCPP65Builder		cWith;
	CTextFile			cWithoutFile;
	CTextFile			cWithFile;
	CChars				szPath;
	size				i;

	TestCPP65JobsBuildSources(&cWithout, pcTarget, pcJobs, NULL, TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "Without");
	TestCPP65JobsBuildSources(&cWith, pcTarget, pcJobs, szMadeWith, TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With");
	AssertSize(0, cWithout.NumReused());
	AssertSize(uiCompiles, cWith.NumCompiles());
	AssertSize(uiReused, cWith.NumReused());
	TestCPP65JobsAssertSameProgram(&cWithout, &cWith);
	for (i = 0; i < 4; i++)
	{
		szPath.Init(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "Without" _FS_);
		szPath.Append(aszListings[i]);
		cWithoutFile.Init();
		AssertTrue(cWithoutFile.Read(szPath.Text()));
		szPath.Set(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_);
		szPath.Append(aszListings[i]);
		cWithFile.Init();
		AssertTrue(cWithFile.Read(szPath.Text()));
		AssertString(cWithoutFile.Text(), cWithFile.Text());
		cWithFile.Kill();
		cWithoutFile.Kill();
		szPath.Kill();
	}
	cWith.Kill();
	cWithout.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The file kept in szDirectory of the unit szUnit (its name without .cpp).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPP65JobsKeptFile(const char* szDirectory, const char* szUnit, const char* szExtension, CChars* pszDest)
{
	CArrayChars	aszFiles;
	CFileUtil	cFileUtil;
	CChars		szName;
	size		i;
	size		uiFound;

	szName.Init(szUnit);
	szName.Append('-');
	aszFiles.Init();
	cFileUtil.FindFilesWithNameContaining(szDirectory, szName.Text(), &aszFiles);
	pszDest->Init();
	uiFound = 0;
	for (i = 0; i < aszFiles.NumElements(); i++)
	{
		if (cFileUtil.IsExtension(aszFiles.GetText(i), szExtension))
		{
			pszDest->Set(aszFiles.GetText(i));
			uiFound++;
		}
	}
	AssertSize(1, uiFound);
	aszFiles.Kill();
	szName.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// With a units directory (CCPP65Builder::SetUnitsDirectory) a build only
// compiles what has changed since the one before, and what took something
// of that from it, and the program, its listings and its warnings are always
// what a build without one gives.  First.cpp and Middle.cpp are compiled
// twice, as Last.cpp exports Twice after them.  The changes are to Twice,
// to a function exported before Middle.cpp, to a header, and Twice no longer
// being exported, so that neither is compiled again after all.  What is kept
// isn't used by another compiler, nor is what is damaged or gone.
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65JobsUnitsDirectory(void)
{
	static const STestCPP65JobsSource	asSources[] =
	{
		{ "Jobs.h", "#pragma once\nint Twice(int x);\nint Outer(int x);\nint UseOuter(int x);\ninline int Third(int x) { return x + 3; }\n" },
		{ "First.cpp", "#include \"Jobs.h\"\nshort gs = 70000;\nint Outer(int x)\n{\n\treturn Twice(x) + 1;\n}\n" },
		{ "Middle.cpp", "#include \"Jobs.h\"\nint UseOuter(int x)\n{\n\treturn Third(Outer(x));\n}\n" },
		{ "Last.cpp", "int Twice(int x)\n{\n\treturn x * 2;\n}\n" },
		{ "Main.cpp", "#include \"Jobs.h\"\nint main()\n{\n\treturn UseOuter(5);\n}\n" },
		{ NULL, NULL }
	};
	static const STestCPP65JobsSource	asOtherCallee[] = { { "Last.cpp", "int Twice(int x)\n{\n\treturn x * 5;\n}\n" }, { NULL, NULL } };
	static const STestCPP65JobsSource	asOtherBefore[] = { { "First.cpp", "#include \"Jobs.h\"\nint Outer(int x)\n{\n\treturn Twice(x) + 7;\n}\n" }, { NULL, NULL } };
	static const STestCPP65JobsSource	asOtherHeader[] = { { "Jobs.h", "#pragma once\nint Twice(int x);\nint Outer(int x);\nint UseOuter(int x);\ninline int Third(int x) { return x + 9; }\n" }, { NULL, NULL } };
	static const STestCPP65JobsSource	asNotExported[] = { { "Last.cpp", "static int gi;\nint Twice(int x)\n{\n\tgi++;\n\treturn x * 2 + gi;\n}\n" }, { NULL, NULL } };
	CWorkerThreadJobs	cJobs;
	CJobs*				pcJobs;
	CCPPTarget*			pcTarget;
	CFileUtil			cFileUtil;
	CChars				szObject;
	int					i;

	//The units are read back with the allocators they were written with, by name, as hcp65build and the IDE have them.
	MemoryInit();
	cJobs.Init(TEST_CPP65_JOBS_THREADS);
	for (i = 0; i < 4; i++)
	{
		pcTarget = (i < 2) ? TestCPPTarget65C64() : TestCPPTargetW65C816();
		pcJobs = (i % 2) ? &cJobs : NULL;
		cFileUtil.RemoveDir(TEST_CPP65_JOBS_UNITS_DIRECTORY);
		AssertTrue(cFileUtil.TouchDir(TEST_CPP65_JOBS_UNITS_DIRECTORY));

		//Nothing kept yet, then what that build kept, and what the one after it did.
		TestCPP65JobsWriteSources(asSources);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 6, 0);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 0, 4);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 0, 4);

		//What they all inline changes: First.cpp and Middle.cpp are only compiled again, having nothing of it the first time.
		TestCPP65JobsWriteSources(asOtherCallee);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 4, 0);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 0, 4);

		//First.cpp changes, and so what Middle.cpp and Main.cpp inline.
		TestCPP65JobsWriteSources(asOtherBefore);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 5, 1);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 0, 4);

		//A header changes, for every unit that includes it.
		TestCPP65JobsWriteSources(asOtherHeader);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 5, 1);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 0, 4);

		//Twice isn't exported any more: nothing is compiled again, so the units that were need their first compiles after all.
		TestCPP65JobsWriteSources(asNotExported);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 4, 0);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 0, 4);
		TestCPP65JobsWriteSources(asOtherCallee);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 4, 0);

		//An object or a listing that isn't what was kept, or is gone: its unit is compiled.
		TestCPP65JobsKeptFile(TEST_CPP65_JOBS_UNITS_KEPT, "Last", "o65", &szObject);
		TestCPP65JobsDamageFile(szObject.Text());
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 1, 3);
		AssertTrue(cFileUtil.Delete(szObject.Text()));
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 1, 3);
		AssertTrue(cFileUtil.Exists(szObject.Text()));
		szObject.Kill();
		TestCPP65JobsDamageFile(TEST_CPP65_JOBS_UNITS_LISTING);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 1, 3);
		AssertTrue(cFileUtil.Delete(TEST_CPP65_JOBS_UNITS_LISTING));
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 1, 3);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "One", 0, 4);

		//Another compiler doesn't use them, nor does this one when a byte of their index is wrong.
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "Two", 6, 0);
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "Two", 0, 4);
		TestCPP65JobsDamageFile(TEST_CPP65_JOBS_UNITS_KEPT _FS_ "Units");
		TestCPP65JobsAssertUnits(pcTarget, pcJobs, "Two", 6, 0);
	}
	cJobs.Kill();
	MemoryKill();
}


//Two programs that share a library, for TestCPP65JobsLibraryDirectory.
#define TEST_CPP65_JOBS_LIBRARY_KEPT	TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "Library.objects"


//What they are built for, and by.
struct STestCPP65JobsTarget
{
	CCPPTarget*	pcTarget;
	CJobs*		pcJobs;		//NULL for one unit at a time.
};


//////////////////////////////////////////////////////////////////////////
//
// Builds the program szProgram: its own source, and the library's three,
// kept for the other program if szMadeWith isn't NULL.  szDefine is the
// library's, NULL for none.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPP65JobsBuildShared(CCPP65Builder* pcBuilder, STestCPP65JobsTarget* psTarget, const char* szProgram, const char* szMadeWith, const char* szDefine, bool bRead)
{
	static const char*	aszNone[] = { NULL };
	static const char*	aszUnits[] = { "First.cpp", "Middle.cpp", "Last.cpp" };
	CChars				szDirectory;
	CChars				szPath;
	CFileUtil			cFileUtil;
	size				i;

	TestCPP65JobsBegin(pcBuilder, psTarget->pcTarget, psTarget->pcJobs, aszNone);
	szPath.Init(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_);
	szPath.Append(szMadeWith ? "With" : "Without")->Append(szProgram);
	pcBuilder->SetListingDirectory(szPath.Text());
	if (szMadeWith)
	{
		szPath.Append(".objects");
		pcBuilder->SetUnitsDirectory(szPath.Text(), szMadeWith, bRead);
		pcBuilder->SetLibraryDirectory("Shared", TEST_CPP65_JOBS_LIBRARY_KEPT);
	}
	szDirectory.Init(TEST_CPP65_JOBS_UNITS_DIRECTORY);
	cFileUtil.FullPath(&szDirectory);
	szPath.Set(szProgram);
	szPath.Append(".cpp");
	pcBuilder->AddUnit("Program", szDirectory.Text(), szPath.Text());
	for (i = 0; i < 3; i++)
	{
		pcBuilder->AddUnit("Shared", szDirectory.Text(), aszUnits[i], true);
	}
	if (szDefine)
	{
		pcBuilder->AddDefine("Shared", szDefine);
	}
	szPath.Kill();
	szDirectory.Kill();
	AssertTrue(pcBuilder->Link());
	AssertString("", pcBuilder->GetErrors());
}


//////////////////////////////////////////////////////////////////////////
//
// The program szProgram, built with the library's units kept and without, is
// the same, with the same listings; with them units were compiled
// uiCompiles times, and uiReused of the four weren't at all.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPP65JobsAssertShared(STestCPP65JobsTarget* psTarget, const char* szProgram, const char* szMadeWith, const char* szDefine, size uiCompiles, size uiReused, bool bRead = true)
{
	static const char*	aszListings[] = { "Shared" _FS_ "First.lst", "Shared" _FS_ "Middle.lst", "Shared" _FS_ "Last.lst", "Program" _FS_ "One.lst", "Program" _FS_ "Two.lst" };
	CCPP65Builder		cWithout;
	CCPP65Builder		cWith;
	CFileUtil			cFileUtil;
	CChars				szWithout;
	CChars				szWith;
	size				i;

	TestCPP65JobsBuildShared(&cWithout, psTarget, szProgram, NULL, szDefine, true);
	TestCPP65JobsBuildShared(&cWith, psTarget, szProgram, szMadeWith, szDefine, bRead);
	AssertSize(uiCompiles, cWith.NumCompiles());
	AssertSize(uiReused, cWith.NumReused());
	TestCPP65JobsAssertSameProgram(&cWithout, &cWith);
	for (i = 0; i < 5; i++)
	{
		szWithout.Init(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "Without");
		szWithout.Append(szProgram)->Append(_FS_)->Append(aszListings[i]);
		szWith.Init(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With");
		szWith.Append(szProgram)->Append(_FS_)->Append(aszListings[i]);
		AssertBool(cFileUtil.Exists(szWithout.Text()), cFileUtil.Exists(szWith.Text()));
		if (cFileUtil.Exists(szWithout.Text()))
		{
			AssertTrue(cFileUtil.Compare(szWithout.Text(), szWith.Text()));
		}
		szWith.Kill();
		szWithout.Kill();
	}
	cWith.Kill();
	cWithout.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// szProgram forgets its own last build, so that only the library's units are
// left to use.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPP65JobsForgetProgram(const char* szProgram)
{
	CFileUtil	cFileUtil;
	CChars		szPath;

	szPath.Init(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With");
	szPath.Append(szProgram);
	cFileUtil.RemoveDir(szPath.Text());
	szPath.Append(".objects");
	cFileUtil.RemoveDir(szPath.Text());
	szPath.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The folder in the library's kept units' that one way of compiling them
// has: the only one there.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPP65JobsLibrarySet(CChars* pszDest, size uiSets)
{
	CFileUtil	cFileUtil;
	CArrayChars	aszSets;

	aszSets.Init();
	cFileUtil.FindAllDirectories(TEST_CPP65_JOBS_LIBRARY_KEPT, &aszSets);
	AssertSize(uiSets, aszSets.NumElements());
	pszDest->Init(aszSets.NumElements() ? aszSets.GetText(0) : "");
	aszSets.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A library's units kept for every program (CCPP65Builder::
// SetLibraryDirectory): the first build of a program takes them from
// another's, and is the same as without, with the same listings.  Middle.cpp
// inlines Hook, which is each program's own, so Two can't use One's.  A
// change to the library is compiled by the first program built after it.
// Units compiled with another define are kept beside them, and another
// compiler's in place of them.  A file that is damaged or gone is made again.
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65JobsLibraryDirectory(void)
{
	static const STestCPP65JobsSource	asSources[] =
	{
		{ "Shared.h", "#pragma once\n#ifndef SHARED_ADDED\n#define SHARED_ADDED 1\n#endif\nint Hook(int x);\nint Twice(int x);\nint Outer(int x);\nint UseHook(int x);\n" },
		{ "First.cpp", "#include \"Shared.h\"\nshort gs = 70000;\nint Outer(int x)\n{\n\treturn Twice(x) + SHARED_ADDED;\n}\n" },
		{ "Middle.cpp", "#include \"Shared.h\"\nint UseHook(int x)\n{\n\treturn Hook(x) + SHARED_ADDED;\n}\n" },
		{ "Last.cpp", "int Twice(int x)\n{\n\treturn x * 2;\n}\n" },
		{ "One.cpp", "#include \"Shared.h\"\nint Hook(int x)\n{\n\treturn x + 1;\n}\nint main()\n{\n\treturn UseHook(Outer(5));\n}\n" },
		{ "Two.cpp", "#include \"Shared.h\"\nint Hook(int x)\n{\n\treturn x - 7;\n}\nint main()\n{\n\treturn Outer(UseHook(3));\n}\n" },
		{ NULL, NULL }
	};
	static const STestCPP65JobsSource	asOtherLast[] = { { "Last.cpp", "int Twice(int x)\n{\n\treturn x * 5;\n}\n" }, { NULL, NULL } };
	static const char*	aszExtensions[] = { "o65", "lst", "unit" };
	CWorkerThreadJobs		cJobs;
	STestCPP65JobsTarget	sTarget;
	CFileUtil				cFileUtil;
	CChars					szSet;
	CChars					szFile;
	int						i;
	int						iFile;

	MemoryInit();
	cJobs.Init(TEST_CPP65_JOBS_THREADS);
	for (i = 0; i < 4; i++)
	{
		sTarget.pcTarget = (i < 2) ? TestCPPTarget65C64() : TestCPPTargetW65C816();
		sTarget.pcJobs = (i % 2) ? &cJobs : NULL;
		cFileUtil.RemoveDir(TEST_CPP65_JOBS_UNITS_DIRECTORY);
		AssertTrue(cFileUtil.TouchDir(TEST_CPP65_JOBS_UNITS_DIRECTORY));
		TestCPP65JobsWriteSources(asSources);

		//Two is built for the first time after One: only it, twice as it inlines what comes after it, and Middle.cpp, which has its Hook.
		TestCPP65JobsAssertShared(&sTarget, "One", "A", NULL, 6, 0);
		TestCPP65JobsAssertShared(&sTarget, "Two", "A", NULL, 3, 2);
		TestCPP65JobsAssertShared(&sTarget, "One", "A", NULL, 0, 4);
		TestCPP65JobsAssertShared(&sTarget, "Two", "A", NULL, 0, 4);

		//The library changes: One compiles it, and Two, whose own last build has the old one, only itself.
		TestCPP65JobsWriteSources(asOtherLast);
		TestCPP65JobsAssertShared(&sTarget, "One", "A", NULL, 3, 1);
		TestCPP65JobsAssertShared(&sTarget, "Two", "A", NULL, 1, 3);

		//A file of Last.cpp's that is damaged or gone.
		for (iFile = 0; iFile < 3; iFile++)
		{
			TestCPP65JobsLibrarySet(&szSet, 1);
			TestCPP65JobsKeptFile(szSet.Text(), "Last", aszExtensions[iFile], &szFile);
			TestCPP65JobsDamageFile(szFile.Text());
			TestCPP65JobsForgetProgram("Two");
			TestCPP65JobsAssertShared(&sTarget, "Two", "A", NULL, 3, 2);
			AssertTrue(cFileUtil.Delete(szFile.Text()));
			TestCPP65JobsForgetProgram("Two");
			TestCPP65JobsAssertShared(&sTarget, "Two", "A", NULL, 3, 2);
			TestCPP65JobsForgetProgram("Two");
			TestCPP65JobsAssertShared(&sTarget, "Two", "A", NULL, 2, 3);
			szFile.Kill();
			szSet.Kill();
		}

		//Rebuilt, a program uses none of them, and its are kept.
		TestCPP65JobsAssertShared(&sTarget, "Two", "A", NULL, 6, 0, false);
		TestCPP65JobsForgetProgram("Two");
		TestCPP65JobsAssertShared(&sTarget, "Two", "A", NULL, 2, 3);

		//Another define has units of its own, but for Last.cpp, which doesn't use it: Two's last build has that.
		TestCPP65JobsAssertShared(&sTarget, "Two", "A", "SHARED_ADDED=4", 4, 1);
		TestCPP65JobsLibrarySet(&szSet, 2);
		szSet.Kill();
		TestCPP65JobsForgetProgram("Two");
		TestCPP65JobsAssertShared(&sTarget, "Two", "A", NULL, 2, 3);

		//Another compiler uses none of them, and leaves only its own.
		TestCPP65JobsAssertShared(&sTarget, "Two", "B", NULL, 6, 0);
		TestCPP65JobsLibrarySet(&szSet, 1);
		szSet.Kill();
		TestCPP65JobsForgetProgram("Two");
		TestCPP65JobsAssertShared(&sTarget, "Two", "B", NULL, 2, 3);
	}
	cJobs.Kill();
	MemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static CAsm65Object* TestCPP65JobsObject(CCPP65Builder* pcBuilder, const char* szUnit)
{
	size	ui;

	for (ui = 0; ui < pcBuilder->NumUnitObjects(); ui++)
	{
		if (strcmp(pcBuilder->GetUnitObject(ui)->GetName(), szUnit) == 0)
		{
			return pcBuilder->GetUnitObject(ui);
		}
	}
	AssertTrue(false);
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// With a units directory the units' objects are linked from their files: none
// of them is in memory once the program is linked, and they can be linked
// again (CCPP65Builder::LinkWith), to the same programs as objects in memory
// are.  One whose file has changed since is an error that names it.
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65JobsLinkFromFiles(void)
{
	static const STestCPP65JobsSource	asSources[] =
	{
		{ "First.cpp", "int Twice(int x);\nint Outer(int x)\n{\n\treturn Twice(x) + 1;\n}\n" },
		{ "Last.cpp", "int Twice(int x)\n{\n\treturn x * 2;\n}\n" },
		{ NULL, NULL }
	};
	static const char*	aszNone[] = { NULL };
	static const char*	aszMains[] = { "int Outer(int x);\nint main()\n{\n\treturn Outer(3);\n}\n", "int Twice(int x);\nint main()\n{\n\treturn Twice(4);\n}\n" };
	CCPP65Builder		acBuilders[2];
	CCPPTarget*			pcTarget;
	CFileUtil			cFileUtil;
	CChars				szDirectory;
	CChars				szFile;
	int					i;
	int					iBuilder;
	size				ui;

	MemoryInit();
	szDirectory.Init(TEST_CPP65_JOBS_UNITS_DIRECTORY);
	cFileUtil.FullPath(&szDirectory);
	for (i = 0; i < 2; i++)
	{
		pcTarget = (i == 0) ? TestCPPTarget65C64() : TestCPPTargetW65C816();
		cFileUtil.RemoveDir(TEST_CPP65_JOBS_UNITS_DIRECTORY);
		AssertTrue(cFileUtil.TouchDir(TEST_CPP65_JOBS_UNITS_DIRECTORY));
		TestCPP65JobsWriteSources(asSources);

		//The second's are in files.
		for (iBuilder = 0; iBuilder < 2; iBuilder++)
		{
			TestCPP65JobsBegin(&acBuilders[iBuilder], pcTarget, NULL, aszNone);
			if (iBuilder == 1)
			{
				acBuilders[iBuilder].SetUnitsDirectory(TEST_CPP65_JOBS_UNITS_KEPT, "One");
			}
			acBuilders[iBuilder].AddUnit("Units", szDirectory.Text(), "First.cpp");
			acBuilders[iBuilder].AddUnit("Units", szDirectory.Text(), "Last.cpp");
		}
		for (ui = 0; ui < 2; ui++)
		{
			AssertTrue(acBuilders[0].LinkWith("Main.cpp", aszMains[ui]));
			AssertTrue(acBuilders[1].LinkWith("Main.cpp", aszMains[ui]));
			AssertString("", acBuilders[1].GetErrors());
			TestCPP65JobsAssertSameProgram(&acBuilders[0], &acBuilders[1]);
			AssertTrue(TestCPP65JobsObject(&acBuilders[0], "First.cpp")->NumSections() > 0);
			AssertSize(0, TestCPP65JobsObject(&acBuilders[1], "First.cpp")->NumSections());
			AssertSize(0, TestCPP65JobsObject(&acBuilders[1], "Last.cpp")->NumSections());
		}

		TestCPP65JobsKeptFile(TEST_CPP65_JOBS_UNITS_KEPT, "Last", "o65", &szFile);
		AssertTrue(cFileUtil.Delete(szFile.Text()));
		szFile.Kill();
		AssertFalse(acBuilders[1].LinkWith("Main.cpp", aszMains[1]));
		AssertTrue(strstr(acBuilders[1].GetErrors(), "Last.cpp: The object's file can't be read, or has changed since it was made\n") != NULL);
		acBuilders[1].Kill();
		acBuilders[0].Kill();
	}
	szDirectory.Kill();
	MemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
// Two libraries' units of one name, and one in a folder of a library, have
// listings of their own, in folders with their libraries' names, as in the
// libraries (CCPPBuild::GetListingPath).  All of them are kept for the next
// build, and for other programs.  A listing that is no unit's is deleted, and
// nothing else there is.
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65JobsSameNames(void)
{
	static const STestCPP65JobsSource	asSources[] =
	{
		{ "A" _FS_ "Same.cpp", "int InA(int x)\n{\n\treturn x + 1;\n}\n" },
		{ "A" _FS_ "Sub" _FS_ "Same.cpp", "int InSub(int x)\n{\n\treturn x + 2;\n}\n" },
		{ "B" _FS_ "Same.cpp", "int InA(int x);\nint InSub(int x);\nint main()\n{\n\treturn InA(InSub(5));\n}\n" },
		{ NULL, NULL }
	};
	static const char*	aszNone[] = { NULL };
	static const char*	aszListings[] = { "A" _FS_ "Same.lst", "A" _FS_ "Sub" _FS_ "Same.lst", "B" _FS_ "Same.lst" };
	static const char*	aszLabels[] = { "_InA__Fi:", "_InSub__Fi:", "_main:" };
	CCPP65Builder		cBuilder;
	CCPPTarget*			pcTarget;
	CFileUtil			cFileUtil;
	CTextFile			cFile;
	CChars				szA;
	CChars				szB;
	CChars				szPath;
	int					i;
	int					iBuild;
	size				ui;

	MemoryInit();
	szA.Init(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "A");
	szB.Init(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "B");
	cFileUtil.FullPath(&szA);
	cFileUtil.FullPath(&szB);
	for (i = 0; i < 2; i++)
	{
		pcTarget = (i == 0) ? TestCPPTarget65C64() : TestCPPTargetW65C816();
		cFileUtil.RemoveDir(TEST_CPP65_JOBS_UNITS_DIRECTORY);
		AssertTrue(cFileUtil.TouchDir(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "A" _FS_ "Sub"));
		AssertTrue(cFileUtil.TouchDir(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "B"));
		TestCPP65JobsWriteSources(asSources);
		for (iBuild = 0; iBuild < 3; iBuild++)
		{
			if (iBuild == 1)
			{
				AssertTrue(cFileUtil.TouchDir(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_ "Gone"));
				AssertTrue(cFileUtil.Copy(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_ "A" _FS_ "Same.lst", TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_ "Same.lst"));
				AssertTrue(cFileUtil.Copy(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_ "A" _FS_ "Same.lst", TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_ "Gone" _FS_ "Same.lst"));
				AssertTrue(cFileUtil.Copy(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_ "A" _FS_ "Same.lst", TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_ "Gone" _FS_ "Notes.txt"));
			}
			else if (iBuild == 2)
			{
				//Only the libraries' are left.
				AssertTrue(cFileUtil.RemoveDir(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With"));
				AssertTrue(cFileUtil.RemoveDir(TEST_CPP65_JOBS_UNITS_KEPT));
			}

			TestCPP65JobsBegin(&cBuilder, pcTarget, NULL, aszNone);
			cBuilder.SetListingDirectory(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With");
			cBuilder.SetUnitsDirectory(TEST_CPP65_JOBS_UNITS_KEPT, "One");
			cBuilder.SetLibraryDirectory("A", TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "A.objects");
			cBuilder.SetLibraryDirectory("B", TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "B.objects");
			cBuilder.AddUnit("A", szA.Text(), "Same.cpp");
			cBuilder.AddUnit("A", szA.Text(), "Sub" _FS_ "Same.cpp");
			cBuilder.AddUnit("B", szB.Text(), "Same.cpp");
			AssertTrue(cBuilder.Link());
			AssertString("", cBuilder.GetErrors());
			AssertSize((iBuild == 0) ? 0 : 3, cBuilder.NumReused());
			cBuilder.Kill();

			for (ui = 0; ui < 3; ui++)
			{
				szPath.Init(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_);
				szPath.Append(aszListings[ui]);
				cFile.Init();
				AssertTrue(cFile.Read(szPath.Text()));
				AssertTrue((cFile.Text() != NULL) && (strstr(cFile.Text(), aszLabels[ui]) != NULL));
				cFile.Kill();
				szPath.Kill();
			}
			AssertFalse(cFileUtil.Exists(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_ "Same.lst"));
			AssertFalse(cFileUtil.Exists(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_ "Gone" _FS_ "Same.lst"));
			AssertBool(iBuild == 1, cFileUtil.Exists(TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With" _FS_ "Gone" _FS_ "Notes.txt"));
		}
	}
	szB.Kill();
	szA.Kill();
	MemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
// A project's sources given as full paths, and as a path out of the
// project's directory and back, are the same units as the names relative
// to it (CCPP65Builder::AddProjectSources): hcp65build's plain command
// line passes them as they were typed.
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65JobsFullPathSources(void)
{
	static const char*	aszUnits[] = { "Input/CPP65/JobsProject/First.cpp", "Input/CPP65/JobsProject/Middle.cpp", "Input/CPP65/JobsProject/Last.cpp", "Input/CPP65/JobsProject/Main.cpp", NULL };
	CCPP65Builder		cRelative;
	CCPP65Builder		cFull;
	CArrayChars			aszSources;
	CFileUtil			cFileUtil;
	CChars				szDirectory;
	CChars				szPath;
	bool				bResult;

	bResult = TestCPP65JobsBegin(&cRelative, TestCPPTarget65C64(), NULL, aszUnits);
	bResult &= cRelative.Link();
	AssertString("", cRelative.GetErrors());
	AssertTrue(bResult);

	szDirectory.Init("Input" _FS_ "CPP65" _FS_ "JobsProject");
	cFileUtil.FullPath(&szDirectory);
	aszSources.Init();
	aszSources.Add("First.cpp");
	szPath.Init(szDirectory);
	cFileUtil.AppendToPath(&szPath, "Middle.cpp");
	aszSources.Add(szPath.Text());
	szPath.Kill();
	aszSources.Add(".." _FS_ "JobsProject" _FS_ "Last.cpp");
	szPath.Init(szDirectory);
	cFileUtil.AppendToPath(&szPath, "Main.cpp");
	aszSources.Add(szPath.Text());
	szPath.Kill();

	cFull.Init();
	cFull.SetTarget(TestCPPTarget65C64());
	TestCPP65AddIncludeDirectories(&cFull);
	bResult = cFull.AddStartUp();
	cFull.AddProjectSources("JobsProject", szDirectory.Text(), &aszSources, false);
	AssertSize(4, cFull.NumUnitsToCompile());
	bResult &= cFull.Link();
	AssertString("", cFull.GetErrors());
	AssertTrue(bResult);
	TestCPP65JobsAssertSame(&cRelative, &cFull);

	cFull.Kill();
	aszSources.Kill();
	szDirectory.Kill();
	cRelative.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A builder has no target of its own: until SetTarget gives it one it adds
// and builds nothing, each refusal an error saying why.  Nor does it with a
// target that has no linker (the host's, which only checks).
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65JobsNoTarget(void)
{
	static const char*	szNoTarget = "CCPP65Builder::SetTarget must be called before anything is added or built.\n";
	CCPP65Builder		cBuilder;
	CCPP65Builder		cHost;
	CChars				szExpected;

	cBuilder.Init();
	AssertFalse(cBuilder.AddStartUp());
	AssertFalse(cBuilder.AddSource("Main.cpp", "int main(void) { return 0; }"));
	cBuilder.AddUnit("JobsProject", "Input" _FS_ "CPP65" _FS_ "JobsProject", "Main.cpp");
	AssertSize(0, cBuilder.NumUnitsToCompile());
	AssertFalse(cBuilder.Link());

	szExpected.Init();
	szExpected.Append(szNoTarget)->Append(szNoTarget)->Append(szNoTarget)->Append(szNoTarget);
	AssertString(szExpected.Text(), cBuilder.GetErrors());
	szExpected.Kill();
	cBuilder.Kill();

	cHost.Init();
	cHost.SetTarget(GetCPPHostTarget());
	AssertFalse(cHost.AddStartUp());
	AssertFalse(cHost.Link());
	AssertString("The Host target has no linker.\nThe Host target has no linker.\n", cHost.GetErrors());
	cHost.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65Jobs(void)
{
	BeginTests();

	TestCPP65JobsProject();
	TestCPP65JobsAgainDefaultArguments();
	TestCPP65JobsBaseLib();
	TestCPP65JobsUnitReports();
	TestCPP65JobsUnitsDirectory();
	TestCPP65JobsLibraryDirectory();
	TestCPP65JobsLinkFromFiles();
	TestCPP65JobsSameNames();
	TestCPP65JobsFullPathSources();
	TestCPP65JobsNoTarget();

	TestStatistics();
}
