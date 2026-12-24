#include <string.h>
#include "BaseLib/FileUtil.h"
#include "BaseLib/DiskFile.h"
#include "BaseLib/IntelHex.h"
#include "Assembler65Lib/Asm65Image.h"
#include "Assembler65Lib/AsmW65C816Assembler.h"
#include "TestLib/Assert.h"


//////////////////////////////////////////////////////////////////////////
//
// Segments go to their regions' offsets, the rest is the fill, and the
// image is written whole.
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65ImageMake(void)
{
	CAsm65Image		cImage;
	CAsm65Output	cOutput;
	CChars			szErrors;
	CFileUtil		cFileUtil;
	CDiskFile		cFile;
	CIntelHex		cHex;
	uint8*			puiImage;
	uint8			auiRead[0x40];

	cOutput.Init();
	cOutput.Write(0x0010, 0x11);
	cOutput.Write(0x0011, 0x22);
	cOutput.Write(0x8000, 0x33);
	cOutput.Write(0x8001, 0x44);

	cImage.Init("Image.rom", 0x40, 0xEA, 0x9000, 0x100);
	cImage.AddRegion(0x0000, 0x0020, 0x0000);
	cImage.AddRegion(0x8000, 0x8020, 0x0020);
	AssertString("Image.rom", cImage.GetFile());
	AssertInt(0x40, cImage.GetSize());
	AssertInt(0xEA, cImage.GetFill());
	AssertInt(0x9000, cImage.GetLimit());
	AssertInt(0x100, cImage.GetLoad());
	AssertSize(2, cImage.NumRegions());
	AssertTrue(cImage.GetImage() == NULL);

	szErrors.Init();
	AssertTrue(cImage.Make(&cOutput, &szErrors));
	AssertString("", szErrors.Text());
	puiImage = cImage.GetImage();
	AssertTrue(puiImage != NULL);
	AssertIntHex(0xEA, puiImage[0x0F]);
	AssertIntHex(0x11, puiImage[0x10]);
	AssertIntHex(0x22, puiImage[0x11]);
	AssertIntHex(0xEA, puiImage[0x12]);
	AssertIntHex(0x33, puiImage[0x20]);
	AssertIntHex(0x44, puiImage[0x21]);
	AssertIntHex(0xEA, puiImage[0x3F]);

	cFileUtil.MakeDir("Output");
	AssertTrue(cImage.Write("Output" _FS_ "Image.rom"));
	cFile.Init("Output" _FS_ "Image.rom");
	AssertTrue(cFile.Open(EFM_Read));
	AssertLong(0x40, cFile.Size());
	AssertTrue(cFile.Read(auiRead, 0x40, 1) == 1);
	cFile.Close();
	cFile.Kill();
	AssertTrue(memcmp(auiRead, puiImage, 0x40) == 0);

	//As Intel hex beside it, from the load address, without what is only fill.
	AssertFalse(cImage.HasHex());
	cImage.SetHex("Image.hex");
	AssertTrue(cImage.HasHex());
	AssertString("Image.hex", cImage.GetHexFile());
	AssertTrue(cImage.Write("Output" _FS_ "Image.rom"));
	cHex.Init();
	AssertTrue(cHex.Read("Output" _FS_ "Image.hex"));
	AssertIntHex(0x100, cHex.GetLowAddress());
	AssertLongLongIntHex(0x140LL, cHex.GetEndAddress());
	cHex.Fill(0x100, 0x40, 0, auiRead);
	AssertTrue(memcmp(auiRead, puiImage, 0x40) == 0);
	cHex.Kill();

	//A segment just past a region's end is in none.
	cOutput.Write(0x0020, 0x55);
	AssertFalse(cImage.Make(&cOutput, &szErrors));
	AssertString("A segment at 0x20 is outside the image's regions.\n", szErrors.Text());
	szErrors.Kill();

	cImage.Kill();
	cOutput.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A region that reaches past the image's size, or ends before it starts, is
// an error whether anything is placed in it or not, and leaves no image.
// One that ends where the image does isn't.
//
//////////////////////////////////////////////////////////////////////////
static void TestAsm65ImageRegion(bool bFits, uint32 uiStart, uint32 uiEnd, uint32 uiOffset, const char* szError)
{
	CAsm65Image		cImage;
	CAsm65Output	cOutput;
	CChars			szErrors;

	cOutput.Init();
	cOutput.Write(0x0010, 0x11);
	cImage.Init("Image.rom", 0x40, 0xEA, 0x9000, 0x100);
	cImage.AddRegion(0x0000, 0x0020, 0x0000);
	cImage.AddRegion(uiStart, uiEnd, uiOffset);
	szErrors.Init();
	AssertBool(bFits, cImage.Make(&cOutput, &szErrors));
	AssertString(szError, szErrors.Text());
	AssertBool(bFits, cImage.GetImage() != NULL);
	szErrors.Kill();
	cImage.Kill();
	cOutput.Kill();
}


void TestAsm65ImageRegions(void)
{
	TestAsm65ImageRegion(true, 0x8000, 0x8020, 0x20, "");
	TestAsm65ImageRegion(true, 0x8000, 0x8000, 0x40, "");
	TestAsm65ImageRegion(false, 0x8000, 0x8021, 0x20, "The region 0x8000-0x8021@0x20 doesn't fit in the image's size, 0x40.\n");
	TestAsm65ImageRegion(false, 0x8000, 0x8001, 0x40, "The region 0x8000-0x8001@0x40 doesn't fit in the image's size, 0x40.\n");
	TestAsm65ImageRegion(false, 0x8000, 0x8020, 0xFFFFFFF0, "The region 0x8000-0x8020@0xFFFFFFF0 doesn't fit in the image's size, 0x40.\n");
	TestAsm65ImageRegion(false, 0x8020, 0x8000, 0x20, "The region 0x8020-0x8000@0x20 doesn't fit in the image's size, 0x40.\n");
}


//////////////////////////////////////////////////////////////////////////
//
// An image with late code (CAsm65Linker::SetLate): the segments in the
// late region go to the late file, from its start to the last one's end
// with the fill between, written beside the image.
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65ImageLate(void)
{
	CAsm65Image		cImage;
	CAsm65Output	cOutput;
	CChars			szErrors;
	CChars			szPath;
	CFileUtil		cFileUtil;
	CDiskFile		cFile;
	uint8*			puiLate;
	uint8			auiRead[0x10];

	cOutput.Init();
	cOutput.Write(0x0010, 0x11);
	cOutput.Write(0x7000, 0x22);
	cOutput.Write(0x7004, 0x33);

	cImage.Init("Image.rom", 0x20, 0xEA, 0x9000, 0);
	cImage.AddRegion(0x0000, 0x0020, 0x0000);
	cImage.SetLate("Late.rom", 0x7000, 0x7100);
	cImage.AddLateEntry("Late");
	AssertTrue(cImage.HasLate());
	AssertString("Late.rom", cImage.GetLateFile());
	AssertSize(1, cImage.NumLateEntries());
	AssertString("Late", cImage.GetLateEntry(0));

	szErrors.Init();
	AssertTrue(cImage.Make(&cOutput, &szErrors));
	AssertString("", szErrors.Text());
	szErrors.Kill();
	AssertIntHex(0x11, cImage.GetImage()[0x10]);
	AssertInt(5, cImage.GetLateSize());
	puiLate = cImage.GetLate();
	AssertIntHex(0x22, puiLate[0]);
	AssertIntHex(0xEA, puiLate[1]);
	AssertIntHex(0x33, puiLate[4]);

	cImage.LatePath("Output" _FS_ "Image.rom", &szPath);
	AssertString("Output" _FS_ "Late.rom", szPath.Text());
	szPath.Kill();
	cImage.LatePath("Image.rom", &szPath);
	AssertString("Late.rom", szPath.Text());
	szPath.Kill();

	cFileUtil.MakeDir("Output");
	AssertTrue(cImage.Write("Output" _FS_ "Image.rom"));
	cFile.Init("Output" _FS_ "Late.rom");
	AssertTrue(cFile.Open(EFM_Read));
	AssertLong(5, cFile.Size());
	AssertTrue(cFile.Read(auiRead, 5, 1) == 1);
	cFile.Close();
	cFile.Kill();
	AssertTrue(memcmp(auiRead, puiLate, 5) == 0);

	cImage.Kill();
	cOutput.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// An image with seldom code (CAsm65Linker::SetSeldom), whose entry is
// called at its register entry too (Rare.a, as the compiler names one):
// its module, made from the linker (MakeSeldom), is written beside the
// image; an image whose module wasn't made isn't written.
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65ImageSeldom(void)
{
	CAsm65Image				cImage;
	CAsm65Object			cObject;
	CAsm65Linker			cLinker;
	CAsmW65C816Assembler	cAssembler;
	CChars					szErrors;
	CChars					szPath;
	CFileUtil				cFileUtil;
	CDiskFile				cFile;
	uint8					auiRead[0x1000];
	size					uiSize;

	cObject.Init("program");
	cAssembler.Init();
	AssertTrue(cAssembler.AssembleObject(".section text.Start, keep\n"
										 "Start:\n"
										 "\tjsl Rare\n"
										 "\tjsl Rare.a\n"
										 "\tstp\n"
										 ".section text.Rare\n"
										 ".global Rare\n"
										 "Rare:\n"
										 "\tnop\n"
										 ".global Rare.a\n"
										 "Rare.a:\n"
										 "\tjsl Inner\n"
										 "\trtl\n"
										 ".section text.Inner\n"
										 "Inner:\n"
										 "\trtl\n", &cObject));
	cAssembler.Kill();

	cImage.Init("Image.rom", 0x100, 0xEA, 0, 0);
	cImage.AddRegion(0x10000, 0x10100, 0);
	cImage.SetSeldom("Seldom.rom");
	cImage.AddSeldomEntry("Rare");
	cImage.AddSeldomForbidden("Start");
	AssertTrue(cImage.HasSeldom());
	AssertString("Seldom.rom", cImage.GetSeldomFile());
	AssertSize(1, cImage.NumSeldomEntries());
	AssertString("Rare", cImage.GetSeldomEntry(0));
	AssertSize(1, cImage.NumSeldomForbidden());
	AssertString("Start", cImage.GetSeldomForbidden(0));

	//Start, the root forbidden seldom code, reaches it: the link fails.
	cLinker.Init();
	cLinker.SetBankSize(0x10000);
	cLinker.SetRemoveUnused(true);
	cLinker.AddObject(&cObject);
	cLinker.SetSeldom();
	cLinker.AddSeldomEntry(cImage.GetSeldomEntry(0));
	cLinker.AddSeldomForbidden(cImage.GetSeldomForbidden(0));
	AssertFalse(cLinker.Link());
	cLinker.Kill();

	cLinker.Init();
	cLinker.SetBankSize(0x10000);
	cLinker.SetRemoveUnused(true);
	cLinker.AddObject(&cObject);
	cLinker.SetSeldom();
	cLinker.AddSeldomEntry(cImage.GetSeldomEntry(0));
	AssertTrue(cLinker.Link());
	AssertString("", cLinker.GetErrors());

	szErrors.Init();
	AssertTrue(cImage.Make(cLinker.GetOutput(), &szErrors));
	cFileUtil.MakeDir("Output");
	AssertFalse(cImage.Write("Output" _FS_ "Image.rom"));
	AssertTrue(cImage.MakeSeldom(&cLinker, &szErrors));
	AssertString("", szErrors.Text());
	szErrors.Kill();

	cImage.SeldomPath("Output" _FS_ "Image.rom", &szPath);
	AssertString("Output" _FS_ "Seldom.rom", szPath.Text());
	AssertTrue(cImage.Write("Output" _FS_ "Image.rom"));
	uiSize = cImage.GetSeldom()->GetSize();
	AssertTrue((uiSize > 0) && (uiSize <= sizeof(auiRead)));
	cFile.Init(szPath.Text());
	AssertTrue(cFile.Open(EFM_Read));
	AssertLong((filePos)uiSize, cFile.Size());
	AssertTrue(cFile.Read(auiRead, uiSize, 1) == 1);
	cFile.Close();
	cFile.Kill();
	AssertTrue(memcmp(auiRead, cImage.GetSeldom()->GetBytes(), uiSize) == 0);
	szPath.Kill();

	//Made again, the module must be made again too.
	szErrors.Init();
	AssertTrue(cImage.Make(cLinker.GetOutput(), &szErrors));
	szErrors.Kill();
	AssertFalse(cImage.Write("Output" _FS_ "Image.rom"));

	cLinker.Kill();
	cImage.Kill();
	cObject.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// An image that hasn't been made writes nothing.
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65ImageUnmade(void)
{
	CAsm65Image	cImage;

	cImage.Init();
	AssertInt(0xFF, cImage.GetFill());
	AssertSize(0, cImage.NumRegions());
	AssertFalse(cImage.Write("Output" _FS_ "Unmade.rom"));
	cImage.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestAsm65Image(void)
{
	BeginTests();

	TestAsm65ImageMake();
	TestAsm65ImageRegions();
	TestAsm65ImageLate();
	TestAsm65ImageSeldom();
	TestAsm65ImageUnmade();

	TestStatistics();
}

