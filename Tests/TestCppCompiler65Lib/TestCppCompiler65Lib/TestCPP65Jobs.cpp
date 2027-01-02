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


//A project written to Output for TestCPP65JobsUnitsFile, whose sources change from one build to the next.
#define TEST_CPP65_JOBS_UNITS_DIRECTORY	"Output" _FS_ "CPP65JobsUnits"
#define TEST_CPP65_JOBS_UNITS_FILE		TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "Program.functions"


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
// Builds the project written, with szMadeWith's units file (none if it is
// NULL), and its listings in Output's <szListings>.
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
		pcBuilder->SetUnitsFile(TEST_CPP65_JOBS_UNITS_FILE, szMadeWith);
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
// The project as it is written now, built with the units file and without, is
// the same program, with the same listings; with it uiReplayed of its units
// exported what the file had of them and uiAgain were compiled twice.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPP65JobsAssertUnitsFile(CCPPTarget* pcTarget, CJobs* pcJobs, const char* szMadeWith, size uiReplayed, size uiAgain)
{
	static const char*	aszListings[] = { "First.lst", "Middle.lst", "Last.lst", "Main.lst" };
	CCPP65Builder		cWithout;
	CCPP65Builder		cWith;
	CTextFile			cWithoutFile;
	CTextFile			cWithFile;
	CChars				szPath;
	size				i;

	TestCPP65JobsBuildSources(&cWithout, pcTarget, pcJobs, NULL, TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "Without");
	TestCPP65JobsBuildSources(&cWith, pcTarget, pcJobs, szMadeWith, TEST_CPP65_JOBS_UNITS_DIRECTORY _FS_ "With");
	AssertSize(0, cWithout.NumReplayed());
	AssertSize(uiReplayed, cWith.NumReplayed());
	AssertSize(uiAgain, cWith.NumCompiledAgain());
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
// With a units file (CCPP65Builder::SetUnitsFile) First.cpp and Middle.cpp,
// which are compiled twice, are only compiled the second time in a build
// after it, whatever has changed since: the program, its listings and its
// warnings are always what a build without the file gives.  The changes are
// to the function both wait for, to one exported before the second of them,
// to a header, and the function no longer being exported, so that neither is
// compiled again after all.  The file isn't used by another compiler, or
// when it is damaged.
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65JobsUnitsFile(void)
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

		//No file yet, then the one that build wrote, and the one written from it.
		TestCPP65JobsWriteSources(asSources);
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "One", 0, 2);
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "One", 2, 0);
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "One", 2, 0);

		//What they inline changes, but not what they export before it is there.
		TestCPP65JobsWriteSources(asOtherCallee);
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "One", 2, 0);

		//First.cpp changes, and so what is exported before Middle.cpp.
		TestCPP65JobsWriteSources(asOtherBefore);
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "One", 0, 2);
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "One", 2, 0);

		//A header changes, for every unit that includes it.
		TestCPP65JobsWriteSources(asOtherHeader);
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "One", 0, 2);
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "One", 2, 0);

		//Twice isn't exported any more: nothing is compiled again, so the units that replayed are compiled after all.
		TestCPP65JobsWriteSources(asNotExported);
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "One", 0, 0);
		TestCPP65JobsWriteSources(asOtherCallee);
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "One", 0, 2);

		//Another compiler doesn't use it, nor does this one when a byte of it is wrong.
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "Two", 0, 2);
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "Two", 2, 0);
		TestCPP65JobsDamageFile(TEST_CPP65_JOBS_UNITS_FILE);
		TestCPP65JobsAssertUnitsFile(pcTarget, pcJobs, "Two", 0, 2);
	}
	cJobs.Kill();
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
	TestCPP65JobsUnitsFile();
	TestCPP65JobsFullPathSources();
	TestCPP65JobsNoTarget();

	TestStatistics();
}
