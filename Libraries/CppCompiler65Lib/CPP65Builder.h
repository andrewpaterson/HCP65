/** ---------------- COPYRIGHT NOTICE, DISCLAIMER, and LICENSE ------------- **

Copyright (c) 2026 Andrew Paterson

This file is part of The Codaphela Project: Codaphela CppCompilerLib

Codaphela CppCompilerLib is free software: you can redistribute it and/or modify
it under the terms of the GNU Lesser General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Codaphela CppCompilerLib is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Lesser General Public License for more details.

You should have received a copy of the GNU Lesser General Public License
along with Codaphela CppCompilerLib.  If not, see <http://www.gnu.org/licenses/>.

** ------------------------------------------------------------------------ **/
#ifndef __C_P_P_65_BUILDER_H__
#define __C_P_P_65_BUILDER_H__
#include "BaseLib/Chars.h"
#include "Assembler65Lib/Asm65Object.h"
#include "Assembler65Lib/Asm65Linker.h"
#include "Assembler65Lib/Asm65Image.h"
#include "CppCompilerLib/Project.h"
#include "CppCompilerLib/CPPTarget.h"
#include "CppCompilerLib/CPPCompileStatistics.h"
#include "CppCompilerLib/CPPBuild.h"
#include "CppCompilerLib/CPPProgramLinker.h"
#include "CppCompilerLib/CPPUnitSchedule.h"


class CAsm65Output;
class CAsmLineTable;
class CAsmDebugInfo;
class CAsm65Linker;
class CAsmProfile;


#define CPP65_COPROCESSOR_DEFINE	"__HCP65_COPROCESSOR__=1"	//Every unit of a coprocessor program has it (SetCoprocessor).
#define CPP65_THREADS_NAME			"__HCP65_THREADS__"			//A program with threads defines it in its own project (SetThreads).
#define CPP65_THREADS_DEFINE		"__HCP65_THREADS__=1"		//Every unit of a program with threads has it, its libraries' too.
#define CPP65_LIBC65_KERNAL_UNIT	"stdlibW65C816.asm"			//Libc65's calls to the HCP65 kernal, which a coprocessor program hasn't.


//Builds a program for a target (SetTarget, before anything is added; there is no default: CCPPTarget65C64, or
//CCPPTargetW65C816, whose sections are kept inside 64KB banks and only the vectors and their stubs are in bank 0).
//Each part is an object: the start up, C++ sources given as text, assembly, and the
//translation units of a project.  They are linked in the order they were added (the project's units last, when
//Link compiles them) with the text at CPP65_PROGRAM_ADDRESS (unless SetTextAddress), ending below CPP65_HEAP_ADDRESS.  A project library
//can instead be linked as a library, so only the units something uses are linked.  A label no object
//defines is stubbed with stp (unless SetStubMissing(false)), so a call to it stops the program; NumMissing and
//GetMissing list them.  Functions, globals and string literals nothing uses are left out (unless
//SetRemoveUnused(false)): the start up and the init and fini entries of used globals are what is kept.  With
//SetLazy the functions are loaded from a drive when they are first called (only the start up and the runtime
//routines are resident); GetLazyImage is what to write to the drive.  Compile then LinkWith links the compiled
//objects again and again, each time with another source (a main, for example), so a large project can be run as
//several programs that each fit.  On the W65C816 small functions are inlined across the project's units (CIRImports):
//a unit compiled before one whose function it calls is compiled again at the end.  With SetJobs several units are
//preprocessed and compiled at once; what is built is the same as compiling them one at a time.  The builder is the
//front over four parts, keeping the project, the errors, the warnings and the counts: what is built and how
//(CCPPBuild, GetBuild), the project's units compiled (CCPPUnitSchedule, each unit by a CCPPUnitCompiler) and the
//objects linked (CCPPProgramLinker).
//Design page: Docs/compiler/design/self-hosting.md
class CCPP65Builder
{
protected:
	CCPPUnitSchedule				mcSchedule;			//What compiles the project's units.
	CCPPProgramLinker				mcProgram;			//The objects and how they are linked.
	CCPPBuild						mcBuild;			//What is built and how: the target, options, include directories, listings.
	CProject						mcProject;
	size							muiUnits;
	bool							mbCompiled;
	CChars							mszErrors;
	CChars							mszWarnings;		//The generator's warnings for every unit compiled; they don't fail a build.
	CArrayChars						maszOutsideProjects;	//A project with a source outside its directory, and that
	CArrayChars						maszOutsideLibraries;	//source's library (AddVisualStudioProject), each pair at an index.
	bool							mbRuntime;			//The target's runtime units have been added (AddRuntime).
	bool							mbCoprocessor;		//A coprocessor program (SetCoprocessor).
	bool							mbThreads;			//A program with threads (SetThreads).
	CChars							mszMachineDefine;	//What every unit is compiled with for the machine the program runs on (SetMachineDefine).
	bool							mbLibraryAdded;		//AddUnit has made a library, with its defines.
	const char*						mszProjectPlatform;	//The platform a Visual Studio project is read for (SetProjectPlatform).
	CPPHeaderCache					mcHeaderCache;			//Headers' preprocessed output (SetHeaderCache).
	CCPPCompileStatistics			mcStatistics;			//The units' counts and times, and the builder's own (linking).

public:
	void					Init(void);
	void					Kill(void);
	void					SetTarget(CCPPTarget* pcTarget);
	void					SetFrameProfile(CAsmProfile* pcProfile);
	void					SetListingDirectory(const char* szDirectory);
	void					DeleteListings(void);
	void					SetLayoutsFile(const char* szFile);
	bool					SetSpillDirectory(const char* szDirectory, lsize uiCacheSize);
	void					SetUnitsDirectory(const char* szDirectory, const char* szMadeWith, bool bRead = true);
	void					SetLibraryDirectory(const char* szLibrary, const char* szDirectory);
	void					SetLazyHeaders(bool bLazyHeaders);
	void					SetJobs(CJobs* pcJobs);
	void					SetUnitReports(bool bUnitReports);
	void					SetTimes(bool bTimes);
	CCPPCompileStatistics*	GetStatistics(void);
	CCPPCompileOptions*		GetOptions(void);
	void					SetUnoptimised(const char* szLibrary);
	void					SetLibraryOptions(const char* szLibrary, CCPPCompileOptions* pcOptions);
	void					TakeUnitReports(CArrayCPP65UnitReports* pasDest);
	static void				KillUnitReports(CArrayCPP65UnitReports* pasReports);
	size					NumLazySkipped(void) const;
	size					NumLazyLoaded(void) const;
	size					NumLazyRead(void) const;
	size					NumCompiledAgain(void) const;
	bool					ReusesUnits(void);
	//noinspection UnusedLibraryFunction: TestCppCompiler65Lib asks.
	size					NumCompiles(void) const;
	size					NumReused(void) const;
	void					SetHeaderCache(bool bHeaderCache);
	void					SetProjectPlatform(const char* szPlatform);
	const CPPHeaderCache*	GetHeaderCache(void) const;
	size					NumImportsMissed(void) const;
	size					NumImportsStale(void) const;
	size					NumImportsParked(void) const;
	void					SetForceImportsMissed(bool bForce);
	void					SetLineTable(bool bLineTable);
	void					SetCheckUnits(bool bCheckUnits);
	void					SetNoFloats(bool bNoFloats);
	void					SetMathTables(bool bMathTables);
	void					SetCoprocessor(bool bCoprocessor);
	void					SetThreads(bool bThreads);
	void					SetMachineDefine(const char* szDefine);
	CAsmLineTable*			GetLineTable(void);
	CAsmDebugInfo*			GetDebugInfo(void);

	bool					AddIncludeDirectory(const char* szDirectory, bool bIncludeSubDirectories, bool bSystem);
	void					AddUnit(const char* szLibrary, const char* szDirectory, const char* szFile, bool bLinkAsLibrary = false);
	void					AddMathTables(const char* szLibc65Directory);
	void					AddRuntime(const char* szLibc65Directory);
	void					AddLibc65(const char* szLibc65Directory);
	bool					AddVisualStudioProject(const char* szLibrary, const char* szProjectFile, bool bLinkAsLibrary, const char* szExcluded = NULL);
	void					AddProjectSources(const char* szLibrary, const char* szDirectory, CArrayChars* paszSources, bool bLinkAsLibrary);
	bool					AddDefine(const char* szLibrary, const char* szDefine);
	void					SetStubMissing(bool bStubMissing);
	void					SetRemoveUnused(bool bRemoveUnused);
	void					SetLazy(uint32 uiSectorSize, uint32 uiFirstSector);
	void					SetLimit(uint32 uiLimit);
	void					SetTextAddress(uint32 uiTextAddress);
	void					SetLate(uint32 uiStart, uint32 uiEnd);
	void					AddLateEntry(const char* szName);
	void					SetSeldom(void);
	void					AddSeldomEntry(const char* szName);
	void					AddSeldomForbidden(const char* szName);
	void					SetImage(CAsm65Image* pcImage);

	bool					AddStartUp(void);
	bool					AddSource(const char* szName, const char* szSource);
	bool					AddAssembly(const char* szName, const char* szAssembly);
	bool					Link(void);
	bool					Compile(void);
	bool					LinkWith(const char* szName, const char* szSource);

	CAsm65Output*			GetOutput(void);
	CAsm65Linker*			GetLinker(void);
	const char*				GetErrors(void) const;
	const char*				GetWarnings(void) const;
	const char*				GetMap(void);
	size					NumMissing(void);
	char*					GetMissing(size uiIndex);
	size					NumUnitObjects(void) const;
	CAsm65Object*			GetUnitObject(size uiIndex);
	void					GetMissingNames(CChars* pszDest);
	size					NumUnits(void);
	size					NumUnitsToCompile(void) const;
	size					NumUnitsFinished(void);
	void					Cancel(void);
	bool					IsCancelled(void);
	bool					GetSymbol(const char* szName, int64* plliValue);
	CArrayUint8*			GetLazyImage(void);

	CCPPBuild*				GetBuild(void);

protected:
	void					AddAssemblyUnit(const char* szLibrary, const char* szDirectory, const char* szSource, bool bLinkAsLibrary);
	bool					HasTarget(void);
	bool					GenerateSource(CChars* pszAssembly, const char* szName, const char* szSource);
};


#endif // __C_P_P_65_BUILDER_H__

