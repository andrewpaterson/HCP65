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
#ifndef __ASM_65_DEBUG_PROCESSOR_H__
#define __ASM_65_DEBUG_PROCESSOR_H__
#include "AssemblerLib/AsmDebugProcessor.h"


//The 65's processors, as their debug records number them (CAsmDebugRecords::GetProcessor).
enum EAsm65DebugProcessor
{
	ADP_None = ASM_DEBUG_NO_PROCESSOR,
	ADP_W65C816,
	ADP_65C64,
};


//The registers the records name (a frame's register, a saved register, the variables' base), by each processor's own
//names (CAsmDebugProcessor::GetRegisterName), S first for every processor (ASM_DEBUG_S).
enum EAsmW65C816DebugRegister
{
	AW65DR_S,
	AW65DR_D,
	AW65DR_C,
	AW65DR_X,
	AW65DR_Y,
	AW65DR_P,
	AW65DR_Count,
};


enum EAsm65C64DebugRegister
{
	A65DR_S,
	A65DR_V,
	A65DR_W,
	A65DR_A,
	A65DR_B,
	A65DR_X,
	A65DR_Y,
	A65DR_P,
	A65DR_Count,
};


//How a function is got to, so what is above S as it starts: where its caller goes on.  The same on both processors.
enum EAsm65DebugEntry
{
	ADE_Long,		//jsl: the return address less one, three bytes.
	ADE_Short,		//jsr: the return address less one, two bytes, in the function's own bank.
	ADE_Interrupt,	//An interrupt (or cop, brk): P, then the address it goes back to, three bytes.
	ADE_UserInterrupt,	//A kernel's interrupt (or call) from user mode: as ADE_Interrupt, its caller in user mode's memory.
	ADE_Count,
};


//A 65 processor as its debug records name it: its registers' names and sizes from tables, the entries shared.
class CAsm65DebugProcessor : public CAsmDebugProcessor
{
protected:
	EAsm65DebugProcessor	meProcessor;
	const char*				mszName;
	const char* const*		maszRegisters;
	const uint8*			mauiRegisterBytes;
	size					muiNumRegisters;

public:
							CAsm65DebugProcessor(EAsm65DebugProcessor eProcessor, const char* szName, const char* const* aszRegisters, const uint8* auiRegisterBytes, size uiNumRegisters);

	uint8					GetNumber(void) const override;
	const char*				GetName(void) const override;
	size					NumRegisters(void) const override;
	const char*				GetRegisterName(size uiRegister) const override;
	uint8					GetRegisterBytes(size uiRegister) const override;
	size					NumEntries(void) const override;
	const char*				GetEntryName(size uiEntry) const override;
};


const CAsmDebugProcessor*	Asm65DebugProcessor(uint8 uiProcessor);
const CAsmDebugProcessor*	Asm65DebugProcessorNamed(const char* szName);


#endif // __ASM_65_DEBUG_PROCESSOR_H__

