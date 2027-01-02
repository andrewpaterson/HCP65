#include "BaseLib/DiskFile.h"
#include "BaseLib/FileUtil.h"
#include "BaseLib/TextFile.h"
#include "TestLib/Assert.h"
#include "Assembler65Lib/Asm65Library.h"
#include "Assembler65Lib/Asm65Linker.h"
#include "TestAsm65C64Context.h"


#define OBJECT_PARTS_NUM_LIBRARY		3


//A program of one object that uses the first of its library's objects, which uses the second; nothing uses the third.
struct SObjectPartsTest
{
	CAsm65Object	cProgram;
	CAsm65Library	cLibrary;
};


static const char*	gszObjectPartsProgram =
	"	.section text, keep\n"
	"	.global Start\n"
	"Start:\n"
	"	cpy A, 3\n"
	"	jsr Twice\n"
	"	stp\n"
	"	.section data\n"
	"	.long Start\n";


static const char*	gaszObjectPartsLibrary[OBJECT_PARTS_NUM_LIBRARY] =
{
	"	.global Twice\n"
	"Twice:\n"
	"	jsr Helper\n"
	"	add A, A\n"
	"	ret\n",
	"	.global Helper\n"
	"	.weak Hook\n"
	"Helper:\n"
	"Local:\n"
	"	bras z, Hook\n"
	"	cpy B, [Table]\n"
	"	ret\n"
	"	.section text.Hook, comdat Hooks\n"
	"Hook:\n"
	"	ret\n"
	"	.section rodata\n"
	"Table:\n"
	"	.byte 1, 2, 3, 4\n",
	"	.global Unused\n"
	"Unused:\n"
	"	jsr Nowhere\n"
	"	ret\n"
};


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static void ObjectPartsBegin(SObjectPartsTest* psTest, bool bInFiles)
{
	size	ui;
	char	szName[2];

	TestAsm65ObjectsInFiles(bInFiles);
	psTest->cProgram.Init("program");
	TestAsm65AssembleObject(&psTest->cProgram, gszObjectPartsProgram);
	psTest->cLibrary.Init("library");
	szName[1] = '\0';
	for (ui = 0; ui < OBJECT_PARTS_NUM_LIBRARY; ui++)
	{
		szName[0] = (char)('a' + ui);
		TestAsm65AssembleObject(psTest->cLibrary.AddObject(szName), gaszObjectPartsLibrary[ui]);
	}
	TestAsm65ObjectsInFiles(false);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static void ObjectPartsEnd(SObjectPartsTest* psTest)
{
	psTest->cLibrary.Kill();
	psTest->cProgram.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static bool ObjectPartsLink(SObjectPartsTest* psTest, CAsm65Linker* pcLinker, bool bRemoveUnused)
{
	pcLinker->Init();
	pcLinker->SetRemoveUnused(bRemoveUnused);
	pcLinker->AddObject(&psTest->cProgram);
	pcLinker->AddLibrary(&psTest->cLibrary);
	return pcLinker->Link();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static void AssertSameOutput(CAsm65Output* pcExpected, CAsm65Output* pcActual)
{
	SAsm65Segment*	psExpected;
	SAsm65Segment*	psActual;
	size			ui;

	AssertSize(pcExpected->NumSegments(), pcActual->NumSegments());
	for (ui = 0; ui < pcExpected->NumSegments(); ui++)
	{
		psExpected = pcExpected->GetSegment(ui);
		psActual = pcActual->GetSegment(ui);
		AssertInt(psExpected->uiAddress, psActual->uiAddress);
		AssertSize(psExpected->cBytes.NumElements(), psActual->cBytes.NumElements());
		AssertMemory(psExpected->cBytes.GetData(), psActual->cBytes.GetData(), psExpected->cBytes.NumElements());
	}
}


//////////////////////////////////////////////////////////////////////////
//
// An object in a file has hashes of the names it defines for others, and each
// part when it is asked for, as the object written had it, until it is
// dropped.  Its name is the one it was given, not the file's.
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65ObjectPartsRead(void)
{
	CAsm65Object		cObject;
	CAsm65Object		cInFile;
	CAsm65NameHashes	cNames;
	CFileUtil			cFileUtil;
	CChars				szExpected;
	CChars				szDump;
	uint64				uiHash;
	int					i;

	cObject.Init("written");
	AssertTrue(TestAsm65AssembleObject(&cObject, gaszObjectPartsLibrary[1]));
	cFileUtil.MakeDir("Output");
	cFileUtil.Delete("Output" _FS_ "Parts.o65");
	AssertTrue(cObject.Write(DiskFile("Output" _FS_ "Parts.o65")));
	szExpected.Init();
	cObject.Dump(&szExpected);

	cInFile.Init("used");
	AssertTrue(cInFile.UseFile("Output" _FS_ "Parts.o65"));
	AssertString("used", cInFile.GetName());
	AssertSize(0, cInFile.NumSections());
	AssertSize(0, cInFile.NumSymbols());

	AssertTrue(cInFile.DefinesSymbol("Helper"));
	AssertTrue(cInFile.DefinesSymbol("Hook"));
	AssertFalse(cInFile.DefinesSymbol("Local"));
	AssertFalse(cInFile.DefinesSymbol("Twice"));
	cNames.Init();
	uiHash = Asm65NameHash("Local");
	cNames.Add(&uiHash);
	AssertFalse(cInFile.MayDefine(&cNames));
	AssertTrue(cObject.MayDefine(&cNames));
	uiHash = Asm65NameHash("Helper");
	cNames.Add(&uiHash);
	AssertTrue(cInFile.MayDefine(&cNames));
	cNames.Kill();

	//Twice: what was dropped is read again.
	for (i = 0; i < 2; i++)
	{
		AssertTrue(cInFile.ReadPart(AOP65_Relocations));
		AssertSize(cObject.NumSections(), cInFile.NumSections());
		AssertSize(cObject.NumSymbols(), cInFile.NumSymbols());
		AssertSize(cObject.NumRelocations(), cInFile.NumRelocations());
		AssertSize(0, cInFile.GetSection(0)->cBytes.NumElements());
		AssertSize(cObject.NumSectionBytes(0), cInFile.NumSectionBytes(0));
		AssertTrue(cInFile.ReadPart(AOP65_Bytes));
		AssertTrue(cInFile.ReadPart(AOP65_Debug));
		szDump.Init();
		cInFile.Dump(&szDump);
		AssertString(szExpected.Text(), szDump.Text());
		szDump.Kill();

		cInFile.DropPart(AOP65_Bytes);
		AssertSize(0, cInFile.GetSection(0)->cBytes.NumElements());
		cInFile.DropPart(AOP65_Names);
		AssertSize(0, cInFile.NumSections());
		AssertSize(0, cInFile.NumSymbols());
		AssertSize(0, cInFile.NumRelocations());
	}

	//One in memory has every part, and keeps it.
	AssertTrue(cObject.ReadPart(AOP65_Bytes));
	cObject.DropPart(AOP65_Names);
	szDump.Init();
	cObject.Dump(&szDump);
	AssertString(szExpected.Text(), szDump.Text());
	szDump.Kill();

	cInFile.Kill();
	szExpected.Kill();
	cObject.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The same objects in memory and in files link the same, twice: the program,
// its map and its lines.  A library object nothing uses isn't read, and the
// others are let go again.
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65ObjectPartsLink(void)
{
	SObjectPartsTest	sMemory;
	SObjectPartsTest	sFiles;
	CAsm65Linker		cMemory;
	CAsm65Linker		cFiles;
	CFileUtil			cFileUtil;
	int64				iValue;
	int					i;

	ObjectPartsBegin(&sMemory, false);
	ObjectPartsBegin(&sFiles, true);
	for (i = 0; i < 4; i++)
	{
		AssertTrue(ObjectPartsLink(&sMemory, &cMemory, (i % 2) == 0));
		AssertTrue(ObjectPartsLink(&sFiles, &cFiles, (i % 2) == 0));
		AssertString("", cFiles.GetErrors());
		AssertString(cMemory.GetMap(), cFiles.GetMap());
		AssertTrue(cFiles.GetSymbol("Helper", &iValue));
		AssertFalse(cFiles.GetSymbol("Unused", &iValue));
		AssertSameOutput(cMemory.GetOutput(), cFiles.GetOutput());
		AssertSize(0, sFiles.cProgram.NumSections());
		AssertSize(0, sFiles.cLibrary.GetObject(0)->NumSections());
		AssertSize(0, sFiles.cLibrary.GetObject(2)->NumSymbols());
		cFiles.Kill();
		cMemory.Kill();
	}

	//The one nothing uses isn't opened: its file can go.
	cFileUtil.Delete("Output" _FS_ "Objects" _FS_ "3.o65");
	AssertTrue(ObjectPartsLink(&sFiles, &cFiles, true));
	cFiles.Kill();
	ObjectPartsEnd(&sFiles);
	ObjectPartsEnd(&sMemory);
}


//////////////////////////////////////////////////////////////////////////
//
// A file that isn't the one the object was given, is gone, or is no object:
// nothing of it is used, and the link says which object it was instead of
// what it would have defined.
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65ObjectPartsErrors(void)
{
	SObjectPartsTest	sTest;
	CAsm65Linker		cLinker;
	CAsm65Object		cObject;
	CFileUtil			cFileUtil;
	CTextFile			cFile;

	ObjectPartsBegin(&sTest, true);
	cFile.Init("changed");
	AssertTrue(cFile.Write("Output" _FS_ "Objects" _FS_ "2.o65"));
	cFile.Kill();
	AssertFalse(ObjectPartsLink(&sTest, &cLinker, true));
	AssertString("b: The object's file can't be read, or has changed since it was made\n", cLinker.GetErrors());
	cLinker.Kill();

	AssertTrue(cFileUtil.Delete("Output" _FS_ "Objects" _FS_ "0.o65"));
	AssertFalse(ObjectPartsLink(&sTest, &cLinker, false));
	AssertString("program: The object's file can't be read, or has changed since it was made\n", cLinker.GetErrors());
	cLinker.Kill();
	ObjectPartsEnd(&sTest);

	cObject.Init("object");
	AssertFalse(cObject.UseFile("Output" _FS_ "Objects" _FS_ "0.o65"));
	AssertFalse(cObject.UseFile("Output" _FS_ "Objects" _FS_ "2.o65"));

	//It is empty then, and in memory.
	AssertString("object", cObject.GetName());
	AssertTrue(TestAsm65AssembleObject(&cObject, gszObjectPartsProgram));
	AssertTrue(cObject.ReadPart(AOP65_Bytes));
	AssertTrue(cObject.DefinesSymbol("Start"));
	cObject.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65ObjectParts(void)
{
	BeginTests();

	TestAsm65ObjectPartsRead();
	TestAsm65ObjectPartsLink();
	TestAsm65ObjectPartsErrors();

	TestStatistics();
}
