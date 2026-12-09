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
#include "BaseLib/StringHelper.h"
#include "Asm65DebugProcessor.h"


//The registers' names, as the debug directives write them, in EAsmW65C816DebugRegister's and EAsm65C64DebugRegister's
//orders, and their widths in bytes; the kinds of entry's names, in EAsm65DebugEntry's order.
static const char* const	gaszAsmW65C816DebugRegisters[AW65DR_Count] = { "S", "D", "C", "X", "Y", "P" };
static const uint8			gauiAsmW65C816DebugRegisterBytes[AW65DR_Count] = { 2, 2, 2, 2, 2, 1 };
static const char* const	gaszAsm65C64DebugRegisters[A65DR_Count] = { "S", "V", "W", "A", "B", "X", "Y", "P" };
static const uint8			gauiAsm65C64DebugRegisterBytes[A65DR_Count] = { 4, 4, 4, 8, 8, 8, 8, 2 };
static const char* const	gaszAsm65DebugEntries[ADE_Count] = { "long", "short", "interrupt", "userinterrupt" };

static const CAsm65DebugProcessor	gcAsmW65C816DebugProcessor(ADP_W65C816, "W65C816", gaszAsmW65C816DebugRegisters, gauiAsmW65C816DebugRegisterBytes, AW65DR_Count);
static const CAsm65DebugProcessor	gcAsm65C64DebugProcessor(ADP_65C64, "65C64", gaszAsm65C64DebugRegisters, gauiAsm65C64DebugRegisterBytes, A65DR_Count);


//////////////////////////////////////////////////////////////////////////
//
// A processor with uiNumRegisters registers, their names and sizes the
// tables', named szName as an emulator names it.
//
//////////////////////////////////////////////////////////////////////////
CAsm65DebugProcessor::CAsm65DebugProcessor(EAsm65DebugProcessor eProcessor, const char* szName, const char* const* aszRegisters, const uint8* auiRegisterBytes, size uiNumRegisters)
{
	meProcessor = eProcessor;
	mszName = szName;
	maszRegisters = aszRegisters;
	mauiRegisterBytes = auiRegisterBytes;
	muiNumRegisters = uiNumRegisters;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8 CAsm65DebugProcessor::GetNumber(void) const { return (uint8)meProcessor; }
const char* CAsm65DebugProcessor::GetName(void) const { return mszName; }
size CAsm65DebugProcessor::NumRegisters(void) const { return muiNumRegisters; }
size CAsm65DebugProcessor::NumEntries(void) const { return ADE_Count; }


//////////////////////////////////////////////////////////////////////////
//
// The register's name, NULL past the last.
//
//////////////////////////////////////////////////////////////////////////
const char* CAsm65DebugProcessor::GetRegisterName(size uiRegister) const
{
	return (uiRegister < muiNumRegisters) ? maszRegisters[uiRegister] : NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// How many bytes the register is, as it is saved; 0 past the last.
//
//////////////////////////////////////////////////////////////////////////
uint8 CAsm65DebugProcessor::GetRegisterBytes(size uiRegister) const
{
	return (uiRegister < muiNumRegisters) ? mauiRegisterBytes[uiRegister] : 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The kind of entry's name, NULL past the last.
//
//////////////////////////////////////////////////////////////////////////
const char* CAsm65DebugProcessor::GetEntryName(size uiEntry) const
{
	return (uiEntry < ADE_Count) ? gaszAsm65DebugEntries[uiEntry] : NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The description of the processor records number uiProcessor, NULL for
// none (ADP_None) or one that isn't the 65's.
//
//////////////////////////////////////////////////////////////////////////
const CAsmDebugProcessor* Asm65DebugProcessor(uint8 uiProcessor)
{
	switch (uiProcessor)
	{
	case ADP_W65C816:	return &gcAsmW65C816DebugProcessor;
	case ADP_65C64:		return &gcAsm65C64DebugProcessor;
	default:			return NULL;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The description of the processor an emulator names szName ("W65C816",
// "65C64"), NULL for one with no debug records.
//
//////////////////////////////////////////////////////////////////////////
const CAsmDebugProcessor* Asm65DebugProcessorNamed(const char* szName)
{
	if (StringCompare(szName, gcAsmW65C816DebugProcessor.GetName()) == 0)
	{
		return &gcAsmW65C816DebugProcessor;
	}
	if (StringCompare(szName, gcAsm65C64DebugProcessor.GetName()) == 0)
	{
		return &gcAsm65C64DebugProcessor;
	}
	return NULL;
}

