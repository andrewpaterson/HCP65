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
#include "BaseLib/StringHelper.h"
#include "Asm65Attributes.h"
#include "Asm65Object.h"
#include "Asm65Executable.h"


#define ASM65_EXECUTABLE_TAG			"Executable"
#define ASM65_EXECUTABLE_FILE			"File"
#define ASM65_EXECUTABLE_ENTRY			"Entry"
#define ASM65_EXECUTABLE_LIMIT			"Limit"
#define ASM65_EXECUTABLE_SYMBOL_TAG		"Symbol"
#define ASM65_EXECUTABLE_SYMBOL_NAME	"Name"
#define ASM65_EXECUTABLE_SYMBOL_VALUE	"Value"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Executable::Init(void)
{
	Init("", "", 0);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Executable::Init(const char* szFile, const char* szEntry, uint32 uiLimit)
{
	mszFile.Init(szFile);
	mszEntry.Init(szEntry);
	muiLimit = uiLimit;
	maszSymbols.Init();
	maiValues.Init();
	macBytes.Init();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Executable::Kill(void)
{
	macBytes.Kill();
	maiValues.Kill();
	maszSymbols.Kill();
	mszEntry.Kill();
	mszFile.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// An absolute global the executable has, with its value.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Executable::AddSymbol(const char* szName, int64 iValue)
{
	maszSymbols.Add(szName);
	*maiValues.Add() = iValue;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Executable::SaveXML(CXMLWriter* pcWriter)
{
	size	i;

	pcWriter->Begin(ASM65_EXECUTABLE_TAG);
	pcWriter->Attribute(ASM65_EXECUTABLE_FILE, mszFile.Text());
	pcWriter->Attribute(ASM65_EXECUTABLE_ENTRY, mszEntry.Text());
	Asm65WriteHexAttribute(pcWriter, ASM65_EXECUTABLE_LIMIT, muiLimit);
	for (i = 0; i < maszSymbols.NumElements(); i++)
	{
		pcWriter->Begin(ASM65_EXECUTABLE_SYMBOL_TAG);
		pcWriter->Attribute(ASM65_EXECUTABLE_SYMBOL_NAME, maszSymbols.GetText(i));
		Asm65WriteHexAttribute(pcWriter, ASM65_EXECUTABLE_SYMBOL_VALUE, *maiValues.Get(i));
		pcWriter->End();
	}
	pcWriter->End();
}


//////////////////////////////////////////////////////////////////////////
//
// False if pcTag isn't an executable with a file and an entry, or a
// symbol hasn't a name and a value.  Limit (default none) may be left
// out.  Call it on an executable just Init'ed.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Executable::LoadXML(CMarkupTag* pcTag)
{
	char*			szFile;
	char*			szEntry;
	char*			szName;
	int64			iValue;
	CMarkupTag*		pcSymbol;
	STagIterator	sIterator;

	if (StringCompare(pcTag->GetName(), ASM65_EXECUTABLE_TAG) != 0)
	{
		return false;
	}
	szFile = pcTag->GetStringAttribute(ASM65_EXECUTABLE_FILE);
	szEntry = pcTag->GetStringAttribute(ASM65_EXECUTABLE_ENTRY);
	if (!szFile || (szFile[0] == '\0') || !szEntry || (szEntry[0] == '\0'))
	{
		return false;
	}
	mszFile.Set(szFile);
	mszEntry.Set(szEntry);

	muiLimit = 0;
	if (pcTag->GetStringAttribute(ASM65_EXECUTABLE_LIMIT))
	{
		if (!Asm65ReadUint32Attribute(pcTag, ASM65_EXECUTABLE_LIMIT, &muiLimit))
		{
			return false;
		}
	}

	maszSymbols.Kill();
	maszSymbols.Init();
	maiValues.Kill();
	maiValues.Init();
	for (pcSymbol = pcTag->GetTag(ASM65_EXECUTABLE_SYMBOL_TAG, &sIterator); pcSymbol; pcSymbol = pcTag->GetNextTag(&sIterator))
	{
		szName = pcSymbol->GetStringAttribute(ASM65_EXECUTABLE_SYMBOL_NAME);
		if (!szName || (szName[0] == '\0') || !Asm65ReadNumberAttribute(pcSymbol, ASM65_EXECUTABLE_SYMBOL_VALUE, &iValue))
		{
			return false;
		}
		AddSymbol(szName, iValue);
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The executable of pcOutput's segments, with the entry and bss from
// pcLinker's symbols (GetBytes).  False, with why appended to pszErrors,
// if the entry isn't there or it can't be written.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Executable::Make(CAsm65Output* pcOutput, CAsm65Linker* pcLinker, CChars* pszErrors)
{
	return MakeAbsolute(pcOutput, pcLinker, mszEntry.Text(), &maszSymbols, &maiValues, &macBytes, "executable", pszErrors);
}


//////////////////////////////////////////////////////////////////////////
//
// An absolute link's object (an executable's, a coprocessor program's) in
// pacBytes: a section at each of pcOutput's segments' addresses, bss as
// a section of no bytes, and absolute globals, szEntry's linked address
// and aszSymbols with their aiValues (either may be NULL for none).
// False, with why appended to pszErrors (szWhat names what it is), if the
// entry isn't there or it can't be written.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Executable::MakeAbsolute(CAsm65Output* pcOutput, CAsm65Linker* pcLinker, const char* szEntry, CArrayChars* paszSymbols, CArrayAsm65ExecutableValues* paiValues, CArrayUint8* pacBytes, const char* szWhat, CChars* pszErrors)
{
	CAsm65Object		cObject;
	SAsm65Segment*		psSegment;
	SAsm65Section*		psSection;
	SAsm65ObjectSymbol*	psSymbol;
	CChars				szName;
	int64				lliEntry;
	int64				lliBssStart;
	int64				lliBssEnd;
	uint32				uiSection;
	uint32				uiSymbol;
	size				i;
	bool				bResult;

	pacBytes->Kill();
	pacBytes->Init();
	if (!pcLinker->GetSymbol(szEntry, &lliEntry))
	{
		pcLinker->DescribeMissing("The entry", szEntry, pszErrors);
		return false;
	}

	cObject.Init("Executable");
	for (i = 0; i < pcOutput->NumSegments(); i++)
	{
		psSegment = pcOutput->GetSegment(i);
		szName.Init("segment");
		szName.Append((int)i);
		uiSection = cObject.AddSection(szName.Text(), "", ASK65_Data);
		szName.Kill();
		psSection = cObject.GetSection(uiSection);
		psSection->bAt = true;
		psSection->uiAt = psSegment->uiAddress;
		psSection->bKeep = true;
		psSection->uiSize = (uint32)psSegment->cBytes.NumElements();
		psSection->cBytes.Resize(psSegment->cBytes.NumElements());
		memcpy(psSection->cBytes.GetData(), psSegment->cBytes.GetData(), psSegment->cBytes.NumElements());
	}
	//bss has no bytes: a section of its size and no bytes, which the loader clears.
	if (pcLinker->GetSymbol("__bss_start", &lliBssStart) && pcLinker->GetSymbol("__bss_end", &lliBssEnd) && (lliBssEnd > lliBssStart))
	{
		uiSection = cObject.AddSection("bss", "", ASK65_Bss);
		psSection = cObject.GetSection(uiSection);
		psSection->bAt = true;
		psSection->uiAt = (uint32)lliBssStart;
		psSection->bKeep = true;
		psSection->uiSize = (uint32)(lliBssEnd - lliBssStart);
	}

	uiSymbol = cObject.PutSymbol(szEntry);
	psSymbol = cObject.GetSymbol(uiSymbol);
	psSymbol->iSection = -1;
	psSymbol->iValue = lliEntry;
	psSymbol->eBinding = AB65_Global;

	for (i = 0; paszSymbols && (i < paszSymbols->NumElements()); i++)
	{
		uiSymbol = cObject.PutSymbol(paszSymbols->GetText(i));
		psSymbol = cObject.GetSymbol(uiSymbol);
		psSymbol->iSection = -1;
		psSymbol->iValue = *paiValues->Get(i);
		psSymbol->eBinding = AB65_Global;
	}

	bResult = cObject.WriteBytes(pacBytes);
	if (!bResult)
	{
		pszErrors->Append("Could not write the ")->Append(szWhat)->Append(".\n");
	}
	cObject.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The executable Made, to szFilename.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Executable::Write(const char* szFilename)
{
	return Asm65WriteFile(szFilename, &macBytes);
}


const char* CAsm65Executable::GetFile(void) const					{ return mszFile.Text(); }
const char* CAsm65Executable::GetEntry(void) const					{ return mszEntry.Text(); }
uint32 CAsm65Executable::GetLimit(void) const						{ return muiLimit; }
size CAsm65Executable::NumSymbols(void) const						{ return maszSymbols.NumElements(); }
char* CAsm65Executable::GetSymbolName(size uiIndex)			{ return maszSymbols.GetText(uiIndex); }
int64 CAsm65Executable::GetSymbolValue(size uiIndex)		{ return *maiValues.Get(uiIndex); }
uint8* CAsm65Executable::GetBytes(void) const						{ return macBytes.GetData(); }
size CAsm65Executable::GetSize(void) const						{ return macBytes.NumElements(); }

