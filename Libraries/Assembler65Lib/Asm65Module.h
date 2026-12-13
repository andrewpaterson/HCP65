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
#ifndef __ASM65_MODULE_H__
#define __ASM65_MODULE_H__
#include "BaseLib/Chars.h"
#include "BaseLib/ArrayUint8.h"
#include "Asm65Output.h"
#include "Asm65Linker.h"


#define ASM65_MODULE_SECTION		"module"
#define ASM65_MODULE_INIT_START		"__init_start"	//The table of routines that construct the module's globals,
#define ASM65_MODULE_INIT_END		"__init_end"	//a 4 byte address each, which the loader calls in order.
#define ASM65_MODULE_MAX_SIZE		0x10000			//A module is kept in one bank.


//A relocatable link (CAsm65Linker::SetRelocatable) as a file a loader can put anywhere in one bank (an HCP65 kernal
//driver): a CAsm65Object (as CAsm65Object::Write writes it) with one section, ASM65_MODULE_SECTION, holding the link's
//bytes from its text to the end of its data, its size taking in its bss (which the loader clears).
//
//Its relocations are the link's fixups, all in that section: a target section of 0 is the section's own address
//plus the addend; a target symbol is an import, a name the loader finds (the kernal's exports), plus the addend.
//Its global symbols are offsets in the section: the entry, ASM65_MODULE_INIT_START and ASM65_MODULE_INIT_END.  The
//section starts at the link's __text_start (GetBase, once Made), which a debugger takes from the link's addresses
//and adds where the loader put it.  The limit is the highest address the linker may place anything at
//(CCPP65Builder::SetLimit, zero for none).  A build configuration describes one as
//
//	<Module File="UART.DRV" Entry="_KernalCreateDriver" Limit="0x20000"/>
//
//with numbers in hexadecimal (0x) or decimal.
//
//A link's seldom code (CAsm65Linker::SetSeldom, MakeSeldom) is a module too: its section is the seldom code linked from
//address 0 (the base is 0) and may be more than a bank, it has no symbols and its relocations are all of its own places
//(a target section of 0, the place's offset as the addend).  The loader puts it at the start of a bank.
class CAsm65Module
{
protected:
	CChars		mszFile;
	CChars		mszEntry;
	uint32		muiLimit;
	uint32		muiBase;
	CArrayUint8	macBytes;

public:
	void		Init(void);
	void		Init(const char* szFile, const char* szEntry, uint32 uiLimit);
	void		Kill(void);

	bool		Make(CAsm65Output* pcOutput, CAsm65Linker* pcLinker, CChars* pszErrors);
	bool		MakeSeldom(CAsm65Linker* pcLinker, CChars* pszErrors);
	bool		Write(const char* szFilename);

	const char*	GetFile(void) const;
	const char*	GetEntry(void) const;
	uint32		GetLimit(void) const;
	uint32		GetBase(void) const;
	uint8*		GetBytes(void) const;
	size		GetSize(void) const;

protected:
	bool		WriteModule(CAsm65Object* pcObject, CChars* pszErrors);
};


//Whether szFilename is a module (a driver, a link's seldom code): an object of one section, ASM65_MODULE_SECTION.  A
//debugger reading a card's line tables takes a module's as moved to where the loader put it, an image's as it is.
bool	Asm65IsModuleFile(const char* szFilename);


#endif // __ASM65_MODULE_H__
