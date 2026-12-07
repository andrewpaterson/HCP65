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
#ifndef __ASM65_PROFILE_RECORDER_H__
#define __ASM65_PROFILE_RECORDER_H__
#include "BaseLib/ArrayTemplate.h"
#include "BaseLib/ArrayChars.h"
#include "Asm65LineTable.h"


#define ASM65_PROFILE_BANKS		256


class CAsm65Profile;
struct SAsm65FunctionProfile;
struct SAsm65LineProfile;


//One instruction run, as a recorder is given it: its address, the cycles it took, S and the frame register (the
//W65C816's D) before and after it, and what it does to the flow of the program and the frame, as it was before it
//ran (it may be code that changes).  Addresses are the program's: 24 bits of them are profiled.
struct SAsm65ProfileStep
{
	uint32	uiAddress;
	uint32	uiCycles;
	uint32	uiS;
	uint32	uiSAfter;
	uint16	uiFrame;
	uint16	uiFrameAfter;
	bool	bCall;			//It calls or jumps (to a function's start: a call of it).
	bool	bReturn;
	bool	bSetsFrame;
	bool	bFrameOperand;	//It reads or writes through the frame register.
};


//A function's code: its section in the linker's map.
struct SAsm65ProfileFunction
{
	uint32					uiStart;
	uint32					uiEnd;
	SAsm65FunctionProfile*	psProfile;
};


//A function being run: S as it was entered (S is below this while it runs), and which function it is.
struct SAsm65ProfileCall
{
	uint32	uiS;
	uint32	uiFunction;
	uint64	ulliStart;		//The cycles when it was entered.
	uint32	uiCallerLine;	//The line (in the line table) it was called from, or ASM65_PROFILE_NO_LINE.
};


//A run's calls of a function from a line (its call site), listed per function.
struct SAsm65ProfileCaller
{
	uint32	uiLine;
	int32	iNext;			//The function's next, or -1.
	uint64	ulliCalls;
	uint64	ulliCycles;
};


//One run of a linked program, counted into a profile (CAsm65Profile) an instruction at a time by whatever runs it:
//CAsm65Profile::Run's own core, or an emulator that steps its processor in its own loop.  Given the linker's map and
//the program's line table at Init, it is fed each instruction (Record) and adds what it counted to the profile at End.
class CAsm65ProfileRecorder
{
protected:
	CAsm65Profile*							mpcProfile;
	CAsm65LineTable*						mpcLines;
	CArrayTemplate<SAsm65ProfileFunction>	masFunctions;		//In address order.
	CArrayChars								maszLabels;			//Per function in masFunctions.
	CArrayTemplate<SAsm65ProfileCall>		masCalls;
	CArrayTemplate<SAsm65ProfileCaller>		masCallers;			//This run's call sites...
	CArrayTemplate<int32>					maiFirstCallers;	//...the first of each function's, or -1.
	CArrayTemplate<SAsm65LineProfile>		masRun;				//Per line in mpcLines, this run.
	uint32*									mauiDirectPageOwners;
	uint8*									mauiStarts;
	uint32*									mapuiBanks[ASM65_PROFILE_BANKS];	//Per address in a bank with lines: its line, or ASM65_PROFILE_NO_LINE.
	uint64									mulliCycles;		//Run so far.
	bool									mbPreviousCall;
	uint32									muiPreviousAddress;
	uint32									muiLastLine;

public:
	void	Init(CAsm65Profile* pcProfile, const char* szMap, CAsm65LineTable* pcLines, const char* szRegisterLetters);
	void	Kill(void);

	void	Record(SAsm65ProfileStep* psStep);
	void	End(void);

protected:
	uint32	Find(uint32 uiAddress);
	void	EndCall(SAsm65ProfileCall* psCall);
};


#endif // __ASM65_PROFILE_RECORDER_H__

