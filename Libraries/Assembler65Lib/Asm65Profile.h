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
#ifndef __ASM65_PROFILE_H__
#define __ASM65_PROFILE_H__
#include "BaseLib/ArrayTemplate.h"
#include "BaseLib/ArrayChars.h"
#include "BaseLib/MapStringTemplate.h"
#include "Asm65Memory.h"
#include "Asm65ProfiledCore.h"
#include "Asm65LineTable.h"


//What a profiled run measured of a function (by its label): the instructions with a direct page operand run on its
//frame (its own and the runtime routines' it called, on its D), how often it was called, and whether it was ever
//called while it was already running (recursion, directly or through others).  With a line table (CAsm65LineTable):
//the cycles its own code ran for and the fingerprint of the code that was run (its hash and compile time, 0 for
//none).  With or without one: the cycles in its calls with everything they called (a call made while it was already
//running is in the call it was made in, not counted again).
struct SAsm65FunctionProfile
{
	uint64	ulliDirectPage;
	uint64	ulliCalls;
	bool	bRecursive;
	uint64	ulliCycles;
	uint32	uiHash;
	int64	iTime;
	uint64	ulliTotalCycles;
};


//What a profiled run measured of a source line's code in a function (inlined code is the function's it is in): how
//often its code was entered at its start (of its pieces, the most), the instructions and cycles run in it, and the
//cycles of code with no line (runtime routines, assembly) run after it, before another line's (what it called).
struct SAsm65LineProfile
{
	uint64	ulliEntries;
	uint64	ulliInstructions;
	uint64	ulliCycles;
	uint64	ulliRuntimeCycles;
};


//What profiled runs measured of the calls of a function from one source line: how many there were and the cycles
//inside them (with everything they called; a recursive call's are counted again in the call it is in).
struct SAsm65CallSiteProfile
{
	uint64	ulliCalls;
	uint64	ulliCycles;
};


//A node of the call tree: a function's calls by one path of calls from the program's start.  Recursion is folded: a
//call of a function already running on the path is the node it is running in, and its cycles are in that node's
//first call, not counted again.  How many calls there were, the cycles in them with everything they called, and the
//cycles of the function's own code run in them (and of code that is no function's, a runtime routine's).  The root
//(node 0) is no function: its own cycles are those run in no function.
struct SAsm65CallTreeNode
{
	uint32	uiLabel;		//In the profile's tree labels (GetTreeLabel).
	int32	iParent;		//-1 for the root.
	int32	iFirstChild;	//-1 for none.
	int32	iNext;			//Its parent's next child, -1 for none.
	int32	iLastFound;		//The child TreeChild last found, -1 for none.
	uint64	ulliCalls;
	uint64	ulliCycles;
	uint64	ulliOwnCycles;
};


#define ASM65_TREE_ROOT		0
#define ASM65_TREE_NO_LABEL	0xFFFFFFFF


//The functions' profiles from runs of linked programs on a processor (CAsm65ProfiledCore: the W65C816 or the 65C64),
//added up over runs, and the cycles they ran for, and with the program's line table the profile of each line of each function; read and written as text (Write).
//The W65C816 back end gives a function a page aligned frame (a cycle less each direct page access) only when its
//profile says that is worth it (CIRW65C816Backend::AlignFrame).
class CAsm65Profile
{
protected:
	CMapStringTemplate<SAsm65FunctionProfile>	mcFunctions;
	CMapStringTemplate<SAsm65LineProfile>		mcLines;		//By "label\tline\tfile".
	CMapStringTemplate<SAsm65CallSiteProfile>	mcCallSites;	//By "callee\tline\tfile" (the calling line's).
	CMapStringTemplate<uint64>					mcLineEntries;	//By "line\tfile": the entries in all functions (LineEntries), made when first needed.
	bool										mbLineEntries;
	uint64										mulliCycles;
	CArrayTemplate<SAsm65CallTreeNode>			masTree;		//Parents before their children; the root first.
	CArrayChars									maszTreeLabels;
	CMapStringTemplate<uint32>					mcTreeLabels;	//Each label's index in maszTreeLabels.

public:
	void					Init(void);
	void					Kill(void);

	uint64					Run(CAsm65ProfiledCore* pcCore, const char* szMap, uint64 uiMaxSteps, CAsm65LineTable* pcLines = NULL);

	bool					Read(const char* szFilename);
	bool					Write(const char* szFilename);
	bool					WriteReport(const char* szFilename, size uiMost);

	SAsm65FunctionProfile*	Get(const char* szLabel);
	SAsm65LineProfile*		GetLine(const char* szLabel, const char* szFile, uint32 uiLine);
	SAsm65CallSiteProfile*	GetCallSite(const char* szCallee, const char* szFile, uint32 uiLine);
	uint64					LineEntries(const char* szFile, uint32 uiLine);
	uint64					NumCycles(void) const;
	void					GetLabels(CArrayChars* paszDest);
	void					GetLineKeys(CArrayChars* paszDest);
	SAsm65LineProfile*		GetLine(const char* szKey);

	size					NumTreeNodes(void);
	SAsm65CallTreeNode*		GetTreeNode(uint32 uiNode);
	const char*				GetTreeLabel(uint32 uiLabel);
	int32					FindTreeChild(uint32 uiParent, const char* szLabel);
	int32					FindTreePath(const char* szPath);

	//What a run's recorder (CAsm65ProfileRecorder) adds to the profile.
	SAsm65FunctionProfile*	PutFunction(const char* szLabel);
	void					Fingerprints(CAsm65LineTable* pcLines);
	void					LineKey(CChars* pszKey, const char* szLabel, const char* szFile, uint32 uiLine);
	void					AddCycles(uint64 ulliCycles);
	void					AddLine(const char* szKey, SAsm65LineProfile* psRun);
	void					AddCallSite(const char* szKey, uint64 ulliCalls, uint64 ulliCycles);
	uint32					TreeLabel(const char* szLabel);
	uint32					TreeChild(uint32 uiParent, uint32 uiLabel);

protected:
	SAsm65LineProfile*		PutLine(const char* szLabel, const char* szFile, uint32 uiLine);
	void					ForgetLines(const char* szLabel);
	void					ForgetTree(const char* szLabel);
	void					WriteTree(CChars* psz, uint32 uiNode, uint32 uiDepth);
	void					Forget(SAsm65FunctionProfile* psProfile, const char* szLabel);
};


#endif // __ASM65_PROFILE_H__

