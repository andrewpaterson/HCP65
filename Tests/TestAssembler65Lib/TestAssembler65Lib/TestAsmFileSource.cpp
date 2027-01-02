#include <string.h>
#include "BaseLib/FileUtil.h"
#include "BaseLib/TextFile.h"
#include "AssemblerLib/AsmFileSource.h"
#include "TestLib/Assert.h"
#include "Assembler65Lib/Asm65C64Assembler.h"
#include "Assembler65Lib/Asm65Object.h"


#define FILE_SOURCE_FILE	"Output" _FS_ "FileSource.asm"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static void FileSourceWrite(const char* szFileName, const char* szText)
{
	CTextFile	cFile;
	CFileUtil	cFileUtil;

	cFileUtil.TouchDir("Output");
	cFile.Init(szText);
	AssertTrue(cFile.Write(szFileName));
	cFile.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A line of a source, up to its line feed.
//
//////////////////////////////////////////////////////////////////////////
static void FileSourceLine(CChars* pszDest, const char* szLine)
{
	const char*	szEnd;

	pszDest->Init();
	if (szLine)
	{
		szEnd = strchr(szLine, '\n');
		pszDest->AppendSubString(szLine, szEnd ? szEnd + 1 : szLine + strlen(szLine));
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The lines a file of szText gives are those the text gives with its line ends
// made line feeds, each time it is read.
//
//////////////////////////////////////////////////////////////////////////
static void FileSourceAssertSame(const char* szText)
{
	CAsmFileSource	cFile;
	CAsmTextSource	cText;
	CChars			szPassive;
	CChars			szFileLine;
	CChars			szTextLine;
	const char*		szFromFile;
	const char*		szFromText;
	int				i;

	FileSourceWrite(FILE_SOURCE_FILE, szText);
	szPassive.Init(szText);
	szPassive.PassifyNewlines();
	AssertTrue(cFile.Init(FILE_SOURCE_FILE));
	cText.Init(szPassive.Text());
	for (i = 0; i < 2; i++)
	{
		do
		{
			szFromFile = cFile.NextLine();
			szFromText = cText.NextLine();
			AssertBool(szFromText != NULL, szFromFile != NULL);
			FileSourceLine(&szFileLine, szFromFile);
			FileSourceLine(&szTextLine, szFromText);
			AssertString(szTextLine.Text(), szFileLine.Text());
			szTextLine.Kill();
			szFileLine.Kill();
		}
		while (szFromText && szFromFile);
		AssertNull((void*)cFile.NextLine());
		AssertTrue(cFile.IsWhole());
		cFile.Rewind();
		cText.Rewind();
	}
	cText.Kill();
	cFile.Kill();
	szPassive.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Every line end there is, alone and at the end of the file, and each of them
// where a block read from the file ends; lines longer than a block.
//
//////////////////////////////////////////////////////////////////////////
void TestAsmFileSourceLines(void)
{
	static const char*	aszTexts[] =
	{
		"", "\n", "nop", "nop\n", "nop\n\n\tret", "a\r\nb\r\n", "a\rb\r", "a\r\rb", "\r\r\nb", "a\r\r\r\n\r\r", "\r", "\r\n\r", NULL
	};
	static const char*	aszEnds[] = { "\n", "\r\n", "\r", "\r\r\n", "\r\r", NULL };
	CChars				szText;
	size				uiLength;
	int					i;

	for (i = 0; aszTexts[i]; i++)
	{
		FileSourceAssertSame(aszTexts[i]);
	}
	for (i = 0; aszEnds[i]; i++)
	{
		for (uiLength = ASM_FILE_SOURCE_BLOCK - 4; uiLength <= ASM_FILE_SOURCE_BLOCK + 1; uiLength++)
		{
			//The end is at the block's, in a line as long as it and after a short one.
			szText.Init();
			szText.Append('x', uiLength);
			szText.Append(aszEnds[i])->Append("second")->Append(aszEnds[i]);
			FileSourceAssertSame(szText.Text());
			szText.Insert(5, aszEnds[i]);
			FileSourceAssertSame(szText.Text());
			szText.Kill();
		}
	}
	szText.Init("first\n");
	szText.Append('y', ASM_FILE_SOURCE_BLOCK * 5);
	szText.Append("\r\nlast");
	FileSourceAssertSame(szText.Text());
	szText.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A file that isn't there gives no lines.  One that changes while it is read
// isn't whole, which is an error of the assembler's, an included file's too.
//
//////////////////////////////////////////////////////////////////////////
void TestAsmFileSourceErrors(void)
{
	CAsmFileSource		cSource;
	CAsm65C64Assembler	cAssembler;
	CFileUtil			cFileUtil;

	AssertFalse(cSource.Init("Output" _FS_ "NoSuchFile.asm"));
	AssertNull((void*)cSource.NextLine());
	AssertFalse(cSource.IsWhole());
	cSource.Kill();

	FileSourceWrite(FILE_SOURCE_FILE, "\tnop\n\tret\n");
	AssertTrue(cSource.Init(FILE_SOURCE_FILE));
	cAssembler.Init();
	AssertTrue(cAssembler.Assemble(&cSource));
	AssertString("", cAssembler.GetErrors());
	cAssembler.Kill();

	//Windows doesn't let a file that is open be written.
#ifdef LINUX_GNU
	FileSourceWrite(FILE_SOURCE_FILE, "\tnop\n\tnop\n\tret\n");
	cAssembler.Init();
	AssertFalse(cAssembler.Assemble(&cSource));
	AssertTrue(strstr(cAssembler.GetErrors(), "The source could not be read whole") != NULL);
	cAssembler.Kill();
	AssertFalse(cSource.IsWhole());
	cSource.Kill();

	//Shorter than it was when it was opened.
	AssertTrue(cSource.Init(FILE_SOURCE_FILE));
	FileSourceWrite(FILE_SOURCE_FILE, "\tnop\n");
	while (cSource.NextLine())
	{
	}
	AssertFalse(cSource.IsWhole());
#endif // LINUX_GNU
	cSource.Kill();
	AssertTrue(cFileUtil.Delete(FILE_SOURCE_FILE));
}


//////////////////////////////////////////////////////////////////////////
//
// A unit assembled from its file is the object its text is, with a file it
// includes, whichever line ends the two have.
//
//////////////////////////////////////////////////////////////////////////
void TestAsmFileSourceObject(void)
{
	static const char*	aszTexts[] =
	{
		"\t.section text\n\t.include \"FileSource.inc\"\nStart:\n\tcpy A, Answer\n\tret\n",
		"\t.section text\r\n\t.include \"FileSource.inc\"\r\nStart:\r\n\tcpy A, Answer\r\n\tret\r\n"
	};
	static const char*	aszIncluded[] = { "Answer = 42\n\tnop", "Answer = 42\r\n\tnop\r\n" };
	CAsm65C64Assembler	cAssembler;
	CAsmFileSource		cSource;
	CAsm65Object		acObjects[2];
	CArrayUint8			acBytes[2];
	CFileUtil			cFileUtil;
	int					i;

	for (i = 0; i < 2; i++)
	{
		FileSourceWrite("Output" _FS_ "FileSource.inc", aszIncluded[i]);
		FileSourceWrite(FILE_SOURCE_FILE, aszTexts[i]);
		cAssembler.Init();
		cAssembler.SetDirectory("Output");
		acObjects[i].Init("Unit");
		if (i == 0)
		{
			AssertTrue(cAssembler.AssembleObject(aszTexts[0], &acObjects[0]));
		}
		else
		{
			AssertTrue(cSource.Init(FILE_SOURCE_FILE));
			AssertTrue(cAssembler.AssembleObject(&cSource, &acObjects[1]));
			cSource.Kill();
		}
		AssertString("", cAssembler.GetErrors());
		cAssembler.Kill();
		acBytes[i].Init();
		AssertTrue(acObjects[i].WriteBytes(&acBytes[i]));
	}
	AssertSize(acBytes[0].NumElements(), acBytes[1].NumElements());
	AssertTrue(memcmp(acBytes[0].GetData(), acBytes[1].GetData(), acBytes[0].NumElements()) == 0);
	for (i = 0; i < 2; i++)
	{
		acBytes[i].Kill();
		acObjects[i].Kill();
	}
	AssertTrue(cFileUtil.Delete(FILE_SOURCE_FILE));
	AssertTrue(cFileUtil.Delete("Output" _FS_ "FileSource.inc"));
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestAsmFileSource(void)
{
	BeginTests();

	TestAsmFileSourceLines();
	TestAsmFileSourceErrors();
	TestAsmFileSourceObject();

	TestStatistics();
}

