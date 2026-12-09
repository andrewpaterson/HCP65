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
#include "BaseLib/StringHelper.h"
#include "Asm65Attributes.h"
#include "Asm65Object.h"
#include "Asm65Executable.h"
#include "Asm65Coprocessor.h"


#define ASM65_COPROCESSOR_TAG		"Coprocessor"
#define ASM65_COPROCESSOR_FILE		"File"
#define ASM65_COPROCESSOR_ENTRY		"Entry"
#define ASM65_COPROCESSOR_LIMIT		"Limit"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Coprocessor::Init(void)
{
	Init("", "", 0);
}


//////////////////////////////////////////////////////////////////////////
//
// The program szFile; szEntry is where the processor starts it.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Coprocessor::Init(const char* szFile, const char* szEntry, uint32 uiLimit)
{
	mszFile.Init(szFile);
	mszEntry.Init(szEntry);
	muiLimit = uiLimit;
	macBytes.Init();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Coprocessor::Kill(void)
{
	macBytes.Kill();
	mszEntry.Kill();
	mszFile.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Coprocessor::SaveXML(CXMLWriter* pcWriter)
{
	pcWriter->Begin(ASM65_COPROCESSOR_TAG);
	pcWriter->Attribute(ASM65_COPROCESSOR_FILE, mszFile.Text());
	pcWriter->Attribute(ASM65_COPROCESSOR_ENTRY, mszEntry.Text());
	Asm65WriteHexAttribute(pcWriter, ASM65_COPROCESSOR_LIMIT, muiLimit);
	pcWriter->End();
}


//////////////////////////////////////////////////////////////////////////
//
// False if pcTag isn't a coprocessor program with a file and an entry.
// Limit (default none) may be left out.  Call it on one just Init'ed.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Coprocessor::LoadXML(CMarkupTag* pcTag)
{
	char*	szFile;
	char*	szEntry;

	if (StringCompare(pcTag->GetName(), ASM65_COPROCESSOR_TAG) != 0)
	{
		return false;
	}
	szFile = pcTag->GetStringAttribute(ASM65_COPROCESSOR_FILE);
	szEntry = pcTag->GetStringAttribute(ASM65_COPROCESSOR_ENTRY);
	if (!szFile || (szFile[0] == '\0') || !szEntry || (szEntry[0] == '\0'))
	{
		return false;
	}
	mszFile.Set(szFile);
	mszEntry.Set(szEntry);

	muiLimit = 0;
	if (pcTag->GetStringAttribute(ASM65_COPROCESSOR_LIMIT))
	{
		return Asm65ReadUint32Attribute(pcTag, ASM65_COPROCESSOR_LIMIT, &muiLimit);
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A program that uses the maths tables (CoprocLib's CoprocMathTables.asm
// defines ASM65_COPROCESSOR_TABLES_SYMBOL, where they are copied to when
// it is loaded) must end below them: false, with why appended to
// pszErrors, if its code, data or bss reach them (its end, __end).
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Coprocessor::CheckTables(CAsm65Linker* pcLinker, CChars* pszErrors)
{
	int64	lliTables;
	int64	lliEnd;
	char	szLine[128];

	if (!pcLinker->GetSymbol(ASM65_COPROCESSOR_TABLES_SYMBOL, &lliTables) || !pcLinker->GetSymbol("__end", &lliEnd) || (lliEnd <= lliTables))
	{
		return true;
	}
	snprintf(szLine, sizeof(szLine), "The program ends at $%06X, past the maths tables at $%06X.\n", (unsigned int)lliEnd, (unsigned int)lliTables);
	pszErrors->Append(szLine);
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The program of pcOutput's segments, with the entry and bss from
// pcLinker's symbols (GetBytes).  False, with why appended to pszErrors,
// if the entry isn't there, anything is at or past the limit, or it can't
// be written.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Coprocessor::Make(CAsm65Output* pcOutput, CAsm65Linker* pcLinker, CChars* pszErrors)
{
	SAsm65Segment*	psSegment;
	int64			lliBssStart;
	int64			lliBssEnd;
	char			szLine[128];
	size			i;
	bool			bResult;

	macBytes.Kill();
	macBytes.Init();
	if (!CheckTables(pcLinker, pszErrors))
	{
		return false;
	}
	if (muiLimit != 0)
	{
		bResult = true;
		for (i = 0; i < pcOutput->NumSegments(); i++)
		{
			psSegment = pcOutput->GetSegment(i);
			if (psSegment->uiAddress + (uint64)psSegment->cBytes.NumElements() > muiLimit)
			{
				snprintf(szLine, sizeof(szLine), "The segment at $%06X goes past the coprocessor's $%06X bytes.\n", (unsigned int)psSegment->uiAddress, (unsigned int)muiLimit);
				pszErrors->Append(szLine);
				bResult = false;
			}
		}
		if (pcLinker->GetSymbol("__bss_start", &lliBssStart) && pcLinker->GetSymbol("__bss_end", &lliBssEnd) && (lliBssEnd > (int64)muiLimit))
		{
			snprintf(szLine, sizeof(szLine), "bss goes past the coprocessor's $%06X bytes.\n", (unsigned int)muiLimit);
			pszErrors->Append(szLine);
			bResult = false;
		}
		if (!bResult)
		{
			return false;
		}
	}
	return CAsm65Executable::MakeAbsolute(pcOutput, pcLinker, mszEntry.Text(), NULL, NULL, &macBytes, "coprocessor program", pszErrors);
}


//////////////////////////////////////////////////////////////////////////
//
// The program Made, to szFilename.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Coprocessor::Write(const char* szFilename)
{
	return Asm65WriteFile(szFilename, &macBytes);
}


const char* CAsm65Coprocessor::GetFile(void) const	{ return mszFile.Text(); }
const char* CAsm65Coprocessor::GetEntry(void) const	{ return mszEntry.Text(); }
uint32 CAsm65Coprocessor::GetLimit(void) const		{ return muiLimit; }
uint8* CAsm65Coprocessor::GetBytes(void) const		{ return macBytes.GetData(); }
size CAsm65Coprocessor::GetSize(void) const			{ return macBytes.NumElements(); }
