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
#ifndef __ASM65_PROFILE_COUNTER_H__
#define __ASM65_PROFILE_COUNTER_H__
#include "BaseLib/ArrayTemplate.h"
#include "BaseLib/FileReader.h"
#include "BaseLib/FileWriter.h"
#include "Asm65Profile.h"


#define ASM65_PROFILE_BANKS				256
#define ASM65_PROFILE_ADDRESSES			0x1000000
#define ASM65_PROFILE_NO_FUNCTION		0xFFFFFFFF
#define ASM65_PROFILE_NO_LINE			0xFFFFFFFF
#define ASM65_PROFILE_START				1		//An address that starts a call of its function (a function's start, another global label in it).
#define ASM65_PROFILE_REGISTER_ENTRY	2		//A function's register argument entry, after its stack argument stub.


//One instruction run, as a counter is given it: its address, the cycles it took, S and the frame register (the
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


//A function's code: from its start to before its end.
struct SAsm65ProfileRange
{
	uint32	uiStart;
	uint32	uiEnd;
};


//An address in a function, other than its start, that starts a call of it: ASM65_PROFILE_START (another global
//label: an assembly section's other entries) or ASM65_PROFILE_REGISTER_ENTRY.
struct SAsm65ProfileEntry
{
	uint32	uiAddress;
	uint32	uiKind;
};


//Where a line of the line table starts: its code runs to the next line's.  Code of line 0 (none) isn't counted.
struct SAsm65ProfileLineStart
{
	uint32	uiAddress;
	uint32	uiCounted;
};


//What a counter is told of a program: its functions' code (in address order: a function is its index), the other
//addresses that start a call of one, and where each line of its line table starts (a line is its index).  Made from
//the linker's map and the line table (CAsm65ProfileRecorder), and sent to an emulator to count the program where it
//runs (Write and Read; Move to where it was loaded).  A program among other code it doesn't own (a driver among the
//kernal's, counted in kernel mode) gives its code's range (msCode): only steps in it are counted.
class CAsm65ProfileProgram
{
public:
	CArrayTemplate<SAsm65ProfileRange>		masFunctions;
	CArrayTemplate<SAsm65ProfileEntry>		masEntries;
	CArrayTemplate<SAsm65ProfileLineStart>	masLines;
	SAsm65ProfileRange						msCode;			//The only code counted; both 0 for every step.

	void	Init(void);
	void	Kill(void);

	uint32	Find(uint32 uiAddress);
	void	Move(uint32 uiOffset);
	bool	Write(CFileWriter* pcFile);
	bool	Read(CFileReader* pcFile);
};


//What a run did in a function (by its index): its calls, the instructions with a direct page operand run on its
//frame, the cycles in its calls with everything they called (one made while it was running is in the call it was
//made in) and whether one was made while it was running.
struct SAsm65ProfileFunctionCounts
{
	uint64	ulliCalls;
	uint64	ulliDirectPage;
	uint64	ulliTotalCycles;
	uint32	uiRecursive;
};


//A run's calls of a function from a line (its call site) and the cycles in them.
struct SAsm65ProfileCaller
{
	uint32	uiFunction;
	uint32	uiLine;
	int32	iNext;			//The function's next while counting, or -1.
	uint64	ulliCalls;
	uint64	ulliCycles;
};


//A node of a run's call tree (as CAsm65Profile's, by function index): node 0 is the root, no function's; a node's
//parent is before it.
struct SAsm65ProfileNode
{
	uint32	uiFunction;
	int32	iParent;
	int32	iFirstChild;	//While counting, -1 for none.
	int32	iNext;
	int32	iLastFound;
	uint64	ulliCalls;
	uint64	ulliCycles;
	uint64	ulliOwnCycles;
};


//What a counter counted of a run of a program (CAsm65ProfileProgram), by its functions' and lines' indices: what an
//emulator sends back to be made into a profile (CAsm65ProfileRecorder::AddCounts).
class CAsm65ProfileCounts
{
public:
	uint64										mulliCycles;
	CArrayTemplate<SAsm65ProfileFunctionCounts>	masFunctions;
	CArrayTemplate<SAsm65LineProfile>			masLines;
	CArrayTemplate<SAsm65ProfileCaller>			masCallers;
	CArrayTemplate<SAsm65ProfileNode>			masNodes;

	void	Init(void);
	void	Init(size uiFunctions, size uiLines);
	void	Kill(void);

	bool	Write(CFileWriter* pcFile);
	bool	Read(CFileReader* pcFile);
	bool	Fits(CAsm65ProfileProgram* pcProgram);
};


//A function being run: S as it was entered (S is below this while it runs), and which function it is.
struct SAsm65ProfileCall
{
	uint32	uiS;
	uint32	uiFunction;
	uint64	ulliStart;		//The cycles when it was entered.
	uint32	uiCallerLine;	//The line it was called from, or ASM65_PROFILE_NO_LINE.
	uint32	uiNode;			//Its node in the call tree.
	bool	bOuter;			//It wasn't already running: its cycles go to its function's and its node's.
};


//Counts a run of a program (CAsm65ProfileProgram) an instruction at a time (Record) into its counts
//(CAsm65ProfileCounts), by function and line: whatever runs the program feeds it, CAsm65Profile::Run's own core or
//an emulator in its own loop.  End closes the calls still running.
class CAsm65ProfileCounter
{
protected:
	CAsm65ProfileProgram*				mpcProgram;
	CAsm65ProfileCounts*				mpcCounts;
	CArrayTemplate<SAsm65ProfileCall>	masCalls;
	CArrayTemplate<int32>				maiFirstCallers;	//Each function's first call site in the counts' callers, or -1.
	uint32*								mauiDirectPageOwners;
	uint8*								mauiStarts;
	uint32*								mapuiBanks[ASM65_PROFILE_BANKS];	//Per address in a bank with lines: its line, or ASM65_PROFILE_NO_LINE.
	bool								mbPreviousCall;
	uint32								muiPreviousAddress;
	uint32								muiLastLine;

public:
	void	Init(CAsm65ProfileProgram* pcProgram, CAsm65ProfileCounts* pcCounts);
	void	Kill(void);

	void	Record(SAsm65ProfileStep* psStep);
	void	End(void);

protected:
	uint32	Find(uint32 uiAddress);
	void	EndCall(SAsm65ProfileCall* psCall);
	void	EndCallTotals(SAsm65ProfileCall* psCall);
	uint32	TreeChild(uint32 uiParent, uint32 uiFunction);
};


//The flags of the W65C816's instruction whose opcode is uiOpcode, and the 65C64's whose first word is uiWord, as a
//counter takes them (bCall, bReturn, bSetsFrame, bFrameOperand).
void Asm65ProfileStepW65C816(uint8 uiOpcode, SAsm65ProfileStep* psStep);
void Asm65ProfileStep65C64(uint16 uiWord, SAsm65ProfileStep* psStep);


#endif // __ASM65_PROFILE_COUNTER_H__

