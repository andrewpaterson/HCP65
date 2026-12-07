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
#include "Asm65Profile.h"
#include "Asm65ProfileRecorder.h"


#define ASM65_PROFILE_NO_FUNCTION		0xFFFFFFFF
#define ASM65_PROFILE_ADDRESSES		0x1000000
#define ASM65_PROFILE_NO_LINE			0xFFFFFFFF
#define ASM65_PROFILE_BANK_SIZE		0x10000
#define ASM65_PROFILE_REGISTER_ENTRY	2		//In mauiStarts: a function's register argument entry (1 is its start).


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
void CAsm65ProfileRecorder::Init(CAsm65Profile* pcProfile, const char* szMap, CAsm65LineTable* pcLines, const char* szRegisterLetters)
{
	SAsm65ProfileFunction*	psFunction;
	SAsm65LineEntry*		psEntry;
	const char*				szLine;
	char					szLabel[512];
	uint32					uiStart;
	uint32					uiSize;
	uint32					uiAddress;
	uint32					uiFunction;
	uint32*					puiBank;
	size					ui;
	char					cKind;

	mpcProfile = pcProfile;
	mpcLines = pcLines;

	//The functions' profiles are put first (a put may move those already there), then found for each function.
	for (szLine = strstr(szMap, "Sections\n"); szLine && (strncmp(szLine, "\nDropped", 8) != 0) && (strncmp(szLine, "\nSymbols", 8) != 0); szLine = strchr(szLine + 1, '\n'))
	{
		if ((sscanf(szLine + 1, " 0x%x 0x%x text.%511s", &uiStart, &uiSize, szLabel) == 3) && (uiSize > 0) && (uiStart < ASM65_PROFILE_ADDRESSES))
		{
			mpcProfile->PutFunction(szLabel);
		}
	}
	if (pcLines)
	{
		mpcProfile->Fingerprints(pcLines);
	}
	masFunctions.Init();
	maszLabels.Init();
	mauiStarts = (uint8*)malloc(ASM65_PROFILE_ADDRESSES);
	memset(mauiStarts, 0, ASM65_PROFILE_ADDRESSES);
	for (szLine = strstr(szMap, "Sections\n"); szLine && (strncmp(szLine, "\nDropped", 8) != 0) && (strncmp(szLine, "\nSymbols", 8) != 0); szLine = strchr(szLine + 1, '\n'))
	{
		if ((sscanf(szLine + 1, " 0x%x 0x%x text.%511s", &uiStart, &uiSize, szLabel) == 3) && (uiSize > 0) && (uiStart < ASM65_PROFILE_ADDRESSES))
		{
			psFunction = masFunctions.Add();
			psFunction->uiStart = uiStart;
			psFunction->uiEnd = uiStart + uiSize;
			psFunction->psProfile = mpcProfile->Get(szLabel);
			maszLabels.Add(szLabel);
			mauiStarts[uiStart] = 1;
		}
	}

	//A function's register argument entry (label.axy, after its stack argument stub) is called too, and so is any other
	//global label in it (an assembly section's other entries: Libc65's _memcpy and _memmove in MemMoveW65C816).
	szLine = strstr(szMap, "\nSymbols\n");
	for (szLine = szLine ? strchr(szLine + 1, '\n') : NULL; szLine; szLine = strchr(szLine + 1, '\n'))
	{
		if ((sscanf(szLine + 1, " 0x%x %c %511s", &uiStart, &cKind, szLabel) != 3) || (uiStart >= ASM65_PROFILE_ADDRESSES) || mauiStarts[uiStart])
		{
			continue;
		}
		uiFunction = Find(uiStart);
		if (uiFunction == ASM65_PROFILE_NO_FUNCTION)
		{
			continue;
		}
		uiSize = (uint32)strlen(maszLabels.GetText(uiFunction));
		if ((strncmp(szLabel, maszLabels.GetText(uiFunction), uiSize) == 0) && (szLabel[uiSize] == '.') && (strspn(szLabel + uiSize + 1, szRegisterLetters) == strlen(szLabel + uiSize + 1)))
		{
			mauiStarts[uiStart] = ASM65_PROFILE_REGISTER_ENTRY;
		}
		else if (cKind == 'G')
		{
			mauiStarts[uiStart] = 1;
		}
	}

	//Each address's line: the lines' code runs from their address to the next line's.
	memset(mapuiBanks, 0, sizeof(mapuiBanks));
	masRun.Init();
	if (pcLines)
	{
		masRun.GrowToAtLeastNumElements(pcLines->NumLines(), true, 0);
		for (ui = 0; ui < pcLines->NumLines(); ui++)
		{
			psEntry = pcLines->GetLine(ui);
			uiStart = psEntry->uiAddress & (ASM65_PROFILE_ADDRESSES - 1);
			uiSize = (ui + 1 < pcLines->NumLines()) ? (pcLines->GetLine(ui + 1)->uiAddress & (ASM65_PROFILE_ADDRESSES - 1)) : uiStart;
			for (uiAddress = uiStart; (psEntry->uiLine != 0) && (uiAddress < uiSize); uiAddress++)
			{
				puiBank = mapuiBanks[uiAddress / ASM65_PROFILE_BANK_SIZE];
				if (!puiBank)
				{
					puiBank = (uint32*)malloc(ASM65_PROFILE_BANK_SIZE * sizeof(uint32));
					memset(puiBank, 0xFF, ASM65_PROFILE_BANK_SIZE * sizeof(uint32));
					mapuiBanks[uiAddress / ASM65_PROFILE_BANK_SIZE] = puiBank;
				}
				puiBank[uiAddress % ASM65_PROFILE_BANK_SIZE] = (uint32)ui;
			}
		}
	}

	mauiDirectPageOwners = (uint32*)malloc(0x10000 * sizeof(uint32));
	memset(mauiDirectPageOwners, 0xFF, 0x10000 * sizeof(uint32));
	masCalls.Init();
	masCallers.Init();
	maiFirstCallers.Init();
	maiFirstCallers.GrowToAtLeastNumElements(masFunctions.NumElements() + 1, true, -1);
	mulliCycles = 0;
	mbPreviousCall = true;
	muiPreviousAddress = ASM65_PROFILE_ADDRESSES;
	muiLastLine = ASM65_PROFILE_NO_LINE;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65ProfileRecorder::Kill(void)
{
	size	ui;

	masCallers.Kill();
	maiFirstCallers.Kill();
	for (ui = 0; ui < ASM65_PROFILE_BANKS; ui++)
	{
		if (mapuiBanks[ui])
		{
			free(mapuiBanks[ui]);
		}
	}
	masRun.Kill();
	maszLabels.Kill();
	masCalls.Kill();
	free(mauiDirectPageOwners);
	free(mauiStarts);
	masFunctions.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The function (its index in masFunctions) whose code uiAddress is in, or
// ASM65_PROFILE_NO_FUNCTION.
//
//////////////////////////////////////////////////////////////////////////
uint32 CAsm65ProfileRecorder::Find(uint32 uiAddress)
{
	size	uiLow;
	size	uiHigh;
	size	uiMiddle;

	uiLow = 0;
	uiHigh = masFunctions.NumElements();
	while (uiLow < uiHigh)
	{
		uiMiddle = (uiLow + uiHigh) / 2;
		if (masFunctions.Get(uiMiddle)->uiEnd <= uiAddress)
		{
			uiLow = uiMiddle + 1;
		}
		else
		{
			uiHigh = uiMiddle;
		}
	}
	if ((uiLow < masFunctions.NumElements()) && (masFunctions.Get(uiLow)->uiStart <= uiAddress))
	{
		return (uint32)uiLow;
	}
	return ASM65_PROFILE_NO_FUNCTION;
}


//////////////////////////////////////////////////////////////////////////
//
// A call is over: its cycles go to its function's call site (the line it
// was called from).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65ProfileRecorder::EndCall(SAsm65ProfileCall* psCall)
{
	SAsm65ProfileCaller*	psCaller;
	int32					iCaller;
	int32*					piFirst;

	if (psCall->uiCallerLine == ASM65_PROFILE_NO_LINE)
	{
		return;
	}
	piFirst = maiFirstCallers.Get(psCall->uiFunction);
	psCaller = NULL;  //Always set below; the compiler can't see that a loop that ends with iCaller >= 0 set it.
	for (iCaller = *piFirst; iCaller >= 0; iCaller = psCaller->iNext)
	{
		psCaller = masCallers.Get((size)iCaller);
		if (psCaller->uiLine == psCall->uiCallerLine)
		{
			break;
		}
	}
	if (iCaller < 0)
	{
		psCaller = masCallers.Add();
		psCaller->uiLine = psCall->uiCallerLine;
		psCaller->iNext = *piFirst;
		psCaller->ulliCalls = 0;
		psCaller->ulliCycles = 0;
		*piFirst = (int32)(masCallers.NumElements() - 1);
	}
	psCaller->ulliCalls++;
	psCaller->ulliCycles += mulliCycles - psCall->ulliStart;
}


//////////////////////////////////////////////////////////////////////////
//
// Counts one instruction run (psStep).  A call is getting to the start of
// a function by a call or a jump; the calls being run are kept by S, so
// those entered below S are over after a return, and before a call at or
// above where they were entered.  An access through the frame register
// (the W65C816's direct page; the 65C64 has none) is counted for the
// function that last set it to its value (tcd): runtime routines run on
// their caller's frame.  With a line table each instruction's cycles go to
// its source line in its function.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65ProfileRecorder::Record(SAsm65ProfileStep* psStep)
{
	SAsm65ProfileCall*		psCall;
	SAsm65FunctionProfile*	psProfile;
	SAsm65LineProfile*		psLine;
	uint32					uiAddress;
	uint32					uiFunction;
	uint32					uiOwner;
	uint32					uiLine;
	uint32*					puiBank;
	size					ui;

	uiAddress = psStep->uiAddress & (ASM65_PROFILE_ADDRESSES - 1);
	//A register entry called by its function's stack argument stub (before it) is the same call.
	if (mauiStarts[uiAddress] && mbPreviousCall &&
		!((mauiStarts[uiAddress] == ASM65_PROFILE_REGISTER_ENTRY) && (muiPreviousAddress < uiAddress) && (Find(muiPreviousAddress) == Find(uiAddress))))
	{
		//A call: those that have returned are above S.
		while ((masCalls.NumElements() > 0) && (masCalls.Tail()->uiS <= psStep->uiS))
		{
			EndCall(masCalls.Tail());
			masCalls.RemoveTail();
		}
		uiFunction = Find(uiAddress);
		psProfile = masFunctions.Get(uiFunction)->psProfile;
		psProfile->ulliCalls++;
		for (ui = 0; ui < masCalls.NumElements(); ui++)
		{
			if (masCalls.Get(ui)->uiFunction == uiFunction)
			{
				psProfile->bRecursive = true;
				break;
			}
		}
		psCall = masCalls.Add();
		psCall->uiS = psStep->uiS;
		psCall->uiFunction = uiFunction;
		psCall->ulliStart = mulliCycles;
		psCall->uiCallerLine = muiLastLine;
	}
	if (psStep->bFrameOperand)
	{
		uiOwner = mauiDirectPageOwners[psStep->uiFrame];
		if (uiOwner == ASM65_PROFILE_NO_FUNCTION)
		{
			uiOwner = Find(uiAddress);
		}
		if (uiOwner != ASM65_PROFILE_NO_FUNCTION)
		{
			masFunctions.Get(uiOwner)->psProfile->ulliDirectPage++;
		}
	}
	mbPreviousCall = psStep->bCall;
	puiBank = mapuiBanks[uiAddress / ASM65_PROFILE_BANK_SIZE];
	uiLine = puiBank ? puiBank[uiAddress % ASM65_PROFILE_BANK_SIZE] : ASM65_PROFILE_NO_LINE;
	if (uiLine != ASM65_PROFILE_NO_LINE)
	{
		psLine = masRun.Get(uiLine);
		psLine->ulliInstructions++;
		if (uiAddress == (mpcLines->GetLine(uiLine)->uiAddress & (ASM65_PROFILE_ADDRESSES - 1)))
		{
			psLine->ulliEntries++;
		}
		psLine->ulliCycles += psStep->uiCycles;
		muiLastLine = uiLine;
	}
	else if (muiLastLine != ASM65_PROFILE_NO_LINE)
	{
		//Code with no line (a runtime routine) is the last line's.
		masRun.Get(muiLastLine)->ulliRuntimeCycles += psStep->uiCycles;
	}
	mulliCycles += psStep->uiCycles;
	muiPreviousAddress = uiAddress;
	if (psStep->bReturn)
	{
		//A return: the calls entered below S now are over.
		while ((masCalls.NumElements() > 0) && (masCalls.Tail()->uiS < psStep->uiSAfter))
		{
			EndCall(masCalls.Tail());
			masCalls.RemoveTail();
		}
	}
	if (psStep->bSetsFrame)
	{
		//tcd: this function's frame.
		mauiDirectPageOwners[psStep->uiFrameAfter] = Find(uiAddress);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The run is over: its cycles, its lines and its call sites are added to
// the profile.  Each line's run goes to its function's line: in this run
// the most entries of its pieces' and their instructions and cycles
// added, then added to the runs before.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65ProfileRecorder::End(void)
{
	CMapStringTemplate<SAsm65LineProfile>	cRun;
	SAsm65ProfileCaller*					psCaller;
	SAsm65LineProfile*						psLine;
	SAsm65LineProfile*						psTotal;
	SAsm65LineEntry*						psEntry;
	SMapIterator							sIterator;
	CChars									szKey;
	char*									szKeyText;
	size									uiKeySize;
	size									uiDataSize;
	uint32									uiFunction;
	int32									iCaller;
	bool									bMore;
	size									ui;

	mpcProfile->AddCycles(mulliCycles);

	cRun.Init();
	for (ui = 0; mpcLines && (ui < mpcLines->NumLines()); ui++)
	{
		psLine = masRun.Get(ui);
		psEntry = mpcLines->GetLine(ui);
		if (psLine->ulliInstructions == 0)
		{
			continue;
		}
		uiFunction = Find(psEntry->uiAddress & (ASM65_PROFILE_ADDRESSES - 1));
		if (uiFunction == ASM65_PROFILE_NO_FUNCTION)
		{
			continue;
		}
		masFunctions.Get(uiFunction)->psProfile->ulliCycles += psLine->ulliCycles + psLine->ulliRuntimeCycles;
		mpcProfile->LineKey(&szKey, maszLabels.GetText(uiFunction), mpcLines->GetFile(psEntry->uiFile), psEntry->uiLine);
		psTotal = cRun.Get(szKey.Text());
		if (!psTotal)
		{
			psTotal = cRun.Put(szKey.Text());
			memset(psTotal, 0, sizeof(SAsm65LineProfile));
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
	for (ui = 0; mpcLines && (ui < masFunctions.NumElements()); ui++)
	{
		for (iCaller = *maiFirstCallers.Get(ui); iCaller >= 0; iCaller = psCaller->iNext)
		{
			psCaller = masCallers.Get((size)iCaller);
			psEntry = mpcLines->GetLine(psCaller->uiLine);
			mpcProfile->LineKey(&szKey, maszLabels.GetText(ui), mpcLines->GetFile(psEntry->uiFile), psEntry->uiLine);
			mpcProfile->AddCallSite(szKey.Text(), psCaller->ulliCalls, psCaller->ulliCycles);
			szKey.Kill();
		}
	}
}
