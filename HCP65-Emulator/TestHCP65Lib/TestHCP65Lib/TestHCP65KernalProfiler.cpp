#include <stdio.h>
#ifdef _WIN32
#include <process.h>
#define TestKernalProfilerProcess	_getpid
#else
#include <unistd.h>
#define TestKernalProfilerProcess	getpid
#endif
#include "BaseLib/Chars.h"
#include "HCP65Lib/HCP65.h"
#include "TestHCP65KernalProfiler.h"
#include "TestLib/Assert.h"
#include "TestHCP65Kernal.h"
#include "Assembler65Lib/Asm65ProfiledCore.h"


//////////////////////////////////////////////////////////////////////////
//
// The debug server on the started machine pcHCP65 and a client over the
// shared memory szChannel names, stopped at the kernal's start then
// going on; the program's debug records (szDebug) and map (szMap) read
// into the recorder.  The program at szPath is counted in its process
// from when that starts (Tick).  The PC's process ID is added to
// szChannel: every process on the PC shares the names, and another run of
// the tests may be using it.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalProfiler::Init(CHCP65* pcHCP65, const char* szDebug, const char* szMap, const char* szChannel, const char* szPath)
{
	char	szName[SHARED_MEMORY_NAME_SIZE];

	mszPath = szPath;
	muiUser = 0;
	mbProfiled = false;
	mulliCountedCycles = 0;

	mcDebug.Init();
	AssertTrue(mcDebug.ReadFile(szDebug));
	mcMap.Init();
	AssertTrue(mcMap.Read(szMap));
	mcProfile.Init();
	mcRecorder.Init(&mcProfile, mcMap.Text(), mcDebug.GetLines(), ASM65_PROFILE_REGISTERS_W65C816);
	mcTarget.Init(pcHCP65);
	mcServerChannel.Init();
	mcClientChannel.Init();
	snprintf(szName, sizeof(szName), "%s.%d", szChannel, (int)TestKernalProfilerProcess());
	AssertTrue(mcServerChannel.Create(szName));
	AssertTrue(mcClientChannel.Connect(szName));
	mcServer.Init(&mcServerChannel, &mcTarget);
	mcClient.Init(&mcClientChannel);
	AssertTrue(mcClient.Hello());
	AssertTrue(TestKernalDebugWait(&mcServer, &mcClient));
	AssertInt(DS_Start, mcClient.GetStopReason());
	AssertTrue(mcClient.CanProfile());
	AssertTrue(mcClient.FindBreakpointSpace("User", &muiUser));
	AssertTrue(mcClient.Continue());
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalProfiler::Kill(void)
{
	mcClient.Kill();
	mcServer.Kill();
	mcClientChannel.Kill();
	mcServerChannel.Kill();
	mcTarget.Kill();
	mcRecorder.Kill();
	mcProfile.Kill();
	mcMap.Kill();
	mcDebug.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The machine run for uiCycles through the server, going on past every
// stop; the stop for the program's process starting turns its counting
// on.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalProfiler::Tick(uint32 uiCycles)
{
	uint32	uiProcess;

	mcServer.Tick(uiCycles);
	mcClient.Poll(1);
	if (!mbProfiled && mcClient.IsStopped() && (mcClient.GetStopReason() == DS_Process) && mcClient.FindProcess(mszPath, &uiProcess))
	{
		AssertTrue(mcClient.Profile(mcRecorder.GetProgram(), muiUser, uiProcess));
		mbProfiled = true;
	}
	if (mcClient.IsStopped())
	{
		mcClient.Continue();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The program's counts, which come when it ends, added to the profile.
// False if it wasn't counted or they didn't come.
//
//////////////////////////////////////////////////////////////////////////
bool CTestKernalProfiler::Counts(void)
{
	CAsmProfileCounts	cCounts;
	bool				bAdded;
	int					i;

	for (i = 0; (i < 100) && (mcClient.NumProfileCounts() == 0); i++)
	{
		mcServer.Tick(0);
		mcClient.Poll(1);
	}
	AssertTrue(mbProfiled);
	AssertInt(1, (int)mcClient.NumProfileCounts());
	if (!mbProfiled || (mcClient.NumProfileCounts() != 1))
	{
		return false;
	}
	cCounts.Init();
	bAdded = mcClient.GetProfileCounts(&cCounts) && mcRecorder.AddCounts(&cCounts);
	AssertTrue(bAdded);
	mulliCountedCycles = cCounts.mulliCycles;
	cCounts.Kill();
	return bAdded;
}


//////////////////////////////////////////////////////////////////////////
//
// The report (its uiMost costliest functions) written to szProfile, and
// the call tree to szProfile's name with .tree, leaving out nodes of less
// than ulliPart of the run.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalProfiler::WriteReport(const char* szProfile, size uiMost, uint64 ulliPart)
{
	CChars	szTree;
	FILE*	pFile;

	AssertTrue(mcProfile.WriteReport(szProfile, uiMost));
	szTree.Init(szProfile)->Append(".tree");
	pFile = fopen(szTree.Text(), "w");
	AssertNotNull(pFile);
	if (pFile)
	{
		fprintf(pFile, "%llu cycles\n", (unsigned long long)mcProfile.NumCycles());
		TestKernalWriteProfileTree(pFile, &mcProfile, ASM_TREE_ROOT, -1, mcProfile.NumCycles() / ulliPart);
		fclose(pFile);
	}
	szTree.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CDebugClient* CTestKernalProfiler::GetClient(void)
{
	return &mcClient;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CAsmProfile* CTestKernalProfiler::GetProfile(void)
{
	return &mcProfile;
}


//////////////////////////////////////////////////////////////////////////
//
// The counted run's cycles (Counts): fewer than the machine's, as kernal
// calls aren't counted.
//
//////////////////////////////////////////////////////////////////////////
uint64 CTestKernalProfiler::NumCountedCycles(void)
{
	return mulliCountedCycles;
}

