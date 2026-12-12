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
#include <string.h>
#include "BaseLib/StringHelper.h"
#include "Asm65Linker.h"


#define ASM65_SELDOM_JML				0x5C	//The W65C816's jml long.
#define ASM65_SELDOM_TRAMPOLINE_BYTES	4


//////////////////////////////////////////////////////////////////////////
//
// Code the program loads itself, anywhere, once it has started: the text
// and rodata sections nothing reaches but through a seldom entry
// (AddSeldomEntry).  They are linked from address 0, each kept in a bank
// (SetBankSize), as a module (GetSeldomOutput, GetSeldomFixup,
// CAsm65Module::MakeSeldom).  The loader puts it at the start of a bank.
//
// Seldom code calls the rest of the program and uses its data directly.
// The rest refers to a place in the module (a call, a function pointer,
// a vtable entry) through a trampoline, a W65C816 jml whose operand is the
// place's offset in the module: the loader adds the module's address to
// each, from __seldom_trampolines to __seldom_trampolines_end, 4 bytes
// apiece.  It needs unused sections removed (SetRemoveUnused) and banks
// (SetBankSize: the 65C64 has none), and isn't for a lazy or relocatable
// program.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::SetSeldom(void)
{
	mbSeldom = true;
}


//////////////////////////////////////////////////////////////////////////
//
// A global the rest of the program calls seldom code through.  It is an
// error for its section to be reached any other way.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AddSeldomEntry(const char* szName)
{
	maszSeldomEntries.Add(szName);
}


//////////////////////////////////////////////////////////////////////////
//
// A global whose code must never reach seldom code (an interrupt handler,
// a table of exports): the link fails if it does, naming the way there.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AddSeldomForbidden(const char* szName)
{
	maszSeldomForbidden.Add(szName);
}


//////////////////////////////////////////////////////////////////////////
//
// Marks what the roots reach without a seldom entry; the used text and
// rodata sections that aren't reached are seldom (sections placed with an
// address and the linker's stubs aren't).  Data and bss are never seldom.
// A seldom entry must be defined, and in seldom code.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::MarkSeldom(void)
{
	SAsm65LinkObject*	psObject;
	SAsm65Section*		psSection;
	SAsm65LinkSection*	psLinkSection;
	SAsm65LinkSymbol*	psGlobal;
	SAsm65ObjectSymbol*	psSymbol;
	size				i;
	size				j;

	if (!mbRemoveUnused || mbLazy || mbRelocatable)
	{
		mcErrors.Add("link", 0, 0, "Seldom code needs unused sections removed, and a program that isn't lazy or relocatable");
		return;
	}
	if (muiBankSize == 0)
	{
		mcErrors.Add("link", 0, 0, "Seldom code needs banks (SetBankSize): it is the W65C816's");
		return;
	}
	for (i = 0; i < masSections.NumElements(); i++)
	{
		masSections.Get(i)->bReached = false;
	}
	meWalk = AW65_Reached;
	Walk();
	meWalk = AW65_Used;

	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = 0; j < psObject->pcObject->NumSections(); j++)
		{
			psSection = psObject->pcObject->GetSection(j);
			psLinkSection = GetLinkSection(i, j);
			psLinkSection->bSeldom = IsPlaced(psLinkSection) && !psLinkSection->bReached && !psSection->bAt &&
									 ((psSection->eKind == ASK65_Text) || (psSection->eKind == ASK65_ReadOnly)) && (psObject->pcObject != &mcStubs);
			if (psLinkSection->bSeldom)
			{
				psLinkSection->bLate = false;
			}
		}
	}
	KeepPointedAtRodata();
	for (i = 0; i < maszSeldomEntries.NumElements(); i++)
	{
		psGlobal = GetGlobal(maszSeldomEntries.GetText(i));
		if ((psGlobal == NULL) || (psGlobal->iObject < 0))
		{
			mcErrors.Add("link", 0, 0, "A seldom entry isn't defined", maszSeldomEntries.GetText(i));
			continue;
		}
		psSymbol = masObjects.Get((size)psGlobal->iObject)->pcObject->GetSymbol(psGlobal->uiSymbol);
		if ((psSymbol->iSection < 0) || !GetLinkSection((size)psGlobal->iObject, (size)psSymbol->iSection)->bSeldom)
		{
			mcErrors.Add("link", 0, 0, "A seldom entry is reached another way", maszSeldomEntries.GetText(i));
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Rodata a placed section outside seldom code points at isn't seldom: a
// place outside the module can't hold the address of rodata in it (only
// code has trampolines).  It happens when data only seldom code reads
// points at rodata (data is never seldom).  Unmarked, and what that rodata
// points at in turn, until nothing changes; it is early.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::KeepPointedAtRodata(void)
{
	SAsm65LinkObject*	psObject;
	SAsm65LinkSection*	psLinkSection;
	SAsm65LinkSection*	psTarget;
	SAsm65Relocation*	psRelocation;
	int64				iSection;
	int64				iValue;
	size				i;
	size				j;
	bool				bChanged;

	do
	{
		bChanged = false;
		for (i = 0; i < masObjects.NumElements(); i++)
		{
			psObject = masObjects.Get(i);
			for (j = 0; j < psObject->pcObject->NumRelocations(); j++)
			{
				psRelocation = psObject->pcObject->GetRelocation(j);
				psLinkSection = GetLinkSection(i, psRelocation->uiSection);
				if (!IsPlaced(psLinkSection) || psLinkSection->bSeldom || !TargetPlace(i, psRelocation, &iSection, &iValue) || (iSection < 0))
				{
					continue;
				}
				psTarget = masSections.Get((size)iSection);
				if (psTarget->bSeldom && (SectionKind((size)iSection) == ASK65_ReadOnly))
				{
					psTarget->bSeldom = false;
					bChanged = true;
				}
			}
		}
	}
	while (bChanged);
}


//////////////////////////////////////////////////////////////////////////
//
// Walks from each forbidden root (AddSeldomForbidden) following every
// relocation, late and seldom entries too: reaching seldom code is an
// error (UseSection).  A root nothing defines is an error; one removed
// as unused reaches nothing.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::CheckForbidden(void)
{
	CArraySize			aiWork;
	SAsm65LinkSymbol*	psGlobal;
	SAsm65ObjectSymbol*	psSymbol;
	size				uiSection;
	size				i;

	if (maszSeldomForbidden.NumElements() == 0)
	{
		return;
	}
	maiWalkFrom.Resize(masSections.NumElements());
	for (i = 0; i < masSections.NumElements(); i++)
	{
		masSections.Get(i)->bWalked = false;
		maiWalkFrom.SetValue(i, i);
	}

	aiWork.Init();
	meWalk = AW65_Forbidden;
	for (i = 0; i < maszSeldomForbidden.NumElements(); i++)
	{
		psGlobal = GetGlobal(maszSeldomForbidden.GetText(i));
		if ((psGlobal == NULL) || (psGlobal->iObject < 0))
		{
			mcErrors.Add("link", 0, 0, "A root forbidden seldom code isn't defined", maszSeldomForbidden.GetText(i));
			continue;
		}
		psSymbol = masObjects.Get((size)psGlobal->iObject)->pcObject->GetSymbol(psGlobal->uiSymbol);
		if (psSymbol->iSection >= 0)
		{
			uiSection = SectionIndex((size)psGlobal->iObject, (size)psSymbol->iSection);
			muiUsingSection = uiSection;
			UseSection(uiSection, &aiWork);
		}
	}
	Follow(&aiWork);
	meWalk = AW65_Used;
	aiWork.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// "a (x) > b (y) > c (z)": the sections the forbidden roots' walk went
// through to reach uiSection, from its root.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::ForbiddenPath(size uiSection, CChars* pszDest)
{
	CArraySize	aiPath;
	size		uiFrom;
	size		i;

	aiPath.Init();
	aiPath.Add(uiSection);
	for (;;)
	{
		uiFrom = maiWalkFrom.GetValue(uiSection);
		if ((uiFrom == uiSection) || (aiPath.NumElements() > masSections.NumElements()))
		{
			break;
		}
		aiPath.Add(uiFrom);
		uiSection = uiFrom;
	}
	for (i = aiPath.NumElements(); i > 0; i--)
	{
		uiSection = aiPath.GetValue(i - 1);
		pszDest->Append(SectionName(uiSection));
		pszDest->Append(" (");
		pszDest->Append(masObjects.Get(ObjectOfSection(uiSection))->pcObject->GetName());
		pszDest->Append(")");
		if (i > 1)
		{
			pszDest->Append(" > ");
		}
	}
	aiPath.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
const char* CAsm65Linker::SectionName(size uiSection)
{
	SAsm65LinkObject*	psObject;

	psObject = masObjects.Get(ObjectOfSection(uiSection));
	return psObject->pcObject->GetSection(uiSection - psObject->uiFirstSection)->szName.Text();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
EAsm65SectionKind CAsm65Linker::SectionKind(size uiSection)
{
	SAsm65LinkObject*	psObject;

	psObject = masObjects.Get(ObjectOfSection(uiSection));
	return psObject->pcObject->GetSection(uiSection - psObject->uiFirstSection)->eKind;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the relocation psRelocation of object uiObject, whose target is
// iValue in the seldom section uiTarget, takes a function's address inside
// the module: then it is the function's trampoline, as outside, so a
// function's address is the same wherever it is taken (the user,
// 2026-12-11, SeldomCodePlan.txt QA1 (b)).  A function is a place in text
// reached through a global name, or the start of a text section (the
// compiler gives each function its own); a local label inside a function
// (a switch's jump table) isn't.  Calls and jumps aren't taking an
// address: a 3 byte plain field in code (jsl, jml), a field in the bank
// of the instruction (jsr, jmp) and a relative one (a branch).
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::SeldomAddressTaken(size uiObject, SAsm65Relocation* psRelocation, size uiTarget, int64 iValue)
{
	CAsm65Object*		pcObject;
	SAsm65LinkObject*	psTargetObject;
	SAsm65ObjectSymbol*	psSymbol;
	bool				bGlobal;

	pcObject = masObjects.Get(uiObject)->pcObject;
	if (psRelocation->bRelative || (psRelocation->uiForm == ASM65RF_InBank))
	{
		return false;
	}
	if ((pcObject->GetSection(psRelocation->uiSection)->eKind == ASK65_Text) && (psRelocation->uiForm == ASM65RF_Plain) && (psRelocation->uiBytes == 3))
	{
		return false;
	}
	psTargetObject = masObjects.Get(ObjectOfSection(uiTarget));
	if (psTargetObject->pcObject->GetSection(uiTarget - psTargetObject->uiFirstSection)->eKind != ASK65_Text)
	{
		return false;
	}
	bGlobal = false;
	if (psRelocation->iTargetSection == ASM65_TARGET_SYMBOL)
	{
		psSymbol = pcObject->GetSymbol(psRelocation->uiTargetSymbol);
		bGlobal = (psSymbol->eBinding != AB65_Local) || (psSymbol->iSection == ASM65_SECTION_UNDEFINED);
	}
	return bGlobal || (iValue == 0);
}


//////////////////////////////////////////////////////////////////////////
//
// A trampoline for every place in seldom code that a placed section
// outside it refers to, and for every function whose address seldom code
// takes (SeldomAddressTaken), and the object holding them (included,
// early).  Their operands are written once the module is laid out
// (FillSeldomTrampolines).  Only code has a trampoline: a place outside
// it can't refer to seldom rodata.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::PlanSeldom(void)
{
	SAsm65LinkObject*		psObject;
	SAsm65LinkSection*		psLinkSection;
	SAsm65Relocation*		psRelocation;
	SAsm65SeldomTrampoline*	psTrampoline;
	SAsm65Section*			psSection;
	SAsm65ObjectSymbol*		psSymbol;
	int64					iSection;
	int64					iValue;
	size					i;
	size					j;
	size					uiSize;

	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = 0; j < psObject->pcObject->NumRelocations(); j++)
		{
			psRelocation = psObject->pcObject->GetRelocation(j);
			psLinkSection = GetLinkSection(i, psRelocation->uiSection);
			if (!IsPlaced(psLinkSection))
			{
				continue;
			}
			if (!TargetPlace(i, psRelocation, &iSection, &iValue) || (iSection < 0) || !masSections.Get((size)iSection)->bSeldom)
			{
				continue;
			}
			if (psLinkSection->bSeldom && !SeldomAddressTaken(i, psRelocation, (size)iSection, iValue))
			{
				continue;
			}
			if (!psLinkSection->bSeldom && (SectionKind((size)iSection) != ASK65_Text))
			{
				Error(psObject->pcObject, psRelocation, "Refers to seldom rodata from outside seldom code", SectionName((size)iSection));
				continue;
			}
			if (FindSeldomTrampoline((size)iSection, (uint32)iValue) < 0)
			{
				psTrampoline = masSeldomTrampolines.Add();
				psTrampoline->uiSection = (size)iSection;
				psTrampoline->uiOffset = (uint32)iValue;
			}
		}
	}

	uiSize = masSeldomTrampolines.NumElements() * ASM65_SELDOM_TRAMPOLINE_BYTES;
	psSection = mcSeldom.GetSection(mcSeldom.AddSection("text.R_SeldomTrampolines", "", ASK65_Text));
	psSection->bKeep = true;
	psSection->uiAlignment = ASM65_SELDOM_TRAMPOLINE_BYTES;
	psSection->uiSize = (uint32)uiSize;
	psSection->cBytes.Resize(uiSize);
	for (i = 0; i < uiSize; i++)
	{
		psSection->cBytes.SetValue(i, ((i % ASM65_SELDOM_TRAMPOLINE_BYTES) == 0) ? ASM65_SELDOM_JML : 0);
	}
	psSymbol = mcSeldom.GetSymbol(mcSeldom.PutSymbol(ASM65_SELDOM_TRAMPOLINES));
	psSymbol->iSection = 0;
	psSymbol->iValue = 0;
	psSymbol->eBinding = AB65_Global;
	psSymbol = mcSeldom.GetSymbol(mcSeldom.PutSymbol(ASM65_SELDOM_TRAMPOLINES_END));
	psSymbol->iSection = 0;
	psSymbol->iValue = (int64)uiSize;
	psSymbol->eBinding = AB65_Global;

	muiSeldomObject = masObjects.NumElements();
	Include(&mcSeldom);
	psLinkSection = GetLinkSection(muiSeldomObject, 0);
	psLinkSection->bEarly = true;
	psLinkSection->bReached = true;
}


//////////////////////////////////////////////////////////////////////////
//
// The trampoline to uiOffset in the linker's section uiSection, -1 if
// there is none.
//
//////////////////////////////////////////////////////////////////////////
int32 CAsm65Linker::FindSeldomTrampoline(size uiSection, uint32 uiOffset)
{
	size					i;
	SAsm65SeldomTrampoline*	psTrampoline;

	for (i = 0; i < masSeldomTrampolines.NumElements(); i++)
	{
		psTrampoline = masSeldomTrampolines.Get(i);
		if ((psTrampoline->uiSection == uiSection) && (psTrampoline->uiOffset == uiOffset))
		{
			return (int32)i;
		}
	}
	return -1;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int64 CAsm65Linker::SeldomTrampolineAddress(int32 iTrampoline)
{
	return (int64)GetLinkSection(muiSeldomObject, 0)->uiAddress + (int64)iTrampoline * ASM65_SELDOM_TRAMPOLINE_BYTES;
}


//////////////////////////////////////////////////////////////////////////
//
// The seldom sections from address 0, text then rodata, in order, each
// aligned and kept in a bank.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::LayoutSeldom(void)
{
	SAsm65LinkObject*	psObject;
	SAsm65Section*		psSection;
	SAsm65LinkSection*	psLinkSection;
	uint64				uiAddress;
	size				i;
	size				j;
	int					iKind;
	EAsm65SectionKind	aeKinds[2];

	aeKinds[0] = ASK65_Text;
	aeKinds[1] = ASK65_ReadOnly;
	uiAddress = 0;
	for (iKind = 0; iKind < 2; iKind++)
	{
		for (i = 0; i < masObjects.NumElements(); i++)
		{
			psObject = masObjects.Get(i);
			for (j = 0; j < psObject->pcObject->NumSections(); j++)
			{
				psSection = psObject->pcObject->GetSection(j);
				psLinkSection = GetLinkSection(i, j);
				if (!psLinkSection->bSeldom || (psSection->eKind != aeKinds[iKind]))
				{
					continue;
				}
				uiAddress = (uiAddress + psSection->uiAlignment - 1) & ~(uint64)(psSection->uiAlignment - 1);
				if (!InBank(uiAddress, psSection->uiSize))
				{
					uiAddress = (uiAddress / muiBankSize + 1) * muiBankSize;
				}
				if ((muiBankSize != 0) && (psSection->eKind == ASK65_Text) && (psSection->uiSize > muiBankSize))
				{
					mcErrors.Add(psObject->pcObject->GetName(), 0, 0, "Code is bigger than a bank", psSection->szName.Text());
				}
				psLinkSection->uiAddress = (uint32)uiAddress;
				uiAddress += psSection->uiSize;
				maiSeldomPlacement.Add(SectionIndex(i, j));
			}
		}
	}
	if (uiAddress > 0x1000000ULL)
	{
		mcErrors.Add("link", 0, 0, "Seldom code is more than 16MB", NULL);
	}
	muiSeldomSize = (uint32)uiAddress;
}


//////////////////////////////////////////////////////////////////////////
//
// Each trampoline's operand: its place's offset in the module.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::FillSeldomTrampolines(void)
{
	SAsm65Section*			psSection;
	SAsm65SeldomTrampoline*	psTrampoline;
	uint32					uiTarget;
	size					i;
	size					k;

	psSection = mcSeldom.GetSection(0);
	for (i = 0; i < masSeldomTrampolines.NumElements(); i++)
	{
		psTrampoline = masSeldomTrampolines.Get(i);
		uiTarget = masSections.Get(psTrampoline->uiSection)->uiAddress + psTrampoline->uiOffset;
		for (k = 0; k < 3; k++)
		{
			psSection->cBytes.SetValue(i * ASM65_SELDOM_TRAMPOLINE_BYTES + 1 + k, (uint8)(uiTarget >> (8 * k)));
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The seldom sections' bytes, relocated as linked at address 0, to the
// seldom output.  A field holding a place in the module that isn't
// relative is a fixup, for the loader.  A place outside the module is
// written now: it mustn't be relative, nor in the bank of the field,
// since the module moves.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::RelocateSeldom(void)
{
	CArrayTemplate<CArrayUint8>	acBytes;
	CArrayUint8*				pcBytes;
	SAsm65LinkObject*			psObject;
	SAsm65Section*				psSection;
	SAsm65LinkSection*			psLinkSection;
	SAsm65LinkSection*			psTarget;
	SAsm65Relocation*			psRelocation;
	SAsm65Fixup*				psFixup;
	int64						iSection;
	int64						iValue;
	int64						iField;
	size						i;
	size						j;
	size						uiGlobal;
	uint8						k;
	CChars						szValue;

	acBytes.Init();
	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = 0; j < psObject->pcObject->NumSections(); j++)
		{
			pcBytes = acBytes.Add();
			pcBytes->Init();
			if (GetLinkSection(i, j)->bSeldom)
			{
				pcBytes->Copy(&psObject->pcObject->GetSection(j)->cBytes);
			}
		}
	}

	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = 0; j < psObject->pcObject->NumRelocations(); j++)
		{
			psRelocation = psObject->pcObject->GetRelocation(j);
			psSection = psObject->pcObject->GetSection(psRelocation->uiSection);
			psLinkSection = GetLinkSection(i, psRelocation->uiSection);
			if (!psLinkSection->bSeldom)
			{
				continue;
			}
			pcBytes = acBytes.Get(SectionIndex(i, psRelocation->uiSection));
			if ((uint64)psRelocation->uiOffset + psRelocation->uiBytes > pcBytes->NumElements())
			{
				Error(psObject->pcObject, psRelocation, "Relocation is outside its section", psSection->szName.Text());
				continue;
			}
			if (!TargetPlace(i, psRelocation, &iSection, &iValue))
			{
				continue;
			}
			iField = (int64)psLinkSection->uiAddress + psRelocation->uiOffset;
			psTarget = (iSection >= 0) ? masSections.Get((size)iSection) : NULL;
			if (psTarget && psTarget->bSeldom && SeldomAddressTaken(i, psRelocation, (size)iSection, iValue))
			{
				iValue = SeldomTrampolineAddress(FindSeldomTrampoline((size)iSection, (uint32)iValue));
			}
			else if (psTarget && psTarget->bSeldom)
			{
				iValue += psTarget->uiAddress;
				if (!psRelocation->bRelative)
				{
					psFixup = masSeldomFixups.Add();
					psFixup->uiAddress = (uint32)iField;
					psFixup->iImport = -1;
					psFixup->iValue = iValue;
					psFixup->uiBytes = psRelocation->uiBytes;
					psFixup->bSigned = psRelocation->bSigned;
					psFixup->bRelative = false;
					psFixup->uiForm = psRelocation->uiForm;
				}
			}
			else
			{
				if (psTarget)
				{
					iValue += psTarget->uiAddress;
				}
				if (psRelocation->bRelative)
				{
					Error(psObject->pcObject, psRelocation, "Seldom code refers relatively to a place outside it", psSection->szName.Text());
					continue;
				}
				if (psRelocation->uiForm == ASM65RF_InBank)
				{
					Error(psObject->pcObject, psRelocation, "Seldom code refers to a place outside it as in its own bank", psSection->szName.Text());
					continue;
				}
			}
			if (psRelocation->bRelative)
			{
				iValue -= iField;
			}
			if (!Asm65ApplyForm(psRelocation->uiForm, iField, &iValue))
			{
				Error(psObject->pcObject, psRelocation, "Address is not in the bank of the instruction using it", psSection->szName.Text());
				continue;
			}
			if (!Asm65Fits(iValue, psRelocation->uiBytes, psRelocation->bSigned))
			{
				szValue.Init();
				szValue.Append(iValue);
				Error(psObject->pcObject, psRelocation, "Relocated value does not fit", szValue.Text());
				szValue.Kill();
				continue;
			}
			for (k = 0; k < psRelocation->uiBytes; k++)
			{
				pcBytes->SetValue(psRelocation->uiOffset + k, (uint8)((uint64)iValue >> (8 * k)));
			}
		}
	}

	for (i = 0; i < maiSeldomPlacement.NumElements(); i++)
	{
		uiGlobal = maiSeldomPlacement.GetValue(i);
		pcBytes = acBytes.Get(uiGlobal);
		psLinkSection = masSections.Get(uiGlobal);
		for (j = 0; j < pcBytes->NumElements(); j++)
		{
			mcSeldomOutput.Write(psLinkSection->uiAddress + (uint32)j, pcBytes->GetValue(j));
		}
	}

	for (i = 0; i < acBytes.NumElements(); i++)
	{
		acBytes.Get(i)->Kill();
	}
	acBytes.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The seldom sections at their offsets in the module, and the symbols in
// them (those with a trampoline are in the symbols too, at it).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AppendMapSeldom(void)
{
	SAsm65LinkObject*		psObject;
	SAsm65ObjectSymbol*		psSymbol;
	SAsm65LinkSection*		psLinkSection;
	size					i;
	size					j;
	size					uiSection;
	size					uiObject;
	uint32					uiOffset;

	mszMap.Append("Seldom sections (offset in the module)\n");
	for (i = 0; i < maiSeldomPlacement.NumElements(); i++)
	{
		uiSection = maiSeldomPlacement.GetValue(i);
		uiObject = ObjectOfSection(uiSection);
		AppendMapSection(uiObject, uiSection - masObjects.Get(uiObject)->uiFirstSection, true);
	}
	mszMap.Append("Seldom symbols (offset in the module)\n");
	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = 0; j < psObject->pcObject->NumSymbols(); j++)
		{
			psSymbol = psObject->pcObject->GetSymbol(j);
			if (psSymbol->iSection < 0)
			{
				continue;
			}
			psLinkSection = GetLinkSection(i, psSymbol->iSection);
			if (!psLinkSection->bSeldom)
			{
				continue;
			}
			uiOffset = psLinkSection->uiAddress + (uint32)psSymbol->iValue;
			mszMap.Append("  0x");
			mszMap.AppendHexHiLo(&uiOffset, sizeof(uint32));
			mszMap.Append((psSymbol->eBinding != AB65_Local) ? " G " : " L ");
			mszMap.Append(psSymbol->szName.Text());
			mszMap.Append(" (");
			mszMap.Append(psObject->pcObject->GetName());
			mszMap.Append(")\n");
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The seldom sections' bytes at their offsets in the module, after Link.
//
//////////////////////////////////////////////////////////////////////////
CAsm65Output* CAsm65Linker::GetSeldomOutput(void)
{
	return &mcSeldomOutput;
}


//////////////////////////////////////////////////////////////////////////
//
// The module's size: where its last section ends.
//
//////////////////////////////////////////////////////////////////////////
uint32 CAsm65Linker::GetSeldomSize(void) const
{
	return muiSeldomSize;
}


//////////////////////////////////////////////////////////////////////////
//
// The fields of the module the loader writes, each the place in the
// module it holds (iValue, an offset: the loader adds the module's
// address) in the relocation's form.
//
//////////////////////////////////////////////////////////////////////////
size CAsm65Linker::NumSeldomFixups(void) const
{
	return masSeldomFixups.NumElements();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
SAsm65Fixup* CAsm65Linker::GetSeldomFixup(size uiIndex)
{
	return masSeldomFixups.Get(uiIndex);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
size CAsm65Linker::NumSeldomTrampolines(void) const
{
	return masSeldomTrampolines.NumElements();
}


//////////////////////////////////////////////////////////////////////////
//
// The module's line table and debug records, at its offsets.
//
//////////////////////////////////////////////////////////////////////////
CAsmDebugInfo* CAsm65Linker::GetSeldomDebugInfo(void)
{
	return &mcSeldomDebugInfo;
}
