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
#ifndef __ASM65_COPROCESSOR_H__
#define __ASM65_COPROCESSOR_H__
#include "BaseLib/Chars.h"
#include "BaseLib/ArrayUint8.h"
#include "BaseLib/XMLWriter.h"
#include "BaseLib/MarkupTag.h"
#include "Asm65Output.h"
#include "Asm65Linker.h"


//A linked program for a processor of its own with a fixed address space (an HCP65 Coprocessor Board's W65C816, whose
//1MB is all it sees): an absolute link written as a CAsm65Executable is (CAsm65Executable::MakeAbsolute), one section
//at each linked segment's address, none relocated, a bss section of no bytes (__bss_start to __bss_end) that the loader
//clears, and the entry (the linked address of the Entry symbol) as an absolute global.  The addresses are the
//processor's own, so whatever loads it writes each section where it says.  The limit is the size of the address space:
//the linker places nothing at or above it (CCPP65Builder::SetLimit) and Make refuses a segment or bss that goes past it
//(a section placed with at).  A build configuration describes one as
//
//	<Coprocessor File="matrix.cop" Entry="CoprocStart" Limit="0x100000"/>
//
//with numbers in hexadecimal (0x) or decimal.  A program that defines ASM65_COPROCESSOR_TABLES_SYMBOL (CoprocLib's
//CoprocMathTables.asm: the maths tables are copied there when it is loaded) must end below it too.
#define ASM65_COPROCESSOR_TABLES_SYMBOL	"CoprocTablesStart"


class CAsm65Coprocessor
{
protected:
	CChars		mszFile;
	CChars		mszEntry;
	uint32		muiLimit;
	CArrayUint8	macBytes;

public:
	void		Init(void);
	void		Init(const char* szFile, const char* szEntry, uint32 uiLimit);
	void		Kill(void);

	void		SaveXML(CXMLWriter* pcWriter);
	bool		LoadXML(CMarkupTag* pcTag);

	bool		Make(CAsm65Output* pcOutput, CAsm65Linker* pcLinker, CChars* pszErrors);
	bool		Write(const char* szFilename);

	const char*	GetFile(void) const;
	const char*	GetEntry(void) const;
	uint32		GetLimit(void) const;
	uint8*		GetBytes(void) const;
	size		GetSize(void) const;

protected:
	bool		CheckTables(CAsm65Linker* pcLinker, CChars* pszErrors);
};


#endif // __ASM65_COPROCESSOR_H__

