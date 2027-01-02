#include <string.h>
#include <stdlib.h>
#include "BaseLib/PointerFunctions.h"
#include "BaseLib/ConstructorCall.h"
#include "BaseLib/TextFile.h"
#include "BaseLib/DiskFile.h"
#include "BaseLib/FileUtil.h"
#include "TestLib/Assert.h"
#include "Assembler65Lib/Asm65BaseAssembler.h"
#include "Assembler65Lib/Asm65C64Assembler.h"
#include "Assembler65Lib/Asm65Linker.h"
#include "Assembler65Lib/Asm65Object.h"
#include "TestAsm65C64Context.h"


static bool		gbTestAsm65InFiles = false;
static uint32	guiTestAsm65Files = 0;


//////////////////////////////////////////////////////////////////////////
//
// Prints the errors when assembling fails.
//
//////////////////////////////////////////////////////////////////////////
bool TestAsm65Assemble(CAsm65C64Assembler* pcAssembler, const char* szSource)
{
	bool	bResult;

	pcAssembler->Init();
	bResult = pcAssembler->Assemble(szSource);
	AssertString("", pcAssembler->GetErrors());
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Assembles into an initialised object and asserts there are no errors.  The
// object is put in a file if TestAsm65ObjectsInFiles said so.
//
//////////////////////////////////////////////////////////////////////////
bool TestAsm65AssembleObject(CAsm65Object* pcObject, const char* szSource)
{
	CAsm65C64Assembler	cAssembler;
	bool			bResult;

	cAssembler.Init();
	bResult = cAssembler.AssembleObject(szSource, pcObject);
	AssertString("", cAssembler.GetErrors());
	cAssembler.Kill();
	TestAsm65ObjectInFile(pcObject);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65ObjectsInFiles(bool bInFiles)
{
	gbTestAsm65InFiles = bInFiles;
	guiTestAsm65Files = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// A file of its own, which stays until the next run.
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65ObjectInFile(CAsm65Object* pcObject)
{
	CFileUtil	cFileUtil;
	CChars		szFile;

	if (!gbTestAsm65InFiles)
	{
		return;
	}
	cFileUtil.MakeDir("Output");
	cFileUtil.MakeDir("Output" _FS_ "Objects");
	szFile.Init("Output" _FS_ "Objects" _FS_);
	szFile.Append(guiTestAsm65Files)->Append(".o65");
	guiTestAsm65Files++;
	cFileUtil.Delete(szFile.Text());
	AssertTrue(pcObject->Write(DiskFile(szFile.Text())));
	AssertTrue(pcObject->UseFile(szFile.Text()));
	AssertSize(0, pcObject->NumSections());
	szFile.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// All of the object in memory, wherever it is.
//
//////////////////////////////////////////////////////////////////////////
bool TestAsm65ReadWhole(CAsm65Object* pcObject)
{
	return pcObject->ReadPart(AOP65_Relocations) && pcObject->ReadPart(AOP65_Bytes) && pcObject->ReadPart(AOP65_Debug);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint16 TestAsm65Word(CAsm65C64Assembler* pcAssembler, uint32 uiAddress)
{
	return pcAssembler->GetOutput()->GetWord(uiAddress);
}


//////////////////////////////////////////////////////////////////////////
//
// Appends the assembly source in Input/szFilename to pszSource.
//
//////////////////////////////////////////////////////////////////////////
bool TestAsm65ReadSource(CChars* pszSource, const char* szFilename)
{
	CTextFile	cFile;
	CChars		szPath;
	bool		bResult;

	szPath.Init("Input" _FS_);
	szPath.Append(szFilename);
	cFile.Init();
	bResult = cFile.Read(szPath.Text());
	AssertTrue(bResult);
	if (bResult)
	{
		cFile.PassifyNewlines();
		pszSource->Append(cFile.Text());
	}
	cFile.Kill();
	szPath.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Assembles the source, loads it and runs reset.
//
//////////////////////////////////////////////////////////////////////////
bool TestAsm65Begin(STestAsm65Run* psRun, const char* szSource, uint32 uiResetAddress)
{
	CAsm65C64Assembler	cAssembler;
	bool			bResult;

	bResult = TestAsm65Assemble(&cAssembler, szSource);
	TestAsm65BeginOutput(psRun, cAssembler.GetOutput(), uiResetAddress);
	cAssembler.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Loads assembled or linked bytes and runs reset.
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65BeginOutput(STestAsm65Run* psRun, CAsm65Output* pcOutput, uint32 uiResetAddress)
{
	psRun->pcContext = NewMalloc<CAsm65Memory>();
	psRun->pcContext->Init();
	psRun->uiInstructions = 0;
	psRun->pcContext->LoadProgram(pcOutput, uiResetAddress);

	psRun->pcContext->InitFast65C64(&psRun->cMPU);
	psRun->cMPU.Reset();
}


//////////////////////////////////////////////////////////////////////////
//
// Assembles an absolute program (one .org) as an object instead, links it with its
// text at uiTextAddress and runs reset at the start of the text.
//
//////////////////////////////////////////////////////////////////////////
bool TestAsm65BeginLinked(STestAsm65Run* psRun, const char* szSource, uint32 uiTextAddress)
{
	CAsm65Object	cObject;
	CAsm65Linker	cLinker;
	CChars			szObjectSource;
	size			uiOrigin;
	size			uiEnd;
	bool			bResult;

	szObjectSource.Init(szSource);
	uiOrigin = szObjectSource.Find(0, ".org");
	AssertTrue(uiOrigin < szObjectSource.Length());
	uiEnd = szObjectSource.Find(uiOrigin, '\n');
	szObjectSource.Kill();

	szObjectSource.Init();
	szObjectSource.AppendSubString(szSource, 0, uiOrigin);
	szObjectSource.Append(".section text");
	szObjectSource.Append(&szSource[uiEnd]);

	cObject.Init("program");
	bResult = TestAsm65AssembleObject(&cObject, szObjectSource.Text());
	szObjectSource.Kill();

	cLinker.Init();
	cLinker.SetAddress(ASK65_Text, uiTextAddress);
	cLinker.AddObject(&cObject);
	bResult &= cLinker.Link();
	AssertString("", cLinker.GetErrors());
	TestAsm65BeginOutput(psRun, cLinker.GetOutput(), uiTextAddress);
	cLinker.Kill();
	cObject.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Assembles the source in Input/szFilename and resets the processor to run it.
//
//////////////////////////////////////////////////////////////////////////
bool TestAsm65BeginFile(STestAsm65Run* psRun, const char* szFilename, uint32 uiResetAddress)
{
	CChars	szSource;
	bool	bResult;

	szSource.Init();
	bResult = TestAsm65ReadSource(&szSource, szFilename);
	bResult &= TestAsm65Begin(psRun, szSource.Text(), uiResetAddress);
	szSource.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs until the processor stops.  Returns the number of instructions.
//
//////////////////////////////////////////////////////////////////////////
size TestAsm65Run(STestAsm65Run* psRun, size uiMaxInstructions)
{
	size	i;

	i = psRun->cMPU.Run(uiMaxInstructions);
	psRun->uiInstructions += i;
	return i;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CFast65C64* TestAsm65MPU(STestAsm65Run* psRun)
{
	return &psRun->cMPU;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65End(STestAsm65Run* psRun)
{
	AssertSize(0, psRun->pcContext->NumBadAccesses());
	psRun->cMPU.Kill();
	SafeKill(psRun->pcContext);
}
