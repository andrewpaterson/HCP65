#include "BaseLib/FileUtil.h"
#include "BaseLib/ThreadRole.h"
#include "ThreadLib/WorkerThreadJobs.h"
#include "CppCompiler65Lib/CPPTargetW65C816.h"
#include "HCP65ProgramBuild.h"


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
		gcHCP65ProgramJobs.Init();
		gbHCP65ProgramJobs = true;
	}
	pcBuilder->SetTarget(&gcHCP65ProgramTarget);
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

