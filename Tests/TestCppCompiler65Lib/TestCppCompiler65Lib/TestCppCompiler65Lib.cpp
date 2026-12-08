#include <stdlib.h>
#include "BaseLib/LeakDetector.h"
#include "TestLib/Assert.h"
#include "TestLib/TestFiles.h"
#include "CppCompilerLib/CPPBuild.h"


void TestCPP65Targets(void);
void TestIR65Backend(void);
void TestIR816Backend(void);
void TestCPP816(void);
void TestCPP816Assembly(void);
void TestCPP816Interprocedural(void);
void TestCPP65ListingIndex(void);
void TestCPP816Volatile(void);
void TestCPP65Debug(void);
void TestCPP65ForwardingReferences(void);
void TestCPPConformance(void);
void TestCPP65IR(void);
void TestCPP65Generator(void);
void TestCPP65Declarations(void);
void TestCPP65LazyHeaders(void);
void TestCPP65Spill(void);
void TestCPP65Jobs(void);
void TestCPP65HeaderCache(void);
void TestCPPOverloads(void);
void TestCPPObjectsAndNames(void);
void TestCPPCallsAndRuntime(void);
void TestCPPOptionsAndOutput(void);
void TestCPPBasicAndConversions(void);
void TestCPPOperatorsAndClasses(void);
void TestCPPDeclarationsAndAccess(void);
void TestCPPOverloadsAndTemplates(void);


//The files, in the order they run.  The front end's tests are CommonLibraries' TestCppCompilerLib.
static const STestFile gasTestFiles[] =
{
	{ TestCPPOverloads, "TestCPPOverloads", false },
	{ TestCPP65Targets, "TestCPP65Targets", false },
	{ TestCPPConformance, "TestCPPConformance", true },
	{ TestIR65Backend, "TestIR65Backend", false },
	{ TestIR816Backend, "TestIRW65C816Backend", true },
	{ TestCPP816Assembly, "TestCPPW65C816Assembly", false },
	{ TestCPP816Interprocedural, "TestCPPW65C816Interprocedural", false },
	{ TestCPP65ListingIndex, "TestCPP65ListingIndex", false },
	{ TestCPP816, "TestCPPW65C816", true },
	{ TestCPP816Volatile, "TestCPPW65C816Volatile", false },
	{ TestCPP65Debug, "TestCPP65Debug", false },
	{ TestCPP65ForwardingReferences, "TestCPP65ForwardingReferences", false },
	{ TestCPP65Generator, "TestCPP65Generator", true },
	{ TestCPP65IR, "TestCPP65IR", false },
	{ TestCPP65Declarations, "TestCPP65Declarations", false },
	{ TestCPP65LazyHeaders, "TestCPP65LazyHeaders", false },
	{ TestCPP65Spill, "TestCPP65Spill", false },
	{ TestCPP65Jobs, "TestCPP65Jobs", false },
	{ TestCPP65HeaderCache, "TestCPP65HeaderCache", false },
	{ TestCPPObjectsAndNames, "TestCPPObjectsAndNames", false },
	{ TestCPPCallsAndRuntime, "TestCPPCallsAndRuntime", false },
	{ TestCPPOptionsAndOutput, "TestCPPOptionsAndOutput", false },
	{ TestCPPBasicAndConversions, "TestCPPBasicAndConversions", false },
	{ TestCPPOperatorsAndClasses, "TestCPPOperatorsAndClasses", false },
	{ TestCPPDeclarationsAndAccess, "TestCPPDeclarationsAndAccess", false },
	{ TestCPPOverloadsAndTemplates, "TestCPPOverloadsAndTemplates", false },
};
#define NUM_TEST_FILES	(sizeof(gasTestFiles) / sizeof(STestFile))


//////////////////////////////////////////////////////////////////////////
//
// Every test file, or what the arguments choose (TestLib's TestFiles.h):
// -list, -only, and a part of the files that can be run in parts, as
// CommonLibraries' Tests/RunParallel.py runs them.
//
//////////////////////////////////////////////////////////////////////////
int __cdecl main(int argc, char** argv)
{
	int			iTotalTestsFailed;

	iTotalTestsFailed = TestFilesArguments(argc, argv, "TestCppCompiler65Lib", gasTestFiles, NUM_TEST_FILES);
	if (iTotalTestsFailed >= 0)
	{
		return iTotalTestsFailed;
	}

	//Every compile with debug information also compiled without, the code compared (DebuggerFPlan.txt F1).
	CCPPBuild::SetCheckDebugCode(getenv("TEST_CPP65_SAME_CODE") != NULL);
	BreakOnAllocation(0);
	InitTotalStatistics();
	NumberInit();

	if (getenv("TEST_CPP_CONFORMANCE_TRY") || getenv("TEST_CPP_DIFFERENTIAL"))
	{
		//One program, tried on each target (TestCPPConformanceTry or TestCPPConformanceDifferential), and nothing else.
		TestCPPConformance();
	}

	TestFilesRun(gasTestFiles, NUM_TEST_FILES);

	iTotalTestsFailed = TestTotalStatistics();

	LeakDetection();
	return iTotalTestsFailed;
}

