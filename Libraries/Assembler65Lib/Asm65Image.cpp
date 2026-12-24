/** ---------------- COPYRIGHT NOTICE, DISCLAIMER, and LICENSE ------------- **

Copyright (c) 2026 Andrew Paterson

This file is part of The Codaphela Project: Codaphela Assembler65Lib

Codaphela Assembler65Lib is free software: you can redistribute it and/or modify
it under the terms of the GNU Lesser General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Codaphela Assembler65Lib is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Lesser General Public License for more details.

You should have received a copy of the GNU Lesser General Public License
along with Codaphela Assembler65Lib.  If not, see <http://www.gnu.org/licenses/>.

** ------------------------------------------------------------------------ **/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BaseLib/IntelHex.h"
#include "BaseLib/PointerFunctions.h"
#include "Asm65Image.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::Init(void)
{
	Init("", 0, 0xFF, 0, 0);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::Init(const char* szFile, uint32 uiSize, uint8 uiFill, uint32 uiLimit, uint32 uiLoad)
{
	mszFile.Init(szFile);
	muiSize = uiSize;
	muiFill = uiFill;
	muiLimit = uiLimit;
	muiLoad = uiLoad;
	muiText = 0;
	masRegions.Init();
	mpuiImage = NULL;
	mszLateFile.Init();
	muiLateStart = 0;
	muiLateEnd = 0;
	maszLateEntries.Init();
	mpuiLate = NULL;
	muiLateSize = 0;
	mszSeldomFile.Init();
	maszSeldomEntries.Init();
	maszSeldomForbidden.Init();
	mcSeldom.Init();
	mbSeldomMade = false;
	mszHexFile.Init();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::Kill(void)
{
	mszHexFile.Kill();
	mcSeldom.Kill();
	maszSeldomForbidden.Kill();
	maszSeldomEntries.Kill();
	mszSeldomFile.Kill();
	SafeFree(mpuiLate);
	maszLateEntries.Kill();
	mszLateFile.Kill();
	SafeFree(mpuiImage);
	masRegions.Kill();
	mszFile.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::AddRegion(uint32 uiStart, uint32 uiEnd, uint32 uiOffset)
{
	SAsm65ImageRegion*	psRegion;

	psRegion = masRegions.Add();
	psRegion->uiStart = uiStart;
	psRegion->uiEnd = uiEnd;
	psRegion->uiOffset = uiOffset;
}


//////////////////////////////////////////////////////////////////////////
//
// Where the linker starts placing code, zero for its default.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::SetText(uint32 uiText)
{
	muiText = uiText;
}


//////////////////////////////////////////////////////////////////////////
//
// The late code (CAsm65Linker::SetLate) goes from uiStart up to uiEnd, and
// is written to szFile beside the image.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::SetLate(const char* szFile, uint32 uiStart, uint32 uiEnd)
{
	mszLateFile.Set(szFile);
	muiLateStart = uiStart;
	muiLateEnd = uiEnd;
}


//////////////////////////////////////////////////////////////////////////
//
// A function the program calls only once it has loaded its late code
// (CAsm65Linker::AddLateEntry).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::AddLateEntry(const char* szName)
{
	maszLateEntries.Add(szName);
}


//////////////////////////////////////////////////////////////////////////
//
// The seldom code (CAsm65Linker::SetSeldom) is a module written to szFile
// beside the image (MakeSeldom).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::SetSeldom(const char* szFile)
{
	mszSeldomFile.Set(szFile);
}


//////////////////////////////////////////////////////////////////////////
//
// A function the program calls seldom code through
// (CAsm65Linker::AddSeldomEntry).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::AddSeldomEntry(const char* szName)
{
	maszSeldomEntries.Add(szName);
}


//////////////////////////////////////////////////////////////////////////
//
// A root whose reach must not be seldom code
// (CAsm65Linker::AddSeldomForbidden).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::AddSeldomForbidden(const char* szName)
{
	maszSeldomForbidden.Add(szName);
}


//////////////////////////////////////////////////////////////////////////
//
// The image is written to szFile beside it too, as Intel hex.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::SetHex(const char* szFile)
{
	mszHexFile.Set(szFile);
}


//////////////////////////////////////////////////////////////////////////
//
// The region holding all of uiStart up to uiEnd, or NULL.
//
//////////////////////////////////////////////////////////////////////////
SAsm65ImageRegion* CAsm65Image::FindRegion(uint32 uiStart, uint32 uiEnd)
{
	size				i;
	SAsm65ImageRegion*	psRegion;

	for (i = 0; i < masRegions.NumElements(); i++)
	{
		psRegion = masRegions.Get(i);
		if ((uiStart >= psRegion->uiStart) && (uiEnd <= psRegion->uiEnd))
		{
			return psRegion;
		}
	}
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether every region's bytes are in the image: from its offset, no
// further than the image's size.  If not, the first that isn't is appended
// to pszErrors.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Image::CheckRegions(CChars* pszErrors)
{
	size				i;
	SAsm65ImageRegion*	psRegion;
	char				szError[128];

	for (i = 0; i < masRegions.NumElements(); i++)
	{
		psRegion = masRegions.Get(i);
		if ((psRegion->uiEnd < psRegion->uiStart) || (psRegion->uiOffset > muiSize) || (psRegion->uiEnd - psRegion->uiStart > muiSize - psRegion->uiOffset))
		{
			snprintf(szError, sizeof(szError), "The region 0x%X-0x%X@0x%X doesn't fit in the image's size, 0x%X.\n",
					(unsigned int)psRegion->uiStart, (unsigned int)psRegion->uiEnd, (unsigned int)psRegion->uiOffset, (unsigned int)muiSize);
			pszErrors->Append(szError);
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The image of pcOutput's segments (GetImage), and of those in the late
// region the late code (GetLate).  False, with why appended to pszErrors,
// if a region doesn't fit in the image or a segment is outside the regions.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Image::Make(CAsm65Output* pcOutput, CChars* pszErrors)
{
	size				i;
	SAsm65Segment*		psSegment;
	SAsm65ImageRegion*	psRegion;
	uint32				uiStart;
	uint32				uiEnd;
	char				szAddress[16];

	mbSeldomMade = false;
	SafeFree(mpuiImage);
	SafeFree(mpuiLate);
	muiLateSize = 0;
	if (!CheckRegions(pszErrors))
	{
		return false;
	}

	mpuiImage = (uint8*)malloc(muiSize);
	memset(mpuiImage, muiFill, muiSize);
	if (HasLate())
	{
		for (i = 0; i < pcOutput->NumSegments(); i++)
		{
			psSegment = pcOutput->GetSegment(i);
			uiStart = psSegment->uiAddress;
			uiEnd = uiStart + (uint32)psSegment->cBytes.NumElements();
			if ((uiStart >= muiLateStart) && (uiEnd <= muiLateEnd) && (uiEnd - muiLateStart > muiLateSize))
			{
				muiLateSize = uiEnd - muiLateStart;
			}
		}
		mpuiLate = (uint8*)malloc(muiLateSize + 1);
		memset(mpuiLate, muiFill, muiLateSize);
	}

	for (i = 0; i < pcOutput->NumSegments(); i++)
	{
		psSegment = pcOutput->GetSegment(i);
		uiStart = psSegment->uiAddress;
		uiEnd = uiStart + (uint32)psSegment->cBytes.NumElements();
		if (HasLate() && (uiStart >= muiLateStart) && (uiEnd <= muiLateEnd))
		{
			memcpy(&mpuiLate[uiStart - muiLateStart], psSegment->cBytes.GetData(), psSegment->cBytes.NumElements());
			continue;
		}
		psRegion = FindRegion(uiStart, uiEnd);
		if (psRegion == NULL)
		{
			snprintf(szAddress, sizeof(szAddress), "0x%X", (unsigned int)uiStart);
			pszErrors->Append("A segment at ");
			pszErrors->Append(szAddress);
			pszErrors->Append(" is outside the image's regions.\n");
			return false;
		}
		memcpy(&mpuiImage[psRegion->uiOffset + (uiStart - psRegion->uiStart)], psSegment->cBytes.GetData(), psSegment->cBytes.NumElements());
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The module of pcLinker's seldom code (CAsm65Module::MakeSeldom), for
// Write to write beside the image.  Call it after Make, with the linker
// whose output Make was given.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Image::MakeSeldom(CAsm65Linker* pcLinker, CChars* pszErrors)
{
	mbSeldomMade = mcSeldom.MakeSeldom(pcLinker, pszErrors);
	return mbSeldomMade;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static bool WriteImageFile(const char* szFilename, uint8* puiBytes, uint32 uiSize)
{
	FILE*	pcFile;
	bool	bResult;

	pcFile = fopen(szFilename, "wb");
	if (!pcFile)
	{
		return false;
	}
	bResult = fwrite(puiBytes, 1, uiSize, pcFile) == uiSize;
	bResult &= fclose(pcFile) == 0;
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The image Made, to szFilename, its late code to the late file beside
// it (LatePath), its seldom code to the seldom file (SeldomPath) and the
// image again to the hex file (HexPath).  An image with seldom code that
// wasn't made (MakeSeldom) isn't written.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Image::Write(const char* szFilename)
{
	bool	bResult;
	CChars	szLate;
	CChars	szSeldom;
	CChars	szHex;

	if (!mpuiImage || (HasSeldom() && !mbSeldomMade))
	{
		return false;
	}
	bResult = WriteImageFile(szFilename, mpuiImage, muiSize);
	if (bResult && HasLate())
	{
		LatePath(szFilename, &szLate);
		bResult = WriteImageFile(szLate.Text(), mpuiLate, muiLateSize);
		szLate.Kill();
	}
	if (bResult && HasSeldom())
	{
		SeldomPath(szFilename, &szSeldom);
		bResult = mcSeldom.Write(szSeldom.Text());
		szSeldom.Kill();
	}
	if (bResult && HasHex())
	{
		HexPath(szFilename, &szHex);
		bResult = CIntelHex::WriteFile(szHex.Text(), muiLoad, mpuiImage, muiSize, muiFill);
		szHex.Kill();
	}
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The late file's path, in the folder of the image's szFilename.  It
// Inits pszDest.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::LatePath(const char* szFilename, CChars* pszDest)
{
	BesidePath(szFilename, mszLateFile.Text(), pszDest);
}


//////////////////////////////////////////////////////////////////////////
//
// The seldom file's path, in the folder of the image's szFilename.  It
// Inits pszDest.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::SeldomPath(const char* szFilename, CChars* pszDest)
{
	BesidePath(szFilename, mszSeldomFile.Text(), pszDest);
}


//////////////////////////////////////////////////////////////////////////
//
// The hex file's path, in the folder of the image's szFilename.  It Inits
// pszDest.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::HexPath(const char* szFilename, CChars* pszDest)
{
	BesidePath(szFilename, mszHexFile.Text(), pszDest);
}


//////////////////////////////////////////////////////////////////////////
//
// szFile in the folder of the image's szFilename.  It Inits pszDest.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Image::BesidePath(const char* szFilename, const char* szFile, CChars* pszDest)
{
	const char*	szSlash;
	const char*	szBack;

	szSlash = strrchr(szFilename, '/');
	szBack = strrchr(szFilename, '\\');
	if (szBack > szSlash)
	{
		szSlash = szBack;
	}
	pszDest->Init();
	if (szSlash)
	{
		pszDest->Append(szFilename, (size)(szSlash - szFilename + 1));
	}
	pszDest->Append(szFile);
}


const char* CAsm65Image::GetFile(void) const					{ return mszFile.Text(); }
uint32 CAsm65Image::GetSize(void) const							{ return muiSize; }
uint8 CAsm65Image::GetFill(void) const							{ return muiFill; }
uint32 CAsm65Image::GetLimit(void) const							{ return muiLimit; }
uint32 CAsm65Image::GetLoad(void) const							{ return muiLoad; }


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint32 CAsm65Image::GetText(void) const
{
	return muiText;
}
size CAsm65Image::NumRegions(void) const							{ return masRegions.NumElements(); }
SAsm65ImageRegion* CAsm65Image::GetRegion(size uiIndex)		{ return masRegions.Get(uiIndex); }
uint8* CAsm65Image::GetImage(void) const							{ return mpuiImage; }
bool CAsm65Image::HasLate(void) const								{ return !mszLateFile.Empty(); }
const char* CAsm65Image::GetLateFile(void) const					{ return mszLateFile.Text(); }
uint32 CAsm65Image::GetLateStart(void) const						{ return muiLateStart; }
uint32 CAsm65Image::GetLateEnd(void) const							{ return muiLateEnd; }
size CAsm65Image::NumLateEntries(void) const						{ return maszLateEntries.NumElements(); }
const char* CAsm65Image::GetLateEntry(size uiIndex)					{ return maszLateEntries.GetText(uiIndex); }
uint8* CAsm65Image::GetLate(void) const								{ return mpuiLate; }
uint32 CAsm65Image::GetLateSize(void) const							{ return muiLateSize; }
bool CAsm65Image::HasSeldom(void) const							{ return !mszSeldomFile.Empty(); }
const char* CAsm65Image::GetSeldomFile(void) const					{ return mszSeldomFile.Text(); }
size CAsm65Image::NumSeldomEntries(void) const						{ return maszSeldomEntries.NumElements(); }
const char* CAsm65Image::GetSeldomEntry(size uiIndex)				{ return maszSeldomEntries.GetText(uiIndex); }
size CAsm65Image::NumSeldomForbidden(void) const					{ return maszSeldomForbidden.NumElements(); }
const char* CAsm65Image::GetSeldomForbidden(size uiIndex)			{ return maszSeldomForbidden.GetText(uiIndex); }
CAsm65Module* CAsm65Image::GetSeldom(void)							{ return &mcSeldom; }
bool CAsm65Image::HasHex(void) const								{ return !mszHexFile.Empty(); }
const char* CAsm65Image::GetHexFile(void) const						{ return mszHexFile.Text(); }
