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
#ifndef __ASM65_IMAGE_H__
#define __ASM65_IMAGE_H__
#include "BaseLib/Chars.h"
#include "BaseLib/ArrayTemplate.h"
#include "BaseLib/ArrayChars.h"
#include "Asm65Output.h"
#include "Asm65Module.h"


//Where the code linked at uiStart up to uiEnd goes in the image: at uiOffset.
struct SAsm65ImageRegion
{
	uint32	uiStart;
	uint32	uiEnd;
	uint32	uiOffset;
};


typedef CArrayTemplate<SAsm65ImageRegion>	CArrayAsm65ImageRegions;


//A linked program as a file of a fixed size: a ROM, or anything else loaded whole.  Each segment the linker output
//goes where its region says; bytes nothing goes in are the fill (erased flash is $FF).  A segment not wholly inside
//one region is an error, and so is a region that doesn't fit in the size.  The limit is the highest address the linker
//may place anything at (CCPP65Builder::SetLimit, zero for none) and the load address is where a debugger writes the
//image.  The text address, if not zero, is where the linker starts placing code (CAsm65Linker::SetAddress(ASK65_Text)),
//for an image that doesn't run from $10000.  A build configuration describes one as
//
//	<Image File="Boot.rom" Size="0x80000" Fill="0xFF" Limit="0x60000" Load="0x0" Text="0x40000">
//		<Region Start="0xFF00" End="0x10000" Offset="0xFF00"/>
//		<Region Start="0x40000" End="0x60000" Offset="0x40000"/>
//	</Image>
//
//with numbers in hexadecimal (0x) or decimal.
//
//An image may have late code (CAsm65Linker::SetLate): the program loads it itself, from a file of its own written
//beside the image, holding the bytes from the late region's start to the end of the late code.
//
//	<Late File="OS2.SYS" Start="0x70000" End="0x7F000">
//		<Entry Name="_KernalLate"/>
//	</Late>
//
//and seldom code (CAsm65Linker::SetSeldom): a module the program loads itself anywhere in main memory, from a file
//of its own written beside the image (CAsm65Module::MakeSeldom), with what only its entries lead to.  A forbidden root
//is one whose reach must not be seldom code (an interrupt handler).
//
//	<Seldom File="OS3.SYS">
//		<Entry Name="_KernalCallProgram"/>
//		<Forbidden Name="_KernalIrq"/>
//	</Seldom>
//
//and a hex file (SetHex): the image again as Intel hex, at its load address, for a ROM programmer.
class CAsm65Image
{
protected:
	CChars						mszFile;
	uint32						muiSize;
	uint8						muiFill;
	uint32						muiLimit;
	uint32						muiLoad;
	uint32						muiText;
	CArrayAsm65ImageRegions		masRegions;
	uint8*						mpuiImage;
	CChars						mszLateFile;		//Empty: no late code.
	uint32						muiLateStart;
	uint32						muiLateEnd;
	CArrayChars					maszLateEntries;
	uint8*						mpuiLate;
	uint32						muiLateSize;
	CChars						mszSeldomFile;		//Empty: no seldom code.
	CArrayChars					maszSeldomEntries;
	CArrayChars					maszSeldomForbidden;
	CAsm65Module				mcSeldom;
	bool						mbSeldomMade;
	CChars						mszHexFile;			//Empty: no hex file.

public:
	void				Init(void);
	void				Init(const char* szFile, uint32 uiSize, uint8 uiFill, uint32 uiLimit, uint32 uiLoad);
	void				Kill(void);

	void				AddRegion(uint32 uiStart, uint32 uiEnd, uint32 uiOffset);
	void				SetText(uint32 uiText);
	void				SetLate(const char* szFile, uint32 uiStart, uint32 uiEnd);
	void				AddLateEntry(const char* szName);
	void				SetSeldom(const char* szFile);
	void				AddSeldomEntry(const char* szName);
	void				AddSeldomForbidden(const char* szName);
	void				SetHex(const char* szFile);

	bool				Make(CAsm65Output* pcOutput, CChars* pszErrors);
	bool				MakeSeldom(CAsm65Linker* pcLinker, CChars* pszErrors);
	bool				Write(const char* szFilename);
	void				LatePath(const char* szFilename, CChars* pszDest);
	void				SeldomPath(const char* szFilename, CChars* pszDest);
	void				HexPath(const char* szFilename, CChars* pszDest);

	const char*			GetFile(void) const;
	uint32				GetSize(void) const;
	uint8				GetFill(void) const;
	uint32				GetLimit(void) const;
	uint32				GetLoad(void) const;
	uint32				GetText(void) const;
	size				NumRegions(void) const;
	SAsm65ImageRegion*	GetRegion(size uiIndex);
	uint8*				GetImage(void) const;
	bool				HasLate(void) const;
	const char*			GetLateFile(void) const;
	uint32				GetLateStart(void) const;
	uint32				GetLateEnd(void) const;
	size				NumLateEntries(void) const;
	const char*			GetLateEntry(size uiIndex);
	uint8*				GetLate(void) const;
	uint32				GetLateSize(void) const;
	bool				HasSeldom(void) const;
	const char*			GetSeldomFile(void) const;
	size				NumSeldomEntries(void) const;
	const char*			GetSeldomEntry(size uiIndex);
	size				NumSeldomForbidden(void) const;
	const char*			GetSeldomForbidden(size uiIndex);
	CAsm65Module*		GetSeldom(void);
	bool				HasHex(void) const;
	const char*			GetHexFile(void) const;

protected:
	SAsm65ImageRegion*	FindRegion(uint32 uiStart, uint32 uiEnd);
	bool				CheckRegions(CChars* pszErrors);
	void				BesidePath(const char* szFilename, const char* szFile, CChars* pszDest);
};


#endif // __ASM65_IMAGE_H__

