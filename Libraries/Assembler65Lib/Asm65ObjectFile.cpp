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
#include "BaseLib/FNVHash.h"
#include "BaseLib/DiskFile.h"
#include "BaseLib/BufferedFile.h"
#include "Asm65Object.h"


#ifdef ASM65_OBJECT_INTERFACE
//////////////////////////////////////////////////////////////////////////
//
// A name as an object in a file keeps those it defines (MayDefine).
//
//////////////////////////////////////////////////////////////////////////
uint64 Asm65NameHash(const char* szName)
{
	return FNVHash64(szName, strlen(szName));
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static int CompareNameHashes(const void* pvLeft, const void* pvRight)
{
	uint64	uiLeft;
	uint64	uiRight;

	uiLeft = *(const uint64*)pvLeft;
	uiRight = *(const uint64*)pvRight;
	return (uiLeft < uiRight) ? -1 : ((uiLeft > uiRight) ? 1 : 0);
}


//////////////////////////////////////////////////////////////////////////
//
// The object, whatever it was, is the one Write wrote to szFilename, and
// stays there: only hashes of the names it defines are in memory until the
// linker takes it (ReadPart).  Its name is kept.  The file must not change
// while the object uses it: ReadPart reads nothing from one that has.  Nor does
// the file say if its bytes are right: whoever gives it checks that first
// (CCPPUnitFiles::ReadObject).  False, and the object is empty, if it isn't one.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Object::UseFile(const char* szFilename)
{
	CChunkFile	cChunkFile;
	CChars		szName;
	bool		bResult;

	szName.Init(mszName);
	Kill();
	Init(szName.Text());
	mszFile.Set(szFilename);
	bResult = ReadFileStamp(szFilename, &msFileStamp);
	if (bResult)
	{
		cChunkFile.Init(BufferedFile(DiskFile(szFilename)));
		bResult = cChunkFile.ReadOpen();
		bResult = bResult && ReadHeader(&cChunkFile) && ReadDefined(&cChunkFile);
		bResult &= cChunkFile.ReadClose();
		cChunkFile.Kill();
	}
	if (bResult)
	{
		mszName.Set(szName);
	}
	else
	{
		Kill();
		Init(szName.Text());
	}
	szName.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Hashes, in order, of the names of the symbols the object defines for
// others: not local, nor only used.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Object::ReadDefined(CChunkFile* pcChunkFile)
{
	CChars	szName;
	uint32	uiCount;
	uint32	i;
	int32	iSection;
	int64	iValue;
	int32	iBinding;
	uint64	uiHash;
	bool	bResult;

	if (!pcChunkFile->ReadChunkBegin("Symbols") || !pcChunkFile->ReadInt32(&uiCount))
	{
		return false;
	}
	bResult = true;
	szName.Init();
	for (i = 0; bResult && (i < uiCount); i++)
	{
		bResult = Asm65ReadText(pcChunkFile, &szName) && pcChunkFile->ReadInt32(&iSection) && pcChunkFile->ReadInt64(&iValue) && pcChunkFile->ReadInt32(&iBinding);
		if (bResult && (iSection != ASM65_SECTION_UNDEFINED) && (iBinding != AB65_Local))
		{
			uiHash = Asm65NameHash(szName.Text());
			mauiDefined.Add(&uiHash);
		}
	}
	szName.Kill();
	mauiDefined.Sort(CompareNameHashes);
	return bResult && pcChunkFile->ReadChunkEnd();
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the object defines one of the names whose hashes are in pcNames,
// as far as hashes say: another name can have the same one.  An object in
// memory may always.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Object::MayDefine(CAsm65NameHashes* pcNames)
{
	size	i;

	if (mszFile.Empty())
	{
		return true;
	}
	for (i = 0; i < mauiDefined.NumElements(); i++)
	{
		if (pcNames->HasKey(mauiDefined.Get(i)))
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a symbol named szName is placed in one of the object's sections
// (not only used by it, nor absolute).  One in a file goes by the hashes of
// the names it defines for other objects, so not its local ones.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Object::DefinesSymbol(const char* szName)
{
	int32	iSymbol;
	uint64	uiHash;
	size	uiIndex;

	if (!mszFile.Empty())
	{
		uiHash = Asm65NameHash(szName);
		return mauiDefined.FindInSorted(&uiHash, CompareNameHashes, &uiIndex);
	}
	iSymbol = FindSymbol(szName);
	return (iSymbol >= 0) && (GetSymbol((size)iSymbol)->iSection >= 0);
}


//////////////////////////////////////////////////////////////////////////
//
// Reads the part if the object is in a file and hasn't it, and its names
// first.  False, with none of the part, if the file can't be read, or isn't
// the one UseFile found.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Object::ReadPart(EAsm65ObjectPart ePart)
{
	CChunkFile	cChunkFile;
	SFileStamp	sStamp;
	bool		bResult;

	if (mszFile.Empty() || mabParts[ePart])
	{
		return true;
	}
	if ((ePart != AOP65_Names) && !ReadPart(AOP65_Names))
	{
		return false;
	}
	if (!ReadFileStamp(mszFile.Text(), &sStamp) || !sStamp.Equals(&msFileStamp))
	{
		return false;
	}
	cChunkFile.Init(BufferedFile(DiskFile(mszFile.Text())));
	bResult = cChunkFile.ReadOpen();
	bResult = bResult && ReadPart(&cChunkFile, ePart);
	bResult &= cChunkFile.ReadClose();
	cChunkFile.Kill();
	mabParts[ePart] = true;
	if (!bResult)
	{
		DropPart(ePart);
	}
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Object::ReadPart(CChunkFile* pcChunkFile, EAsm65ObjectPart ePart)
{
	switch (ePart)
	{
	case AOP65_Names:
		SetSkipSectionBytes(true);
		return ReadSections(pcChunkFile) && ReadSymbols(pcChunkFile);
	case AOP65_Relocations:
		return ReadRelocations(pcChunkFile);
	case AOP65_Bytes:
		return ReadSectionBytes(pcChunkFile);
	default:
		return ReadSources(pcChunkFile) && mcDebug.ReadChunks(pcChunkFile);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Each section's bytes, from where ReadSections found them.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Object::ReadSectionBytes(CChunkFile* pcChunkFile)
{
	SAsm65Section*	psSection;
	size			i;

	for (i = 0; i < mcSections.NumElements(); i++)
	{
		psSection = mcSections.Get(i);
		if (psSection->uiNumBytes == 0)
		{
			continue;
		}
		psSection->cBytes.Resize(psSection->uiNumBytes);
		if (!pcChunkFile->Seek(psSection->iBytesPosition) || !pcChunkFile->ReadData(psSection->cBytes.GetData(), psSection->uiNumBytes))
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Frees the part, if the object is in a file to read it from again: with the
// names, everything that was read after them.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Object::DropPart(EAsm65ObjectPart ePart)
{
	size	i;

	if (!mabParts[ePart])
	{
		return;
	}
	mabParts[ePart] = false;
	switch (ePart)
	{
	case AOP65_Names:
		DropPart(AOP65_Relocations);
		DropPart(AOP65_Bytes);
		DropPart(AOP65_Debug);
		KillNames();
		break;
	case AOP65_Relocations:
		mcRelocations.Kill();
		mcRelocations.Init();
		break;
	case AOP65_Bytes:
		for (i = 0; i < mcSections.NumElements(); i++)
		{
			mcSections.Get(i)->cBytes.Kill();
			mcSections.Get(i)->cBytes.Init();
		}
		break;
	default:
		KillSources();
		mcDebug.Kill();
		mcDebug.Init();
		break;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The sections and symbols, leaving none.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Object::KillNames(void)
{
	SAsm65Section*	psSection;
	size			i;

	for (i = 0; i < mcSymbols.NumElements(); i++)
	{
		mcSymbols.Get(i)->szName.Kill();
	}
	for (i = 0; i < mcSections.NumElements(); i++)
	{
		psSection = mcSections.Get(i);
		psSection->cBytes.Kill();
		psSection->szGroup.Kill();
		psSection->szName.Kill();
	}
	mcSymbolIndices.Kill();
	mcSymbolIndices.Init();
	mcSymbols.Kill();
	mcSymbols.Init();
	mcSections.Kill();
	mcSections.Init();
}


//////////////////////////////////////////////////////////////////////////
//
// The source lines and fingerprints, leaving none.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Object::KillSources(void)
{
	size	i;

	for (i = 0; i < mcFingerprints.NumElements(); i++)
	{
		mcFingerprints.Get(i)->szLabel.Kill();
	}
	mcFingerprints.Kill();
	mcFingerprints.Init();
	mcSourceLines.Kill();
	mcSourceLines.Init();
	maszSourceFiles.Kill();
	maszSourceFiles.Init();
}


//////////////////////////////////////////////////////////////////////////
//
// How many bytes the section has (none if it is bss), whether they have been
// read or not.
//
//////////////////////////////////////////////////////////////////////////
size CAsm65Object::NumSectionBytes(size uiSection)
{
	SAsm65Section*	psSection;

	psSection = mcSections.Get(uiSection);
	return mszFile.Empty() ? psSection->cBytes.NumElements() : psSection->uiNumBytes;
}
#endif
