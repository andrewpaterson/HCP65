#include "BaseLib/FileUtil.h"
#include "BaseLib/TextFile.h"
#include "BaseLib/ThreadRole.h"
#include "BaseLib/NativeThread.h"
#include "ThreadLib/WorkerThreadJobs.h"
#include "CppCompiler65Lib/CPPTargetW65C816.h"
#include "HCP65ProgramBuild.h"


//At most this many threads compile units at once in a 32-bit build.  With one for each hardware thread (24) a whole
//run's builds reached 3.0 GB of a 32-bit process's address space, so broken up that no 5 MB was left, and a compile
//crashed for want of memory.
#define HCP65_PROGRAM_THREADS_32	4


//The HCP65's processor: a target has no state, so every program built here shares it.
static CCPPTargetW65C816	gcHCP65ProgramTarget;

//The threads every program built here compiles its units on, as hcp65build's do (made by the first build, ended by
//HCP65KillProgramJobs).
THREAD_NAME(TestBuildUnits);
THREAD_ROLE(TestBuildUnits);
static CWorkerThreadJobs	gcHCP65ProgramJobs;
static bool					gbHCP65ProgramJobs;


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void HCP65KillProgramJobs(void)
{
	if (gbHCP65ProgramJobs)
	{
		gcHCP65ProgramJobs.Kill();
		gbHCP65ProgramJobs = false;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The Visual Studio project of the library szLibrary, linked as a
// library: the common library's (szCommon\szLibrary\szLibrary.vcxproj),
// or else, if there isn't one, the HCP65 library's (in pszHCP65).
//
//////////////////////////////////////////////////////////////////////////
static bool HCP65AddLibrary(CCPP65Builder* pcBuilder, CChars* pszCommon, CChars* pszHCP65, const char* szLibrary)
{
	CFileUtil	cFileUtil;
	CChars		szPath;
	bool		bResult;

	szPath.Init(*pszCommon);
	cFileUtil.AppendToPath(&szPath, szLibrary);
	cFileUtil.AppendToPath(&szPath, szLibrary);
	szPath.Append(".vcxproj");
	if (!cFileUtil.Exists(szPath.Text()))
	{
		szPath.Set(*pszHCP65);
		cFileUtil.AppendToPath(&szPath, szLibrary);
		cFileUtil.AppendToPath(&szPath, szLibrary);
		szPath.Append(".vcxproj");
	}
	bResult = pcBuilder->AddVisualStudioProject(szLibrary, szPath.Text(), true);
	szPath.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The project defines CPP65_THREADS_NAME (among its PreprocessorDefinitions,
// with or without a value): a program with threads, as hcp65build has it,
// whose libraries get the define too (the user's ruling).
//
//////////////////////////////////////////////////////////////////////////
static bool HCP65ProjectHasThreads(const char* szProjectFile)
{
	CTextFile	cFile;
	CChars		szDefines;
	CArrayChars	aszDefines;
	const char*	szStart;
	const char*	szEnd;
	size		i;
	bool		bThreads;

	bThreads = false;
	cFile.Init();
	if (cFile.Read(szProjectFile))
	{
		szStart = strstr(cFile.mcText.Text(), "<PreprocessorDefinitions>");
		szEnd = szStart ? strstr(szStart, "</PreprocessorDefinitions>") : NULL;
		if (szEnd)
		{
			szStart += strlen("<PreprocessorDefinitions>");
			szDefines.Init(szStart, 0, (int)(szEnd - szStart));
			aszDefines.Init();
			szDefines.Split(&aszDefines, ';');
			for (i = 0; i < aszDefines.NumElements(); i++)
			{
				if ((StringCompare(aszDefines.GetText(i), CPP65_THREADS_NAME) == 0) || (strncmp(aszDefines.GetText(i), CPP65_THREADS_NAME "=", strlen(CPP65_THREADS_NAME) + 1) == 0))
				{
					bThreads = true;
				}
			}
			aszDefines.Kill();
			szDefines.Kill();
		}
	}
	cFile.Kill();
	return bThreads;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool HCP65AddProgram(CCPP65Builder* pcBuilder, const char* szCommonLibraries, const char* szHCP65Libraries, const char* szProjectFile, const char* szIncludeDirectory, const char** aszLibraries)
{
	CFileUtil	cFileUtil;
	CChars		szCommon;
	CChars		szLibc65;
	CChars		szProject;
	CChars		szName;
	CChars		szDirectory;
	bool		bResult;
	size		i;
	int			iThreads;

	szCommon.Init(szCommonLibraries);
	cFileUtil.FullPath(&szCommon);
	szLibc65.Init(szHCP65Libraries);
	cFileUtil.FullPath(&szLibc65);
	cFileUtil.AppendToPath(&szLibc65, "Libc65");
	szProject.Init(szProjectFile);
	cFileUtil.FullPath(&szProject);
	szName.Init();
	szDirectory.Init();
	cFileUtil.SplitPath(szProject.Text(), &szName, &szDirectory);
	cFileUtil.RemoveExtension(&szName);

	if (!gbHCP65ProgramJobs)
	{
		iThreads = NumHardwareThreads();
		if ((sizeof(void*) < 8) && (iThreads > HCP65_PROGRAM_THREADS_32))
		{
			iThreads = HCP65_PROGRAM_THREADS_32;
		}
		gcHCP65ProgramJobs.Init(iThreads);
		gbHCP65ProgramJobs = true;
	}
	pcBuilder->SetTarget(&gcHCP65ProgramTarget);
	pcBuilder->SetThreads(HCP65ProjectHasThreads(szProject.Text()));
	pcBuilder->SetProjectPlatform("HCP65C816");		//Its items left out of the host builds (TestStandardLibHCP65's User
													//units) stay in.
	pcBuilder->SetJobs(&gcHCP65ProgramJobs);
	pcBuilder->SetHeaderCache(true);
	pcBuilder->SetRemoveUnused(true);
	pcBuilder->SetLineTable(true);
	pcBuilder->AddIncludeDirectory(szLibc65.Text(), false, true);
	pcBuilder->AddIncludeDirectory(szDirectory.Text(), true, false);
	if (szIncludeDirectory)
	{
		szDirectory.Set(szIncludeDirectory);
		cFileUtil.FullPath(&szDirectory);
		pcBuilder->AddIncludeDirectory(szDirectory.Text(), false, false);
	}
	pcBuilder->AddIncludeDirectory(szCommon.Text(), true, false);
	szDirectory.Set(szHCP65Libraries);
	cFileUtil.FullPath(&szDirectory);
	cFileUtil.RemoveLastFromPath(&szDirectory);
	pcBuilder->AddIncludeDirectory(szDirectory.Text(), true, false);		//HCP65's: "User/...", "Coprocessor/...".
	szDirectory.Set(szHCP65Libraries);
	cFileUtil.FullPath(&szDirectory);
	pcBuilder->AddIncludeDirectory(szDirectory.Text(), true, false);

	bResult = pcBuilder->AddVisualStudioProject(szName.Text(), szProject.Text(), false);
	bResult &= HCP65AddLibrary(pcBuilder, &szCommon, &szDirectory, "BaseLib");
	for (i = 0; aszLibraries && aszLibraries[i]; i++)
	{
		bResult &= HCP65AddLibrary(pcBuilder, &szCommon, &szDirectory, aszLibraries[i]);
	}
	pcBuilder->AddLibc65(szLibc65.Text());

	szDirectory.Kill();
	szName.Kill();
	szProject.Kill();
	szLibc65.Kill();
	szCommon.Kill();
	return bResult;
}

