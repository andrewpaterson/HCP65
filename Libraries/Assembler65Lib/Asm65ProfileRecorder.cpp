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
#include <stdlib.h>
#include <string.h>
#include "AssemblerLib/AsmProfile.h"
#include "Asm65ProfileRecorder.h"


//////////////////////////////////////////////////////////////////////////
//
// The map's line at szLine copied into szDest (at most uiSize - 1 of its
// characters) and ended there: sscanf finds the length of all it is given,
// and given the rest of the map for each line, reading a map was quadratic.
//
//////////////////////////////////////////////////////////////////////////
static const char* CopyAsm65MapLine(const char* szLine, char* szDest, size uiSize)
{
	const char*	szEnd;
	size		uiLength;

	szEnd = strchr(szLine, '\n');
	uiLength = szEnd ? (size)(szEnd - szLine) : strlen(szLine);
	if (uiLength >= uiSize)
	{
		uiLength = uiSize - 1;
	}
	memcpy(szDest, szLine, uiLength);
	szDest[uiLength] = '\0';
	return szDest;
}


//////////////////////////////////////////////////////////////////////////
//
// Ready to record a run of the program whose linker's map is szMap (with
// its line table, pcLines, NULL for none) into pcProfile.  The functions
// are the text sections in the map: "  $00012345 $0000021C text._Label".
// szRegisterLetters are those after a function's label and a dot that
// name its register argument entry (CAsm65ProfiledCore::
// GetRegisterEntryLetters).  With a line table the functions get its
// fingerprints (a function compiled from other code since forgets its
// profile).
//
//////////////////////////////////////////////////////////////////////////
//noinspection MemberNotInitialised: Count makes them and sets mbCounting, without which nothing is recorded.
void CAsm65ProfileRecorder::Init(CAsmProfile* pcProfile, const char* szMap, CAsmLineTable* pcLines, const char* szRegisterLetters)
{
	SAsmProfileRange*		psFunction;
	SAsmProfileEntry*		psEntry;
	SAsmProfileLineStart*	psStart;
	SAsmLineEntry*			psLine;
	const char*				szLine;
	char					szText[1024];
	char					szLabel[512];
	uint32					uiStart;
	uint32					uiSize;
	uint32					uiFunction;
	uint8*					auiStarts;
	size					ui;
	char					cKind;

	mpcProfile = pcProfile;
	mpcLines = pcLines;
	mbCounting = false;

	//The functions' profiles are put first, then the fingerprints given.
	for (szLine = strstr(szMap, "Sections\n"); szLine && (strncmp(szLine, "\nDropped", 8) != 0) && (strncmp(szLine, "\nSymbols", 8) != 0); szLine = strchr(szLine + 1, '\n'))
	{
		if ((sscanf(CopyAsm65MapLine(szLine + 1, szText, sizeof(szText)), " 0x%x 0x%x text.%511s", &uiStart, &uiSize, szLabel) == 3) && (uiSize > 0) && (uiStart < ASM_PROFILE_ADDRESSES))
		{
			mpcProfile->PutFunction(szLabel);
		}
	}
	if (pcLines)
	{
		mpcProfile->Fingerprints(pcLines);
	}
	mcProgram.Init();
	maszLabels.Init();
	auiStarts = (uint8*)malloc(ASM_PROFILE_ADDRESSES);
	memset(auiStarts, 0, ASM_PROFILE_ADDRESSES);
	for (szLine = strstr(szMap, "Sections\n"); szLine && (strncmp(szLine, "\nDropped", 8) != 0) && (strncmp(szLine, "\nSymbols", 8) != 0); szLine = strchr(szLine + 1, '\n'))
	{
		if ((sscanf(CopyAsm65MapLine(szLine + 1, szText, sizeof(szText)), " 0x%x 0x%x text.%511s", &uiStart, &uiSize, szLabel) == 3) && (uiSize > 0) && (uiStart < ASM_PROFILE_ADDRESSES))
		{
			psFunction = mcProgram.masFunctions.Add();
			psFunction->uiStart = uiStart;
			psFunction->uiEnd = uiStart + uiSize;
			maszLabels.Add(szLabel);
			auiStarts[uiStart] = ASM_PROFILE_START;
		}
	}

	//A function's register argument entry (label.axy, after its stack argument stub) is called too, and so is any other
	//global label in it (an assembly section's other entries: Libc65's _memcpy and _memmove in MemMoveW65C816).
	szLine = strstr(szMap, "\nSymbols\n");
	for (szLine = szLine ? strchr(szLine + 1, '\n') : NULL; szLine; szLine = strchr(szLine + 1, '\n'))
	{
		if ((sscanf(CopyAsm65MapLine(szLine + 1, szText, sizeof(szText)), " 0x%x %c %511s", &uiStart, &cKind, szLabel) != 3) || (uiStart >= ASM_PROFILE_ADDRESSES) || auiStarts[uiStart])
		{
			continue;
		}
		uiFunction = mcProgram.Find(uiStart);
		if (uiFunction == ASM_PROFILE_NO_FUNCTION)
		{
			continue;
		}
		uiSize = (uint32)strlen(maszLabels.GetText(uiFunction));
		if ((strncmp(szLabel, maszLabels.GetText(uiFunction), uiSize) == 0) && (szLabel[uiSize] == '.') && (strspn(szLabel + uiSize + 1, szRegisterLetters) == strlen(szLabel + uiSize + 1)))
		{
			auiStarts[uiStart] = ASM_PROFILE_REGISTER_ENTRY;
		}
		else if (cKind == 'G')
		{
			auiStarts[uiStart] = ASM_PROFILE_START;
		}
		else
		{
			continue;
		}
		psEntry = mcProgram.masEntries.Add();
		psEntry->uiAddress = uiStart;
		psEntry->uiKind = auiStarts[uiStart];
	}
	free(auiStarts);

	//Where each line starts; code of line 0 isn't counted.
	for (ui = 0; pcLines && (ui < pcLines->NumLines()); ui++)
	{
		psLine = pcLines->GetLine(ui);
		psStart = mcProgram.masLines.Add();
		psStart->uiAddress = psLine->uiAddress;
		psStart->uiCounted = (psLine->uiLine != 0) ? 1 : 0;
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65ProfileRecorder::Kill(void)
{
	if (mbCounting)
	{
		mcCounter.Kill();
		mcCounts.Kill();
	}
	maszLabels.Kill();
	mcProgram.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The program as a counter is told it, its addresses where it was linked
// (an emulator's moved to where it was loaded: CAsmProfileProgram::
// Move).
//
//////////////////////////////////////////////////////////////////////////
CAsmProfileProgram* CAsm65ProfileRecorder::GetProgram(void)
{
	return &mcProgram;
}


//////////////////////////////////////////////////////////////////////////
//
// The label of a function of the program (by its index).
//
//////////////////////////////////////////////////////////////////////////
const char* CAsm65ProfileRecorder::GetLabel(size uiFunction)
{
	return maszLabels.GetText(uiFunction);
}


//////////////////////////////////////////////////////////////////////////
//
// The recorder counts the run itself: each instruction is given to Record,
// and End adds what was counted.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65ProfileRecorder::Count(void)
{
	mcCounts.Init(mcProgram.masFunctions.NumElements(), mcProgram.masLines.NumElements());
	mcCounter.Init(&mcProgram, &mcCounts);
	mbCounting = true;
}


//////////////////////////////////////////////////////////////////////////
//
// Counts one instruction run (CAsmProfileCounter::Record), once Count has
// been called: the counter is made there.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65ProfileRecorder::Record(SAsmProfileStep* psStep)
{
	if (mbCounting)
	{
		mcCounter.Record(psStep);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The run counted is over: what was counted is added to the profile.
// Nothing was if Count wasn't called.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65ProfileRecorder::End(void)
{
	if (mbCounting)
	{
		mcCounter.End();
		AddCounts(&mcCounts);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Adds a run's counts (of this program, as GetProgram describes it: an
// emulator's, or the recorder's own) to the profile: its cycles, each
// function's calls, recursion, direct page accesses and cycles with its
// callees, its lines and call sites, and its call tree.  Each line's run
// goes to its function's line: in this run the most entries of its
// pieces' and their instructions and cycles added, then added to the runs
// before, and its cycles to the function's own.  False, adding nothing,
// if the counts aren't of this program (CAsmProfileCounts::Fits).
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65ProfileRecorder::AddCounts(CAsmProfileCounts* pcCounts)
{
	CMapStringTemplate<SAsmLineProfile>		cRun;
	CArrayTemplate<uint32>					auiNodes;
	SAsmProfileFunctionCounts*				psCounts;
	SAsmFunctionProfile*					psFunction;
	SAsmProfileCaller*						psCaller;
	SAsmProfileNode*						psNode;
	SAsmCallTreeNode*						psTreeNode;
	SAsmLineProfile*						psLine;
	SAsmLineProfile*						psTotal;
	SAsmLineEntry*							psEntry;
	SMapIterator							sIterator;
	CChars									szKey;
	char*									szKeyText;
	size									uiKeySize;
	size									uiDataSize;
	uint32									uiFunction;
	uint32									uiNode;
	bool									bMore;
	size									ui;

	if (!pcCounts->Fits(&mcProgram) || (!mpcLines && (pcCounts->masLines.NumElements() > 0)))
	{
		return false;
	}
	mpcProfile->AddCycles(pcCounts->mulliCycles);
	for (ui = 0; ui < pcCounts->masFunctions.NumElements(); ui++)
	{
		psCounts = pcCounts->masFunctions.Get(ui);
		psFunction = mpcProfile->PutFunction(maszLabels.GetText(ui));
		psFunction->ulliCalls += psCounts->ulliCalls;
		psFunction->ulliDirectPage += psCounts->ulliDirectPage;
		psFunction->ulliTotalCycles += psCounts->ulliTotalCycles;
		psFunction->bRecursive |= (psCounts->uiRecursive != 0);
	}

	cRun.Init();
	for (ui = 0; ui < pcCounts->masLines.NumElements(); ui++)
	{
		psLine = pcCounts->masLines.Get(ui);
		psEntry = mpcLines->GetLine(ui);
		if (psLine->ulliInstructions == 0)
		{
			continue;
		}
		uiFunction = mcProgram.Find(mcProgram.masLines.Get(ui)->uiAddress & (ASM_PROFILE_ADDRESSES - 1));
		if (uiFunction == ASM_PROFILE_NO_FUNCTION)
		{
			continue;
		}
		mpcProfile->PutFunction(maszLabels.GetText(uiFunction))->ulliCycles += psLine->ulliCycles + psLine->ulliRuntimeCycles;
		mpcProfile->LineKey(&szKey, maszLabels.GetText(uiFunction), mpcLines->GetFile(psEntry->uiFile), psEntry->uiLine);
		psTotal = cRun.Get(szKey.Text());
		if (!psTotal)
		{
			psTotal = cRun.Put(szKey.Text());
			memset(psTotal, 0, sizeof(SAsmLineProfile));
		}
		szKey.Kill();
		psTotal->ulliEntries = (psLine->ulliEntries > psTotal->ulliEntries) ? psLine->ulliEntries : psTotal->ulliEntries;
		psTotal->ulliInstructions += psLine->ulliInstructions;
		psTotal->ulliCycles += psLine->ulliCycles;
		psTotal->ulliRuntimeCycles += psLine->ulliRuntimeCycles;
	}
	for (bMore = cRun.StartIteration(&sIterator, (void**)&szKeyText, &uiKeySize, (void**)&psTotal, &uiDataSize); bMore; bMore = cRun.Iterate(&sIterator, (void**)&szKeyText, &uiKeySize, (void**)&psTotal, &uiDataSize))
	{
		mpcProfile->AddLine(szKeyText, psTotal);
	}
	cRun.Kill();

	//The call sites, by callee and the calling line.
	for (ui = 0; mpcLines && (ui < pcCounts->masCallers.NumElements()); ui++)
	{
		psCaller = pcCounts->masCallers.Get(ui);
		psEntry = mpcLines->GetLine(psCaller->uiLine);
		mpcProfile->LineKey(&szKey, maszLabels.GetText(psCaller->uiFunction), mpcLines->GetFile(psEntry->uiFile), psEntry->uiLine);
		mpcProfile->AddCallSite(szKey.Text(), psCaller->ulliCalls, psCaller->ulliCycles);
		szKey.Kill();
	}

	//The call tree: each node's parent is before it, so is the profile's already.
	auiNodes.Init();
	for (ui = 0; ui < pcCounts->masNodes.NumElements(); ui++)
	{
		psNode = pcCounts->masNodes.Get(ui);
		uiNode = (ui == 0) ? ASM_TREE_ROOT : mpcProfile->TreeChild(*auiNodes.Get((size)psNode->iParent), mpcProfile->TreeLabel(maszLabels.GetText(psNode->uiFunction)));
		auiNodes.Add(&uiNode);
		psTreeNode = mpcProfile->GetTreeNode(uiNode);
		psTreeNode->ulliCalls += psNode->ulliCalls;
		psTreeNode->ulliCycles += psNode->ulliCycles;
		psTreeNode->ulliOwnCycles += psNode->ulliOwnCycles;
	}
	auiNodes.Kill();
	return true;
}

