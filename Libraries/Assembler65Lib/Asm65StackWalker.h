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
#ifndef __ASM65_STACK_WALKER_H__
#define __ASM65_STACK_WALKER_H__
#include "BaseLib/ArrayTemplate.h"
#include "AssemblerLib/AsmStackFrame.h"
#include "Asm65DebugProcessor.h"


//The memory of a processor that has stopped, as a stack walker reads it: its code and its stacks.
class CAsm65StackMemory
{
public:
	virtual bool	Read(EAsmStackSpace eSpace, uint32 uiAddress, void* pvDest, size uiBytes) = 0;
};


#define ASM65_STACK_NO_REGISTER	0xFF		//A place's value not from a register (SAsm65StackPlace::uiRegister).


//Where a variable is while its frame runs (CAsm65StackWalker::Locate): at uiAddress in the frame's space, or, when
//bAddress is false, its value: uiRegister's, or (ASM65_STACK_NO_REGISTER) one the records know.
struct SAsm65StackPlace
{
	bool	bAddress;
	uint32	uiAddress;
	uint8	uiRegister;
	uint64	uiValue;
};


//A program's records and the space it runs in.
struct SAsm65StackRecords
{
	CAsmDebugRecords*	pcRecords;
	EAsmStackSpace		eSpace;
};


typedef CArrayTemplate<SAsm65StackRecords>	CArrayAsm65StackRecords;


//Finds the calls a stopped processor is in from its registers, its memory and the debug records of the programs
//loaded (a program's, the kernal's), by the frame model (DebuggerPlan.txt, Debugger65C64Plan.txt): each function's
//frame address (S before its call) found as its records say once its body runs (a register plus an offset, or the
//address kept there), or while it makes or takes apart its frame by following its instructions; the registers it
//saved read back from their places; the return address below the frame address.
//
//What isn't a processor's is here: the records, the walk, the rules, the saved registers, the return.  A processor's
//walker (CAsmW65C816StackWalker, CAsm65C64StackWalker) gives what the rules can't: how to follow its instructions in
//a prologue, an epilogue or code with no rule, how its calls push their return, and its addresses' widths.
class CAsm65StackWalker
{
protected:
	CArrayAsm65StackRecords	masRecords;
	CAsm65StackMemory*		mpcMemory;

public:
	void					Init(CAsm65StackMemory* pcMemory);
	virtual void			Kill(void);

	void					AddRecords(CAsmDebugRecords* pcRecords, EAsmStackSpace eSpace);
	void					ClearRecords(void);
	size					Walk(SAsmStackRegisters* psRegisters, CArrayAsmStackFrames* pasFrames, size uiMaxFrames, bool bInlines = false);
	bool					Locate(SAsmStackFrame* psFrame, SAsmDebugVariable* psVariable, SAsm65StackPlace* psPlace);
	virtual EAsm65DebugProcessor	GetProcessor(void) = 0;

protected:
	bool					Find(uint32 uiPC, EAsmStackSpace eSpace, SAsmStackFrame* psFrame);
	void					AddFrame(CArrayAsmStackFrames* pasFrames, SAsmStackFrame* psFrame, bool bInlines);
	bool					Caller(SAsmStackFrame* psFrame, SAsmStackFrame* psCaller);
	bool					FrameAddress(SAsmStackFrame* psFrame, uint32* puiFrame);
	bool					Base(SAsmStackFrame* psFrame, uint8 uiBase, uint64* puiValue);
	bool					LocateAt(SAsmStackFrame* psFrame, uint8 uiWhere, uint8 uiBase, int32 iOffset, SAsm65StackPlace* psPlace);
	bool					ReadSaved(SAsmStackFrame* psFrame, SAsmStackRegisters* psCaller, uint32* puiEntryS);
	bool					ReturnTo(SAsmStackFrame* psFrame, uint32 uiEntryS, SAsmStackRegisters* psCallerRegisters, SAsmStackFrame* psCaller);
	bool					ReadValue(EAsmStackSpace eSpace, uint32 uiAddress, size uiBytes, uint64* puiValue);
	EAsmStackSpace			CallerSpace(SAsmStackFrame* psFrame);
	uint32					EntryBytes(EAsm65DebugEntry eEntry);

	//The processor's: S at entry (S below the call's pushes) and the caller's registers, from following the
	//function's instructions from its start (its prologue, or code with no rule), or to its return (its epilogue:
	//false if it isn't taking its frame apart).
	virtual bool			Follow(SAsmStackFrame* psFrame, uint32* puiEntryS, SAsmStackRegisters* psCaller) = 0;
	virtual bool			Returning(SAsmStackFrame* psFrame, uint32* puiEntryS, SAsmStackRegisters* psCaller) = 0;
	//How a call got to as eEntry says pushed its return: P's bytes below the return address's, and where it goes on.
	virtual void			CallBytes(EAsm65DebugEntry eEntry, uint32* puiPBytes, uint32* puiReturnBytes) = 0;
	virtual uint32			ReturnAddress(EAsm65DebugEntry eEntry, uint64 uiPushed, uint32 uiCalleePC) = 0;
	virtual uint32			PreservedRegisters(void) = 0;
	virtual uint32			StackAddress(int64 iAddress) = 0;
	virtual size			PointerBytes(void) = 0;
};


CAsm65StackWalker*	Asm65NewStackWalker(EAsm65DebugProcessor eProcessor, CAsm65StackMemory* pcMemory);


#endif // __ASM65_STACK_WALKER_H__
