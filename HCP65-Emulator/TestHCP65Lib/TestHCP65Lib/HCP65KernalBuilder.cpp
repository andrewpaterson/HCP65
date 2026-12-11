#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BaseLib/FileUtil.h"
#include "BaseLib/TextFile.h"
#include "BaseLib/PointerFunctions.h"
#include "HCP65ProgramBuild.h"
#include "HCP65KernalBuilder.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65KernalBuilder::Init(EHCP65KernalImage eImage)
{
	mcBuilder.Init();
	mbBuilder = true;
	meImage = eImage;
	if (eImage == HKI_Boot)
	{
		mcImage.Init("Boot.rom", HCP65_ROM_SIZE, 0xFF, HCP65_BOOT_END, 0);
		mcImage.SetText(HCP65_BOOT_TEXT);
		mcImage.AddRegion(HCP65_OS_START, 0x10000, HCP65_OS_START);
		mcImage.AddRegion(HCP65_BOOT_TEXT, HCP65_BOOT_END, HCP65_BOOT_TEXT);
	}
	else
	{
		//Code and data flow from bank 1; bss after them may go up to the remap table, but what is in OS.SYS must stay
		//in the banks the boot loader reads it into.
		mcImage.Init("OS.SYS", HCP65_OS_SIZE, 0xFF, HCP65_RAM_END, HCP65_OS_START);
		mcImage.AddRegion(HCP65_OS_START, HCP65_OS_CODE_END, 0);
		mcImage.SetLate(HCP65_LATE_FILE, HCP65_LATE_START, HCP65_LATE_END);
		mcImage.SetSeldom(HCP65_SELDOM_FILE);
	}
	muiCodeEnd = 0;
	mszErrors.Init();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65KernalBuilder::Kill(void)
{
	mszErrors.Kill();
	mcImage.Kill();
	Release();
}


//////////////////////////////////////////////////////////////////////////
//
// szCommonLibraries, szHCP65Libraries (which holds Libc65 and
// Assembler65Lib) and szKernal (which holds HCP65Kernal.vcxproj) are
// directories.  False with GetErrors if it didn't compile, link or fit.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65KernalBuilder::Build(const char* szCommonLibraries, const char* szHCP65Libraries, const char* szKernal, const char* szBoot)
{
	CFileUtil	cFileUtil;
	CChars		szProject;
	bool		bResult;
	size		i;

	//Built as HCP65-IDE builds the solution: the units in link order (the kernal's Assembler65Lib's Asm65Object.cpp for
	//the executable format among them), then BaseLib and Libc65's runtime.
	if (meImage == HKI_Boot)
	{
		szProject.Init(szBoot);
		cFileUtil.AppendToPath(&szProject, "HCP65Boot.vcxproj");
	}
	else
	{
		szProject.Init(szKernal);
		cFileUtil.AppendToPath(&szProject, "HCP65Kernal.vcxproj");
	}
	mcBuilder.SetMathTables(false);  //The tables aren't in memory until the start up program loads them (MathTables="false").
	bResult = HCP65AddProgram(&mcBuilder, szCommonLibraries, szHCP65Libraries, szProject.Text(), (meImage == HKI_Boot) ? szKernal : NULL, NULL);
	if (meImage != HKI_Boot)
	{
		bResult = AddProjectNames(szProject.Text()) && bResult;
	}
	szProject.Kill();

	mcBuilder.SetLimit(mcImage.GetLimit());
	if (mcImage.GetText() != 0)
	{
		mcBuilder.SetTextAddress(mcImage.GetText());
	}
	if (mcImage.HasLate())
	{
		mcBuilder.SetLate(mcImage.GetLateStart(), mcImage.GetLateEnd());
		for (i = 0; i < mcImage.NumLateEntries(); i++)
		{
			mcBuilder.AddLateEntry(mcImage.GetLateEntry(i));
		}
	}
	if (mcImage.HasSeldom())
	{
		mcBuilder.SetSeldom();
		for (i = 0; i < mcImage.NumSeldomEntries(); i++)
		{
			mcBuilder.AddSeldomEntry(mcImage.GetSeldomEntry(i));
		}
		for (i = 0; i < mcImage.NumSeldomForbidden(); i++)
		{
			mcBuilder.AddSeldomForbidden(mcImage.GetSeldomForbidden(i));
		}
	}
	mcBuilder.SetNoFloats(true);  //No floats (the projects' HCP65Compile NoFloats).
	bResult &= mcBuilder.Link();
	mszErrors.Append(mcBuilder.GetErrors());
	if (!bResult)
	{
		return false;
	}
	return MakeImage();
}


//////////////////////////////////////////////////////////////////////////
//
// The linked segments in the image's layout, and where the code and data
// end (bank 0's stubs and vectors aren't counted).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65KernalBuilder::MakeImage(void)
{
	CAsm65Output*	pcOutput;
	SAsm65Segment*	psSegment;
	size			i;
	uint32			uiStart;
	uint32			uiEnd;

	pcOutput = mcBuilder.GetOutput();
	if (!mcImage.Make(pcOutput, &mszErrors))
	{
		return false;
	}
	if (mcImage.HasSeldom() && !mcImage.MakeSeldom(mcBuilder.GetLinker(), &mszErrors))
	{
		return false;
	}

	muiCodeEnd = 0;
	for (i = 0; i < pcOutput->NumSegments(); i++)
	{
		psSegment = pcOutput->GetSegment(i);
		uiStart = psSegment->uiAddress;
		uiEnd = uiStart + (uint32)psSegment->cBytes.NumElements();
		if ((uiStart >= 0x10000) && (uiEnd > muiCodeEnd) && !(mcImage.HasLate() && (uiStart >= mcImage.GetLateStart())))
		{
			muiCodeEnd = uiEnd;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The names the element szElement of szProject (a Visual Studio project's
// text) lists, separated by semicolons, into paszNames.  False if
// szProject hasn't the element.
//
//////////////////////////////////////////////////////////////////////////
static bool HCP65ProjectNames(const char* szProject, const char* szElement, CArrayChars* paszNames)
{
	CChars		szOpen;
	CChars		szNames;
	const char*	szStart;
	const char*	szEnd;

	szOpen.Init("<");
	szOpen.Append(szElement);
	szOpen.Append(">");
	szStart = strstr(szProject, szOpen.Text());
	szEnd = szStart ? strchr(szStart + szOpen.Length(), '<') : NULL;
	if (szEnd)
	{
		szStart += szOpen.Length();
		szNames.Init(szStart, 0, (int)(szEnd - szStart));
		szNames.Split(paszNames, ';');
		szNames.Kill();
	}
	szOpen.Kill();
	return szEnd != NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The late entries, seldom entries and the roots forbidden seldom code,
// as the kernal's project (szProjectFile) lists them in its HCP65Link
// group (LateEntries, SeldomEntries and SeldomForbidden), so the kernal
// is built here with the lists hcp65build uses.  False, with an error, if
// it can't be read or one is missing.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65KernalBuilder::AddProjectNames(const char* szProjectFile)
{
	CTextFile	cProject;
	CArrayChars	aszLate;
	CArrayChars	aszEntries;
	CArrayChars	aszForbidden;
	bool		bResult;
	size		i;

	cProject.Init();
	aszLate.Init();
	aszEntries.Init();
	aszForbidden.Init();
	bResult = cProject.Read(szProjectFile) &&
			  HCP65ProjectNames(cProject.Text(), "LateEntries", &aszLate) &&
			  HCP65ProjectNames(cProject.Text(), "SeldomEntries", &aszEntries) &&
			  HCP65ProjectNames(cProject.Text(), "SeldomForbidden", &aszForbidden);
	if (bResult)
	{
		for (i = 0; i < aszLate.NumElements(); i++)
		{
			mcImage.AddLateEntry(aszLate.GetText(i));
		}
		for (i = 0; i < aszEntries.NumElements(); i++)
		{
			mcImage.AddSeldomEntry(aszEntries.GetText(i));
		}
		for (i = 0; i < aszForbidden.NumElements(); i++)
		{
			mcImage.AddSeldomForbidden(aszForbidden.GetText(i));
		}
	}
	else
	{
		mszErrors.Append("The kernal's project has no LateEntries, SeldomEntries or SeldomForbidden: ");
		mszErrors.Append(szProjectFile);
		mszErrors.AppendNewLine();
	}
	aszForbidden.Kill();
	aszEntries.Kill();
	aszLate.Kill();
	cProject.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65KernalBuilder::Write(const char* szFilename)
{
	return mcImage.Write(szFilename);
}


//////////////////////////////////////////////////////////////////////////
//
// A global's address, with the compiler's underscore (C++ guiState is
// _guiState).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65KernalBuilder::GetSymbol(const char* szName, uint32* puiAddress)
{
	int64	lliValue;

	if (!mbBuilder || !mcBuilder.GetSymbol(szName, &lliValue))
	{
		return false;
	}
	*puiAddress = (uint32)lliValue;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8* CHCP65KernalBuilder::GetImage(void) const
{
	return mcImage.GetImage();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65KernalBuilder::GetImageSize(void) const
{
	return mcImage.GetSize();
}


//////////////////////////////////////////////////////////////////////////
//
// The image's byte for what is linked at uiAddress, NULL if no region has
// it.
//
//////////////////////////////////////////////////////////////////////////
uint8* CHCP65KernalBuilder::GetImageAt(uint32 uiAddress)
{
	SAsm65ImageRegion*	psRegion;
	size				i;

	for (i = 0; i < mcImage.NumRegions(); i++)
	{
		psRegion = mcImage.GetRegion(i);
		if ((uiAddress >= psRegion->uiStart) && (uiAddress < psRegion->uiEnd))
		{
			return &mcImage.GetImage()[psRegion->uiOffset + (uiAddress - psRegion->uiStart)];
		}
	}
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65KernalBuilder::GetCodeEnd(void) const
{
	return muiCodeEnd;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
const char* CHCP65KernalBuilder::GetErrors(void) const
{
	return mszErrors.Text();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CCPP65Builder* CHCP65KernalBuilder::GetBuilder(void)
{
	return mbBuilder ? &mcBuilder : NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The compiler is freed: the image is kept (it is the linked bytes, copied), and GetSymbol, GetBuilder and Write's
// map have nothing after.  A whole program's units, objects and link, which every later build would run beside.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65KernalBuilder::Release(void)
{
	if (mbBuilder)
	{
		mcBuilder.Kill();
		mbBuilder = false;
	}
}
