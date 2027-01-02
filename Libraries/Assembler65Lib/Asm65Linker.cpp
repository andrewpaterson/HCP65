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
#include "Asm65C64Assembler.h"
#include "Asm65Linker.h"


//A symbol in the map.
struct SAsm65MapSymbol
{
	int64		iValue;
	const char*	szName;
	const char*	szObject;
	bool		bGlobal;
};


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static int CompareMapSymbols(const void* pvLeft, const void* pvRight)
{
	const SAsm65MapSymbol*	psLeft;
	const SAsm65MapSymbol*	psRight;

	psLeft = (const SAsm65MapSymbol*)pvLeft;
	psRight = (const SAsm65MapSymbol*)pvRight;
	if (psLeft->iValue != psRight->iValue)
	{
		return (psLeft->iValue < psRight->iValue) ? -1 : 1;
	}
	return StringCompare(psLeft->szName, psRight->szName);
}


//////////////////////////////////////////////////////////////////////////
//
// 0x0001001a (BaseLib hex is lower case)
//
//////////////////////////////////////////////////////////////////////////
static void AppendAddress(CChars* psz, uint32 uiAddress)
{
	psz->Append("0x");
	psz->AppendHexHiLo(&uiAddress, sizeof(uint32));
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::Init(void)
{
	int	i;

	mcErrors.Init();
	mapcInputs.Init();
	mapcLibraries.Init();
	masObjects.Init();
	masSections.Init();
	masSymbols.Init();
	mcSymbolIndices.Init();
	mcReferences.Init();
	mcUsedReferences.Init();
	mpcPulling = NULL;
	mcWantedNames.Init();
	mbUnreadable = false;
	maiRelocations.Init();
	mcGroups.Init();
	maszMissing.Init();
	maszMissingUsers.Init();
	maiPlacement.Init();
	muiNumAtPlacements = 0;
	mcStubs.Init("linker stubs");
	mapcResidents.Init();
	masUnits.Init();
	masTrampolines.Init();
	mcLazy.Init("lazy loader");
	mcLazyImage.Init();
	mbLazy = false;
	muiLazyEnd = 0;
	muiSectorSize = 0;
	muiFirstSector = 0;
	muiLazyObject = 0;

	for (i = 0; i < ASK65_NumKinds; i++)
	{
		mauiAddress[i] = 0;
		mabFixed[i] = false;
		mauiStart[i] = 0;
		mauiEnd[i] = 0;
	}
	mauiAddress[ASK65_Text] = ASM65_DEFAULT_TEXT_ADDRESS;
	mabFixed[ASK65_Text] = true;
	muiLimit = 0;
	muiBankSize = 0;
	mbStubMissing = false;
	mbRelocatable = false;
	masFixups.Init();
	miTargetImport = -1;
	mbTargetMoves = false;
	miStubOpcode = -1;
	mbRemoveUnused = false;
	maszForbidden.Init();
	maszKept.Init();
	mszForbiddenReason.Init();
	maiForbiddenUsers.Init();
	muiUsingSection = 0;
	mbLate = false;
	muiLateStart = 0;
	muiLateEnd = 0;
	muiLateUsed = 0;
	maszLateEntries.Init();
	meWalk = AW65_Used;
	mbSeldom = false;
	maszSeldomEntries.Init();
	maszSeldomForbidden.Init();
	maiWalkFrom.Init();
	maiSeldomPlacement.Init();
	masSeldomTrampolines.Init();
	mcSeldom.Init("seldom trampolines");
	muiSeldomObject = 0;
	muiSeldomSize = 0;
	mcSeldomOutput.Init();
	masSeldomFixups.Init();
	mcSeldomDebugInfo.Init();

	mcOutput.Init();
	mszMap.Init();
	mcDebugInfo.Init();
}


//////////////////////////////////////////////////////////////////////////
//
// The objects and libraries added belong to the caller.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::Kill(void)
{
	size	i;

	mcDebugInfo.Kill();
	mszMap.Kill();
	mcOutput.Kill();

	mcSeldomDebugInfo.Kill();
	masSeldomFixups.Kill();
	mcSeldomOutput.Kill();
	mcSeldom.Kill();
	masSeldomTrampolines.Kill();
	maiSeldomPlacement.Kill();
	maiWalkFrom.Kill();
	maszSeldomForbidden.Kill();
	maszSeldomEntries.Kill();
	maszLateEntries.Kill();
	maiForbiddenUsers.Kill();
	mszForbiddenReason.Kill();
	maszKept.Kill();
	maszForbidden.Kill();
	masFixups.Kill();

	mcLazyImage.Kill();
	mcLazy.Kill();
	masTrampolines.Kill();
	masUnits.Kill();
	mapcResidents.Kill();
	mcStubs.Kill();
	maiPlacement.Kill();
	maszMissingUsers.Kill();
	maszMissing.Kill();
	mcGroups.Kill();
	maiRelocations.Kill();
	mcWantedNames.Kill();
	mcUsedReferences.Kill();
	mcReferences.Kill();
	mcSymbolIndices.Kill();
	for (i = 0; i < masSymbols.NumElements(); i++)
	{
		masSymbols.Get(i)->szName.Kill();
	}
	masSymbols.Kill();
	masSections.Kill();
	masObjects.Kill();
	mapcLibraries.Kill();
	mapcInputs.Kill();
	mcErrors.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Objects are always linked, in the order they are added.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AddObject(CAsmObject* pcObject)
{
	mapcInputs.Add((CAsm65Object*)pcObject);
}


//////////////////////////////////////////////////////////////////////////
//
// An object whose code is always in the core, never loaded lazily (SetLazy): a start
// up, interrupt handlers.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AddResidentObject(CAsmObject* pcObject)
{
	mapcInputs.Add((CAsm65Object*)pcObject);
	mapcResidents.Add((CAsm65Object*)pcObject);
}


//////////////////////////////////////////////////////////////////////////
//
// A library's objects are linked when they define a name that is still needed.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AddLibrary(CAsmLibrary* pcLibrary)
{
	mapcLibraries.Add((CAsm65Library*)pcLibrary);
}


//////////////////////////////////////////////////////////////////////////
//
// The text's address: SetAddress's for ASK65_Text.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::SetTextAddress(uint32 uiAddress)
{
	SetAddress(ASK65_Text, uiAddress);
}


//////////////////////////////////////////////////////////////////////////
//
// Places a kind of section at an address instead of after the kind before it.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::SetAddress(EAsm65SectionKind eKind, uint32 uiAddress)
{
	mauiAddress[eKind] = uiAddress;
	mabFixed[eKind] = true;
}


//////////////////////////////////////////////////////////////////////////
//
// The program must end at or below uiLimit (0 for no limit).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::SetLimit(uint32 uiLimit)
{
	muiLimit = uiLimit;
}


//////////////////////////////////////////////////////////////////////////
//
// Sections no bigger than a bank are kept inside one (0 for no banks).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::SetBankSize(uint32 uiBankSize)
{
	muiBankSize = uiBankSize;
}


//////////////////////////////////////////////////////////////////////////
//
// Names that nothing defines become the address of a stp instead of errors.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::SetStubMissing(bool bStubMissing)
{
	mbStubMissing = bStubMissing;
}


//////////////////////////////////////////////////////////////////////////
//
// The section that defines szName is used even if nothing in the link
// refers to it (see SetRemoveUnused): an entry its loader calls.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::KeepSymbol(const char* szName)
{
	maszKept.Add(szName);
}


//////////////////////////////////////////////////////////////////////////
//
// Names that nothing defines are imports (never stubbed, whatever
// SetStubMissing says) and the fields that change when the link is moved
// are kept as fixups (SAsm65Fixup), for a loader that puts the link at
// another address.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::SetRelocatable(bool bRelocatable)
{
	mbRelocatable = bRelocatable;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
size CAsm65Linker::NumFixups(void) const
{
	return masFixups.NumElements();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
SAsm65Fixup* CAsm65Linker::GetFixup(size uiIndex)
{
	return masFixups.Get(uiIndex);
}


//////////////////////////////////////////////////////////////////////////
//
// The stub's stp for another processor (the W65C816's is $DB): the 65C64's
// stp is different bytes, which a W65C816 runs as something else.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::SetStubOpcode(uint8 uiOpcode)
{
	miStubOpcode = uiOpcode;
}


//////////////////////////////////////////////////////////////////////////
//
// Links only the sections that are used: keep sections and init and fini sections
// (not associated with another section), the sections their relocations reach, and
// so on.  An associated section is used when the section it is associated with is.
// A name only unused sections need is not missing.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::SetRemoveUnused(bool bRemoveUnused)
{
	mbRemoveUnused = bRemoveUnused;
}


//////////////////////////////////////////////////////////////////////////
//
// No used section of another object may use what the object named
// szObjectName (as its name ends) defines: each one that does is an error,
// "szReason: the section uses the symbol".  Only with SetRemoveUnused (it is
// found while the used sections are marked).  A W65C816 kernal forbids the
// soft float, for one.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::ForbidObject(const char* szObjectName, const char* szReason)
{
	maszForbidden.Add(szObjectName);
	mszForbiddenReason.Set(szReason);
}


//////////////////////////////////////////////////////////////////////////
//
// Code the program loads itself goes from uiStart up to uiEnd: the text
// sections only a late entry (AddLateEntry) leads to.  It needs unused
// sections removed (SetRemoveUnused), and isn't for a lazy program.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::SetLate(uint32 uiStart, uint32 uiEnd)
{
	mbLate = true;
	muiLateStart = uiStart;
	muiLateEnd = uiEnd;
	muiLateUsed = uiStart;
}


//////////////////////////////////////////////////////////////////////////
//
// A global the program calls only once its late code is loaded.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AddLateEntry(const char* szName)
{
	maszLateEntries.Add(szName);
}


//////////////////////////////////////////////////////////////////////////
//
// Includes the objects and the library objects they need, works out what is used
// (SetRemoveUnused), stubs or reports what is missing, places the sections, works out
// the symbols and writes the relocated bytes to the output and the map.  Call once.
// When unused sections are removed, a library object is only included for a name a
// used section needs.  Objects in files (CAsm65Object::UseFile) are read as they are
// needed and are as they were after it, so they can be linked again.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::Link(void)
{
	bool	bResult;

	bResult = LinkInputs();
	DropObjects(AOP65_Names);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::LinkInputs(void)
{
	size	i;

	for (i = 0; i < mapcInputs.NumElements(); i++)
	{
		Include(mapcInputs.GetPtr(i));
	}
	if (mbRemoveUnused)
	{
		do
		{
			MarkUsed();
		}
		while (PullLibraries(&mcUsedReferences));
	}
	else
	{
		PullLibraries(&mcReferences);
	}
	if (mbUnreadable)
	{
		return false;
	}
	FindMissing(mbRemoveUnused ? &mcUsedReferences : &mcReferences);
	AddStubs();
	if (mbLate)
	{
		MarkEarly();
	}
	if (mbSeldom && (mcErrors.NumErrors() == 0))
	{
		MarkSeldom();
		CheckForbidden();
	}
	if (mcErrors.NumErrors() != 0)
	{
		return false;
	}
	if (mbLazy)
	{
		PlanLazy();
		if (mcErrors.NumErrors() != 0)
		{
			return false;
		}
	}
	if (mbSeldom)
	{
		PlanSeldom();
	}

	Layout();
	if (mbSeldom)
	{
		LayoutSeldom();
		FillSeldomTrampolines();
	}
	DefineLinkerSymbols();
	ResolveSymbols();
	if (mcErrors.NumErrors() != 0)
	{
		return false;
	}

	Relocate();
	if (mbSeldom)
	{
		RelocateSeldom();
	}
	if (mbUnreadable)
	{
		return false;
	}
	DropObjects(AOP65_Relocations);
	WriteMap();
	BuildDebugInfo(&mcDebugInfo, false);
	if (mbSeldom)
	{
		BuildDebugInfo(&mcSeldomDebugInfo, true);
	}
	return mcErrors.NumErrors() == 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Has ePart of the object in memory, from its file if it is in one.  False, with an
// error, if it can't be read.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::ReadObject(CAsm65Object* pcObject, EAsm65ObjectPart ePart)
{
	if (pcObject->ReadPart(ePart))
	{
		return true;
	}
	mcErrors.Add(pcObject->GetName(), 0, 0, "The object's file can't be read, or has changed since it was made");
	mbUnreadable = true;
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Frees ePart of the objects that are in files.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::DropObjects(EAsm65ObjectPart ePart)
{
	size	i;

	for (i = 0; i < masObjects.NumElements(); i++)
	{
		masObjects.Get(i)->pcObject->DropPart(ePart);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Adds the object's sections (dropping COMDAT copies already kept from an earlier
// object), its global definitions and the names it needs.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::Include(CAsm65Object* pcObject)
{
	SAsm65LinkObject*		psObject;
	SAsm65LinkSection*		psLinkSection;
	SAsm65Section*			psSection;
	SAsm65ObjectSymbol*		psSymbol;
	SAsm65LinkSymbol*		psGlobal;
	uint32*					puiGroup;
	uint32					uiGroupObject;
	size					uiObject;
	size					i;
	CChars					szMessage;

	if (!ReadObject(pcObject, AOP65_Relocations))
	{
		return;
	}
	uiObject = masObjects.NumElements();
	psObject = masObjects.Add();
	psObject->pcObject = pcObject;
	psObject->uiFirstSection = masSections.NumElements();

	for (i = 0; i < pcObject->NumSections(); i++)
	{
		psSection = pcObject->GetSection(i);
		psLinkSection = masSections.Add();
		psLinkSection->uiAddress = 0;
		psLinkSection->bKept = true;
		psLinkSection->bUsed = true;
		psLinkSection->bEarly = false;
		psLinkSection->bLate = false;
		psLinkSection->bReached = false;
		psLinkSection->bSeldom = false;
		psLinkSection->bWalked = false;
		psLinkSection->iUnit = -1;
		psLinkSection->uiFirstRelocation = 0;
		psLinkSection->uiNumRelocations = 0;
		psLinkSection->sBytes.uiSegment = 0;
		psLinkSection->sBytes.uiOffset = 0;
		if (!psSection->szGroup.Empty())
		{
			puiGroup = mcGroups.Get(psSection->szGroup.Text());
			if (puiGroup == NULL)
			{
				uiGroupObject = (uint32)uiObject;
				mcGroups.Put(psSection->szGroup.Text(), &uiGroupObject);
			}
			else if (*puiGroup != uiObject)
			{
				psLinkSection->bKept = false;
			}
		}
	}

	for (i = 0; i < pcObject->NumSymbols(); i++)
	{
		psSymbol = pcObject->GetSymbol(i);
		if (psSymbol->iSection == ASM65_SECTION_UNDEFINED)
		{
			AddReference(&mcReferences, psSymbol->szName.Text(), psSymbol->eBinding != AB65_Weak, uiObject);
			continue;
		}
		if (psSymbol->eBinding == AB65_Local)
		{
			continue;
		}
		if ((psSymbol->iSection >= 0) && !GetLinkSection(uiObject, psSymbol->iSection)->bKept)
		{
			continue;
		}

		psGlobal = GetGlobal(psSymbol->szName.Text());
		if (psGlobal == NULL)
		{
			AddGlobal(psSymbol->szName.Text(), (int32)uiObject, (uint32)i, psSymbol->eBinding == AB65_Weak, 0);
		}
		else if (psGlobal->bWeak && (psSymbol->eBinding == AB65_Global))
		{
			psGlobal->iObject = (int32)uiObject;
			psGlobal->uiSymbol = (uint32)i;
			psGlobal->bWeak = false;
		}
		else if (!psGlobal->bWeak && (psSymbol->eBinding == AB65_Global))
		{
			szMessage.Init("Symbol is also defined in ");
			szMessage.Append(masObjects.Get(psGlobal->iObject)->pcObject->GetName());
			mcErrors.Add(pcObject->GetName(), 0, 0, szMessage.Text(), psSymbol->szName.Text());
			szMessage.Kill();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::IsIncluded(CAsm65Object* pcObject)
{
	size	i;

	for (i = 0; i < masObjects.NumElements(); i++)
	{
		if (masObjects.Get(i)->pcObject == pcObject)
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// True when the object defines a name in pcReferences that is needed (not only
// weakly) and that nothing defines yet.  The names of one in a file are only read if
// their hashes say it may.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::Wanted(CAsm65Object* pcObject, CAsm65LinkReferences* pcReferences)
{
	size					i;
	SAsm65ObjectSymbol*		psSymbol;
	SAsm65LinkReference*	psReference;

	if (!pcObject->MayDefine(&mcWantedNames) || !ReadObject(pcObject, AOP65_Names))
	{
		return false;
	}
	for (i = 0; i < pcObject->NumSymbols(); i++)
	{
		psSymbol = pcObject->GetSymbol(i);
		if ((psSymbol->iSection == ASM65_SECTION_UNDEFINED) || (psSymbol->eBinding == AB65_Local))
		{
			continue;
		}
		psReference = pcReferences->Get(psSymbol->szName.Text());
		if (psReference && psReference->bStrong && (GetGlobal(psSymbol->szName.Text()) == NULL))
		{
			return true;
		}
	}
	pcObject->DropPart(AOP65_Names);
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Includes the library objects pcReferences needs, until no more are needed (a
// library object can need a name from an earlier library).  Returns true if any were
// included.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::PullLibraries(CAsm65LinkReferences* pcReferences)
{
	bool			bChanged;
	bool			bIncluded;
	size			i;
	size			j;
	CAsm65Library*	pcLibrary;
	CAsm65Object*	pcObject;

	bIncluded = false;
	mpcPulling = pcReferences;
	do
	{
		bChanged = false;
		HashWantedNames();
		for (i = 0; i < mapcLibraries.NumElements(); i++)
		{
			pcLibrary = mapcLibraries.GetPtr(i);
			for (j = 0; j < pcLibrary->NumObjects(); j++)
			{
				pcObject = pcLibrary->GetObject(j);
				if (!IsIncluded(pcObject) && Wanted(pcObject, pcReferences))
				{
					Include(pcObject);
					bChanged = true;
					bIncluded = true;
				}
			}
		}
	}
	while (bChanged && !mbUnreadable);
	mpcPulling = NULL;
	return bIncluded && !mbUnreadable;
}


//////////////////////////////////////////////////////////////////////////
//
// The hashes of the names an object is wanted for: those needed (not only weakly) that
// nothing defines yet.  What the objects included after this need is added (AddReference);
// what they define stays, until the next.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::HashWantedNames(void)
{
	size		i;
	const char*	szName;
	uint64		uiHash;

	mcWantedNames.ReInit();
	for (i = 0; i < mpcPulling->NumElements(); i++)
	{
		szName = mpcPulling->GetKey(i);
		if (mpcPulling->GetValue(i)->bStrong && !GetGlobal(szName))
		{
			uiHash = Asm65NameHash(szName);
			mcWantedNames.Add(&uiHash);
		}
	}
}


#define ASK65_NUM_LINKER_SYMBOLS	(ASK65_NumKinds * 2 + 3)		//__<kind>_start and _end, __end, __late_start and __late_end.


//////////////////////////////////////////////////////////////////////////
//
// The linker's own symbols: __<kind>_start and __<kind>_end for each kind
// (iIndex 0 to 2 * ASK65_NumKinds - 1), then __end, __late_start and
// __late_end.
//
//////////////////////////////////////////////////////////////////////////
static void LinkerSymbolName(CChars* psz, int iIndex)
{
	psz->Init("__");
	if (iIndex == ASK65_NumKinds * 2)
	{
		psz->Append("end");
	}
	else if (iIndex == ASK65_NumKinds * 2 + 1)
	{
		psz->Append("late_start");
	}
	else if (iIndex == ASK65_NumKinds * 2 + 2)
	{
		psz->Append("late_end");
	}
	else
	{
		psz->Append(Asm65SectionKindName((EAsm65SectionKind)(iIndex / 2)));
		psz->Append((iIndex % 2 == 0) ? "_start" : "_end");
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::IsLinkerSymbol(const char* szName)
{
	int		i;
	CChars	szLinkerName;
	bool	bResult;

	bResult = false;
	for (i = 0; (i < (mbLate ? ASK65_NUM_LINKER_SYMBOLS : ASK65_NumKinds * 2 + 1)) && !bResult; i++)
	{
		LinkerSymbolName(&szLinkerName, i);
		bResult = szLinkerName.Equals(szName);
		szLinkerName.Kill();
	}
	if (mbSeldom && !bResult)
	{
		//Defined once the trampolines are planned (PlanSeldom), after the missing names are found.
		bResult = (StringCompare(szName, ASM65_SELDOM_TRAMPOLINES) == 0) || (StringCompare(szName, ASM65_SELDOM_TRAMPOLINES_END) == 0);
	}
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Names needed (not only weakly) that nothing defines.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::FindMissing(CAsm65LinkReferences* pcReferences)
{
	size					i;
	const char*				szName;
	SAsm65LinkReference*	psReference;

	for (i = 0; i < pcReferences->NumElements(); i++)
	{
		szName = pcReferences->GetKey(i);
		psReference = pcReferences->GetValue(i);
		if (!psReference->bStrong || GetGlobal(szName) || IsLinkerSymbol(szName))
		{
			continue;
		}
		maszMissing.Add(szName);
		maszMissingUsers.Add(masObjects.Get(psReference->uiObject)->pcObject->GetName());
		if (!mbStubMissing && !mbRelocatable)
		{
			mcErrors.Add(masObjects.Get(psReference->uiObject)->pcObject->GetName(), 0, 0, "Undefined symbol", szName);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Notes that uiObject needs szName (bStrong when not only weakly).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AddReference(CAsm65LinkReferences* pcReferences, const char* szName, bool bStrong, size uiObject)
{
	SAsm65LinkReference*	psReference;
	bool					bAdded;
	uint64					uiHash;

	psReference = pcReferences->FindOrAdd(szName, (size)strlen(szName), &bAdded);
	if (bAdded)
	{
		psReference->bStrong = bStrong;
		psReference->uiObject = uiObject;
	}
	else if (bStrong)
	{
		psReference->bStrong = true;
	}
	if (bStrong && (pcReferences == mpcPulling))
	{
		uiHash = Asm65NameHash(szName);
		mcWantedNames.Add(&uiHash);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Groups the relocations by section: each section's are uiNumRelocations indices
// (into its object's relocations) from uiFirstRelocation in maiRelocations.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::IndexRelocations(void)
{
	size				i;
	size				j;
	size				uiNext;
	SAsm65LinkObject*	psObject;
	SAsm65LinkSection*	psLinkSection;
	SAsm65Relocation*	psRelocation;

	for (i = 0; i < masSections.NumElements(); i++)
	{
		masSections.Get(i)->uiNumRelocations = 0;
	}
	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = 0; j < psObject->pcObject->NumRelocations(); j++)
		{
			GetLinkSection(i, psObject->pcObject->GetRelocation(j)->uiSection)->uiNumRelocations++;
		}
	}

	uiNext = 0;
	for (i = 0; i < masSections.NumElements(); i++)
	{
		psLinkSection = masSections.Get(i);
		psLinkSection->uiFirstRelocation = uiNext;
		uiNext += psLinkSection->uiNumRelocations;
		psLinkSection->uiNumRelocations = 0;
	}

	maiRelocations.Resize(uiNext);
	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = 0; j < psObject->pcObject->NumRelocations(); j++)
		{
			psRelocation = psObject->pcObject->GetRelocation(j);
			psLinkSection = GetLinkSection(i, psRelocation->uiSection);
			maiRelocations.SetValue(psLinkSection->uiFirstRelocation + psLinkSection->uiNumRelocations, j);
			psLinkSection->uiNumRelocations++;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Marks the used sections (see SetRemoveUnused) and notes the names they need that
// no included object defines.  It starts again each time it is called.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::MarkUsed(void)
{
	size	i;

	IndexRelocations();
	for (i = 0; i < masSections.NumElements(); i++)
	{
		masSections.Get(i)->bUsed = false;
	}
	mcUsedReferences.ReInit();
	Walk(AW65_Used);
}


//////////////////////////////////////////////////////////////////////////
//
// Marks the used sections that are early: those the roots lead to without
// a late or seldom entry on the way.  The used text sections that aren't
// are late (unless they are seldom, MarkSeldom).
// A late entry that is early anyway (reached some other way, or through
// its own object without its name) is an error: its code would be early,
// and so everything it calls.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::MarkEarly(void)
{
	SAsm65LinkObject*	psObject;
	SAsm65Section*		psSection;
	SAsm65LinkSection*	psLinkSection;
	size				i;
	size				j;

	if (!mbRemoveUnused || mbLazy)
	{
		mcErrors.Add("link", 0, 0, "A late region needs unused sections removed, and a program that isn't lazy");
		return;
	}
	for (i = 0; i < masSections.NumElements(); i++)
	{
		masSections.Get(i)->bEarly = false;
	}
	Walk(AW65_Early);

	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = 0; j < psObject->pcObject->NumSections(); j++)
		{
			psSection = psObject->pcObject->GetSection(j);
			psLinkSection = GetLinkSection(i, j);
			psLinkSection->bLate = IsPlaced(psLinkSection) && !psLinkSection->bEarly && (psSection->eKind == ASK65_Text) && !psSection->bAt;
		}
	}
	CheckEntries(&maszLateEntries, &SAsm65LinkSection::bLate, "A late entry isn't defined", "A late entry is reached before the late code is loaded");
}


//////////////////////////////////////////////////////////////////////////
//
// Each of paszEntries must be defined (else szUndefined) and in a section
// whose pbIn is set (else szReached): late code's, or seldom code's.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::CheckEntries(CArrayChars* paszEntries, bool SAsm65LinkSection::* pbIn, const char* szUndefined, const char* szReached)
{
	size	i;
	int64	iSection;

	for (i = 0; i < paszEntries->NumElements(); i++)
	{
		if (!GlobalSection(paszEntries->GetText(i), &iSection))
		{
			mcErrors.Add("link", 0, 0, szUndefined, paszEntries->GetText(i));
		}
		else if ((iSection < 0) || !(masSections.Get((size)iSection)->*pbIn))
		{
			mcErrors.Add("link", 0, 0, szReached, paszEntries->GetText(i));
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The section (an index into masSections) of the global szName into
// *piSection, -1 if it is a value in none.  False if no object defines
// it.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::GlobalSection(const char* szName, int64* piSection)
{
	SAsm65LinkSymbol*	psGlobal;
	SAsm65ObjectSymbol*	psSymbol;

	*piSection = -1;
	psGlobal = GetGlobal(szName);
	if ((psGlobal == NULL) || (psGlobal->iObject < 0))
	{
		return false;
	}
	psSymbol = masObjects.Get((size)psGlobal->iObject)->pcObject->GetSymbol(psGlobal->uiSymbol);
	if (psSymbol->iSection >= 0)
	{
		*piSection = (int64)SectionIndex((size)psGlobal->iObject, (size)psSymbol->iSection);
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether szName is one of paszEntries (AddLateEntry's or
// AddSeldomEntry's), or one of its register entries (_Name.ax: the
// compiler's entry taking its arguments in registers, which is what a
// direct call uses).
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::IsEntry(CArrayChars* paszEntries, const char* szName)
{
	size		i;
	const char*	szEntry;
	size		uiLength;

	for (i = 0; i < paszEntries->NumElements(); i++)
	{
		szEntry = paszEntries->GetText(i);
		uiLength = strlen(szEntry);
		if ((strncmp(szEntry, szName, uiLength) == 0) && ((szName[uiLength] == '\0') || (szName[uiLength] == '.')))
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Marks what the roots lead to (kept sections, init and fini sections not
// associated with another, KeepSymbol's), following every relocation: as
// used (MarkUsed), or as early (MarkEarly, which doesn't follow a late or
// seldom entry) or reached (MarkSeldom, which doesn't follow a seldom
// entry).  Those two mark only used sections, and have every used init and
// fini section as a root: a global's constructor runs at the start even
// when only late code uses the global.  eWalk says which; the walk is
// AW65_Used again after.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::Walk(EAsm65Walk eWalk)
{
	CArraySize	aiWork;

	meWalk = eWalk;
	aiWork.Init();
	WalkRoots(&aiWork);
	Follow(&aiWork);
	aiWork.Kill();
	meWalk = AW65_Used;
}


//////////////////////////////////////////////////////////////////////////
//
// The roots Walk starts from.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::WalkRoots(CArraySize* paiWork)
{
	SAsm65LinkObject*	psObject;
	SAsm65Section*		psSection;
	size				i;
	size				j;
	int64				iSection;

	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = 0; j < psObject->pcObject->NumSections(); j++)
		{
			psSection = psObject->pcObject->GetSection(j);
			//Every init entry that is linked runs at the start, before late code is loaded: an associated one too.
			if (psSection->bKeep || (((psSection->eKind == ASK65_Init) || (psSection->eKind == ASK65_Fini) || (psSection->eKind == ASK65_ThreadInit)) &&
				((psSection->iAssociated < 0) || (meWalk != AW65_Used))))
			{
				UseSection(SectionIndex(i, j), paiWork);
			}
		}
	}
	for (i = 0; i < maszKept.NumElements(); i++)
	{
		if (GlobalSection(maszKept.GetText(i), &iSection) && (iSection >= 0))
		{
			UseSection((size)iSection, paiWork);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Follows the relocations of the sections in paiWork, and of those they
// lead to, and the sections associated with one marked.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::Follow(CArraySize* paiWork)
{
	SAsm65LinkObject*	psObject;
	SAsm65Section*		psSection;
	SAsm65LinkSection*	psLinkSection;
	SAsm65LinkSection*	psAssociated;
	size				uiSection;
	size				uiObject;
	size				i;
	size				j;
	bool				bAdded;

	do
	{
		while (paiWork->NumElements() > 0)
		{
			uiSection = paiWork->Pop();
			uiObject = ObjectOfSection(uiSection);
			psObject = masObjects.Get(uiObject);
			psLinkSection = masSections.Get(uiSection);
			muiUsingSection = uiSection;
			for (i = 0; i < psLinkSection->uiNumRelocations; i++)
			{
				UseTarget(uiObject, psObject->pcObject->GetRelocation(maiRelocations.GetValue(psLinkSection->uiFirstRelocation + i)), paiWork);
			}
		}

		//Associated sections whose section is marked.
		bAdded = false;
		for (i = 0; i < masObjects.NumElements(); i++)
		{
			psObject = masObjects.Get(i);
			for (j = 0; j < psObject->pcObject->NumSections(); j++)
			{
				psSection = psObject->pcObject->GetSection(j);
				if (psSection->iAssociated < 0)
				{
					continue;
				}
				psLinkSection = GetLinkSection(i, j);
				psAssociated = GetLinkSection(i, psSection->iAssociated);
				if (!*WalkFlag(psLinkSection) && *WalkFlag(psAssociated))
				{
					muiUsingSection = SectionIndex(i, psSection->iAssociated);
					UseSection(SectionIndex(i, j), paiWork);
					bAdded = true;
				}
			}
		}
	}
	while (bAdded);
}


//////////////////////////////////////////////////////////////////////////
//
// The flag the walk (meWalk) marks a section with.
//
//////////////////////////////////////////////////////////////////////////
bool* CAsm65Linker::WalkFlag(SAsm65LinkSection* psLinkSection)
{
	switch (meWalk)
	{
	case AW65_Early:		return &psLinkSection->bEarly;
	case AW65_Reached:		return &psLinkSection->bReached;
	case AW65_Forbidden:	return &psLinkSection->bWalked;
	default:				return &psLinkSection->bUsed;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Marks the section and adds it to paiWork.  The forbidden roots' walk
// notes where it came from (muiUsingSection) and stops at seldom code,
// an error naming the way there.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::UseSection(size uiSection, CArraySize* paiWork)
{
	SAsm65LinkSection*	psLinkSection;
	CChars				szPath;

	psLinkSection = masSections.Get(uiSection);
	if (meWalk == AW65_Used)
	{
		if (psLinkSection->bKept && !psLinkSection->bUsed)
		{
			psLinkSection->bUsed = true;
			paiWork->Add(uiSection);
		}
		return;
	}
	if (!IsPlaced(psLinkSection) || *WalkFlag(psLinkSection))
	{
		return;
	}
	*WalkFlag(psLinkSection) = true;
	if (meWalk == AW65_Forbidden)
	{
		maiWalkFrom.SetValue(uiSection, muiUsingSection);
		if (psLinkSection->bSeldom)
		{
			szPath.Init();
			ForbiddenPath(uiSection, &szPath);
			mcErrors.Add("link", 0, 0, "Seldom code is reached from a root that must not reach it", szPath.Text());
			szPath.Kill();
			return;
		}
	}
	paiWork->Add(uiSection);
}


//////////////////////////////////////////////////////////////////////////
//
// Uses the section a relocation reaches, or notes the name it needs if no object
// defines it.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::UseTarget(size uiObject, SAsm65Relocation* psRelocation, CArraySize* paiWork)
{
	CAsm65Object*		pcObject;
	SAsm65ObjectSymbol*	psSymbol;
	SAsm65LinkSymbol*	psGlobal;

	pcObject = masObjects.Get(uiObject)->pcObject;
	if (psRelocation->iTargetSection != ASM65_TARGET_SYMBOL)
	{
		UseSection(SectionIndex(uiObject, psRelocation->iTargetSection), paiWork);
		return;
	}

	psSymbol = pcObject->GetSymbol(psRelocation->uiTargetSymbol);
	if ((psSymbol->eBinding == AB65_Local) && (psSymbol->iSection != ASM65_SECTION_UNDEFINED))
	{
		if (psSymbol->iSection >= 0)
		{
			UseSection(SectionIndex(uiObject, psSymbol->iSection), paiWork);
		}
		return;
	}

	psGlobal = GetGlobal(psSymbol->szName.Text());
	if (meWalk != AW65_Used)
	{
		if (psGlobal == NULL)
		{
			return;
		}
		if ((meWalk == AW65_Early) && (IsEntry(&maszLateEntries, psSymbol->szName.Text()) || IsEntry(&maszSeldomEntries, psSymbol->szName.Text())))
		{
			return;
		}
		if ((meWalk == AW65_Reached) && IsEntry(&maszSeldomEntries, psSymbol->szName.Text()))
		{
			return;
		}
	}
	else if (psGlobal == NULL)
	{
		AddReference(&mcUsedReferences, psSymbol->szName.Text(), psSymbol->eBinding != AB65_Weak, uiObject);
		return;
	}
	if (psGlobal->iObject >= 0)
	{
		if ((meWalk == AW65_Used) && (maszForbidden.NumElements() > 0) && IsForbidden((size)psGlobal->iObject) && !IsForbidden(uiObject))
		{
			ForbiddenUse(uiObject, psRelocation, psSymbol->szName.Text());
		}
		psSymbol = masObjects.Get(psGlobal->iObject)->pcObject->GetSymbol(psGlobal->uiSymbol);
		if (psSymbol->iSection >= 0)
		{
			UseSection(SectionIndex(psGlobal->iObject, psSymbol->iSection), paiWork);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Whether uiObject is one ForbidObject named.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::IsForbidden(size uiObject)
{
	CChars	szName;
	size	i;
	bool	bForbidden;

	szName.Init(masObjects.Get(uiObject)->pcObject->GetName());
	bForbidden = false;
	for (i = 0; (i < maszForbidden.NumElements()) && !bForbidden; i++)
	{
		bForbidden = szName.EndsWithIgnoreCase(maszForbidden.GetText(i));
	}
	szName.Kill();
	return bForbidden;
}


//////////////////////////////////////////////////////////////////////////
//
// The used section MarkUsed is following (of uiObject) uses szName, which a
// forbidden object defines: an error naming the section, once.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::ForbiddenUse(size uiObject, SAsm65Relocation* psRelocation, const char* szName)
{
	SAsm65LinkObject*	psObject;
	SAsm65Section*		psSection;
	CChars				szDetail;
	size				i;

	for (i = 0; i < maiForbiddenUsers.NumElements(); i++)
	{
		if (maiForbiddenUsers.GetValue(i) == muiUsingSection)
		{
			return;
		}
	}
	maiForbiddenUsers.Add(muiUsingSection);
	psObject = masObjects.Get(uiObject);
	psSection = GetSection(muiUsingSection);
	szDetail.Init(psSection->szName.Text());
	szDetail.Append(" uses ");
	szDetail.Append(szName);
	Error(psObject->pcObject, psRelocation, mszForbiddenReason.Empty() ? "Forbidden symbol used" : mszForbiddenReason.Text(), szDetail.Text());
	szDetail.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A kept and used section is placed.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::IsPlaced(SAsm65LinkSection* psLinkSection)
{
	return psLinkSection->bKept && psLinkSection->bUsed;
}


//////////////////////////////////////////////////////////////////////////
//
// A placed section that is in the core (not a lazy unit or seldom code).
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::IsCore(SAsm65LinkSection* psLinkSection)
{
	return IsPlaced(psLinkSection) && (psLinkSection->iUnit < 0) && !psLinkSection->bSeldom;
}


//////////////////////////////////////////////////////////////////////////
//
// One stp that every missing name is defined as.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AddStubs(void)
{
	CAsm65C64Assembler		cAssembler;
	SAsm65Segment*		psSegment;
	SAsm65Section*		psSection;
	SAsm65ObjectSymbol*	psSymbol;
	size				i;

	if (!mbStubMissing || mbRelocatable || (maszMissing.NumElements() == 0))
	{
		return;
	}

	psSection = mcStubs.GetSection(mcStubs.AddSection("text", "", ASK65_Text));
	if (miStubOpcode >= 0)
	{
		psSection->cBytes.Add((uint8)miStubOpcode);
	}
	else
	{
		cAssembler.Init();
		cAssembler.Assemble("stp");
		psSegment = cAssembler.GetOutput()->GetSegment(0);
		psSection->cBytes.Copy(&psSegment->cBytes);
		cAssembler.Kill();
	}
	psSection->uiSize = (uint32)psSection->cBytes.NumElements();
	psSection->uiAlignment = 2;

	for (i = 0; i < maszMissing.NumElements(); i++)
	{
		psSymbol = mcStubs.GetSymbol(mcStubs.PutSymbol(maszMissing.GetText(i)));
		psSymbol->iSection = 0;
		psSymbol->iValue = 0;
		psSymbol->eBinding = AB65_Global;
	}
	Include(&mcStubs);
}


//////////////////////////////////////////////////////////////////////////
//
// Places the core's sections kind by kind, each at its alignment, and checks the kinds
// don't overlap or pass the limit.  Code that doesn't fit the rest of its bank goes in the
// next, and the sections after it that do fit go in the gap (FillBank).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::Layout(void)
{
	uint64				uiAddress;
	int					iKind;
	int					iPlaced;
	int					iOther;
	size				i;
	size				j;
	SAsm65LinkObject*	psObject;
	SAsm65Section*		psSection;
	SAsm65LinkSection*	psLinkSection;
	CChars				szMessage;
	bool				bFirst;
	bool*				pbPlaced;
	uint64				uiNext;

	pbPlaced = (bool*)calloc(masSections.NumElements() + 1, sizeof(bool));
	LayoutAt();
	muiNumAtPlacements = maiPlacement.NumElements();
	if (mbLate)
	{
		LayoutLate();
	}
	uiAddress = mauiAddress[ASK65_Text];
	for (iPlaced = 0; iPlaced < ASK65_NumKinds; iPlaced++)
	{
		iKind = Asm65PlacedKind(iPlaced);
		if (mabFixed[iKind])
		{
			uiAddress = mauiAddress[iKind];
		}
		//The kind starts where its first section goes (after aligning it or moving it to a bank): a table of entries
		//(init, fini) must start on its first entry.
		mauiStart[iKind] = (uint32)uiAddress;
		bFirst = true;
		for (i = 0; i < masObjects.NumElements(); i++)
		{
			psObject = masObjects.Get(i);
			for (j = 0; j < psObject->pcObject->NumSections(); j++)
			{
				psSection = psObject->pcObject->GetSection(j);
				psLinkSection = GetLinkSection(i, j);
				if ((psSection->eKind != iKind) || !IsCore(psLinkSection) || psSection->bAt || psLinkSection->bLate || pbPlaced[SectionIndex(i, j)])
				{
					continue;
				}
				uiNext = FlowAddress(uiAddress, psSection);
				if ((muiBankSize != 0) && (iKind == ASK65_Text) && !bFirst && ((uiNext / muiBankSize) != (uiAddress / muiBankSize)))
				{
					uiNext = FlowAddress(FillBank(uiAddress, iKind, i, j, pbPlaced), psSection);
				}
				uiAddress = uiNext;
				psLinkSection->uiAddress = (uint32)uiAddress;
				CheckBankSize(psObject->pcObject, psSection);
				if (bFirst)
				{
					mauiStart[iKind] = (uint32)uiAddress;
					bFirst = false;
				}
				if ((muiBankSize != 0) && (uiAddress < muiBankSize) && (psSection->uiSize != 0))
				{
					//Bank 0 is the stack and direct page (the user, 2026-10-25), and the vectors and their stubs placed with at.
					mcErrors.Add(psObject->pcObject->GetName(), 0, 0, "Only a section with an address (at) can be in bank 0", psSection->szName.Text());
				}
				uiAddress += psSection->uiSize;
				maiPlacement.Add(SectionIndex(i, j));
				pbPlaced[SectionIndex(i, j)] = true;
			}
		}
		if (uiAddress > 0xFFFFFFFFULL)
		{
			mcErrors.Add("link", 0, 0, "Sections end past 0xFFFFFFFF", Asm65SectionKindName((EAsm65SectionKind)iKind));
			uiAddress = 0xFFFFFFFFULL;
		}
		mauiEnd[iKind] = (uint32)uiAddress;
	}

	for (iKind = 0; iKind < ASK65_NumKinds; iKind++)
	{
		for (iOther = iKind + 1; iOther < ASK65_NumKinds; iOther++)
		{
			if ((mauiStart[iKind] < mauiEnd[iKind]) && (mauiStart[iOther] < mauiEnd[iOther]) &&
				(mauiStart[iKind] < mauiEnd[iOther]) && (mauiStart[iOther] < mauiEnd[iKind]))
			{
				szMessage.Init("Sections overlap: ");
				szMessage.Append(Asm65SectionKindName((EAsm65SectionKind)iKind));
				szMessage.Append(" and ");
				szMessage.Append(Asm65SectionKindName((EAsm65SectionKind)iOther));
				mcErrors.Add("link", 0, 0, szMessage.Text());
				szMessage.Kill();
			}
		}
		if ((muiLimit != 0) && (mauiStart[iKind] < mauiEnd[iKind]) && (mauiEnd[iKind] > muiLimit))
		{
			szMessage.Init("Sections end past the limit ");
			AppendAddress(&szMessage, muiLimit);
			mcErrors.Add("link", 0, 0, szMessage.Text(), Asm65SectionKindName((EAsm65SectionKind)iKind));
			szMessage.Kill();
		}
	}
	for (iKind = 0; mbLate && (iKind < ASK65_NumKinds); iKind++)
	{
		if ((muiLateStart < muiLateUsed) && (mauiStart[iKind] < mauiEnd[iKind]) && (muiLateStart < mauiEnd[iKind]) && (mauiStart[iKind] < muiLateUsed))
		{
			mcErrors.Add("link", 0, 0, "Sections overlap: late and", Asm65SectionKindName((EAsm65SectionKind)iKind));
		}
	}
	free(pbPlaced);
}


//////////////////////////////////////////////////////////////////////////
//
// The section after uiSection of object uiObject doesn't fit the rest of uiAddress's bank:
// places there, in order, the later core sections of iKind that do fit (first fit), so
// the bank isn't left with a gap.  Returns where the next section may go.
//
//////////////////////////////////////////////////////////////////////////
uint64 CAsm65Linker::FillBank(uint64 uiAddress, int iKind, size uiObject, size uiSection, bool* pbPlaced)
{
	SAsm65LinkObject*	psObject;
	SAsm65Section*		psSection;
	SAsm65LinkSection*	psLinkSection;
	uint64				uiBankEnd;
	uint64				uiFit;
	size				i;
	size				j;

	uiBankEnd = NextBank(uiAddress);
	for (i = uiObject; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = (i == uiObject) ? uiSection + 1 : 0; j < psObject->pcObject->NumSections(); j++)
		{
			psSection = psObject->pcObject->GetSection(j);
			psLinkSection = GetLinkSection(i, j);
			if ((psSection->eKind != iKind) || !IsCore(psLinkSection) || psSection->bAt || psLinkSection->bLate || pbPlaced[SectionIndex(i, j)] || (psSection->uiSize == 0))
			{
				continue;
			}
			if (uiBankEnd - uiAddress < psSection->uiSize)
			{
				continue;
			}
			uiFit = FlowAddress(uiAddress, psSection);
			if (uiFit + psSection->uiSize > uiBankEnd)
			{
				continue;
			}
			psLinkSection->uiAddress = (uint32)uiFit;
			maiPlacement.Add(SectionIndex(i, j));
			pbPlaced[SectionIndex(i, j)] = true;
			uiAddress = uiFit + psSection->uiSize;
		}
	}
	return uiAddress;
}


//////////////////////////////////////////////////////////////////////////
//
// The late sections go from the late region's start, in order, each kept in
// a bank, as many as fit.  One that doesn't fit isn't late: it is placed
// with the early text (what can run late can run early).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::LayoutLate(void)
{
	uint64				uiAddress;
	uint64				uiPlace;
	size				i;
	size				j;
	SAsm65LinkObject*	psObject;
	SAsm65Section*		psSection;
	SAsm65LinkSection*	psLinkSection;

	uiAddress = muiLateStart;
	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = 0; j < psObject->pcObject->NumSections(); j++)
		{
			psSection = psObject->pcObject->GetSection(j);
			psLinkSection = GetLinkSection(i, j);
			if (!psLinkSection->bLate)
			{
				continue;
			}
			uiPlace = FlowAddress(uiAddress, psSection);
			if (uiPlace + psSection->uiSize > muiLateEnd)
			{
				psLinkSection->bLate = false;
				continue;
			}
			psLinkSection->uiAddress = (uint32)uiPlace;
			uiAddress = uiPlace + psSection->uiSize;
			maiPlacement.Add(SectionIndex(i, j));
		}
	}
	muiLateUsed = (uint32)uiAddress;
}


//////////////////////////////////////////////////////////////////////////
//
// Sections with an address go there.  They must not overlap each other or, with banks,
// cross the end of one.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::LayoutAt(void)
{
	size				i;
	size				j;
	size				k;
	SAsm65LinkObject*	psObject;
	SAsm65Section*		psSection;
	SAsm65LinkSection*	psLinkSection;
	SAsm65Section*		psOther;
	SAsm65LinkSection*	psOtherLink;
	size				uiOther;

	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = 0; j < psObject->pcObject->NumSections(); j++)
		{
			psSection = psObject->pcObject->GetSection(j);
			psLinkSection = GetLinkSection(i, j);
			if (!psSection->bAt || !IsCore(psLinkSection))
			{
				continue;
			}
			psLinkSection->uiAddress = psSection->uiAt;
			if ((uint64)psSection->uiAt + psSection->uiSize > 0x100000000ULL)
			{
				mcErrors.Add(psObject->pcObject->GetName(), 0, 0, "Section ends past 0xFFFFFFFF", psSection->szName.Text());
			}
			if (!InBank(psSection->uiAt, psSection->uiSize))
			{
				mcErrors.Add(psObject->pcObject->GetName(), 0, 0, "Section crosses the end of a bank", psSection->szName.Text());
			}
			for (k = 0; k < maiPlacement.NumElements(); k++)
			{
				uiOther = maiPlacement.GetValue(k);
				psOtherLink = masSections.Get(uiOther);
				psOther = GetSection(uiOther);
				if ((psSection->uiSize != 0) && (psOther->uiSize != 0) &&
					((uint64)psSection->uiAt < (uint64)psOtherLink->uiAddress + psOther->uiSize) && ((uint64)psOtherLink->uiAddress < (uint64)psSection->uiAt + psSection->uiSize))
				{
					mcErrors.Add(psObject->pcObject->GetName(), 0, 0, "Section overlaps another section with an address", psSection->szName.Text());
				}
			}
			maiPlacement.Add(SectionIndex(i, j));
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Where a section goes at or after uiAddress: aligned, not across the end of a bank (unless
// it is bigger than one), and not over a section with an address.
//
//////////////////////////////////////////////////////////////////////////
uint64 CAsm65Linker::FlowAddress(uint64 uiAddress, SAsm65Section* psSection)
{
	size				k;
	size				uiAt;
	SAsm65Section*		psAt;
	SAsm65LinkSection*	psAtLink;
	bool				bMoved;

	do
	{
		bMoved = false;
		uiAddress = AlignInBank(uiAddress, psSection);
		//Only the sections with an address can be in the way, and LayoutAt placed them first.
		for (k = 0; k < muiNumAtPlacements; k++)
		{
			uiAt = maiPlacement.GetValue(k);
			psAt = GetSection(uiAt);
			psAtLink = masSections.Get(uiAt);
			if (psAt->bAt && (psAt->uiSize != 0) && (psSection->uiSize != 0) &&
				(uiAddress < (uint64)psAtLink->uiAddress + psAt->uiSize) && ((uint64)psAtLink->uiAddress < uiAddress + psSection->uiSize))
			{
				uiAddress = (uint64)psAtLink->uiAddress + psAt->uiSize;
				bMoved = true;
			}
		}
	}
	while (bMoved);
	return uiAddress;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether uiSize bytes at uiAddress stay in one bank (always, without banks or when
// they are more than a bank).
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::InBank(uint64 uiAddress, uint32 uiSize)
{
	if ((muiBankSize == 0) || (uiSize == 0) || (uiSize > muiBankSize))
	{
		return true;
	}
	return (uiAddress / muiBankSize) == ((uiAddress + uiSize - 1) / muiBankSize);
}


//////////////////////////////////////////////////////////////////////////
//
// The start of the bank after uiAddress's.  Only with banks.
//
//////////////////////////////////////////////////////////////////////////
uint64 CAsm65Linker::NextBank(uint64 uiAddress)
{
	return (uiAddress / muiBankSize + 1) * muiBankSize;
}


//////////////////////////////////////////////////////////////////////////
//
// The first address from uiAddress at psSection's alignment where it
// stays in one bank (InBank).
//
//////////////////////////////////////////////////////////////////////////
uint64 CAsm65Linker::AlignInBank(uint64 uiAddress, SAsm65Section* psSection)
{
	uiAddress = (uiAddress + psSection->uiAlignment - 1) & ~(uint64)(psSection->uiAlignment - 1);
	if (!InBank(uiAddress, psSection->uiSize))
	{
		uiAddress = NextBank(uiAddress);
	}
	return uiAddress;
}


//////////////////////////////////////////////////////////////////////////
//
// Code bigger than a bank is an error: the program counter wraps in its
// bank, so code can't run on into the next one.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::CheckBankSize(CAsm65Object* pcObject, SAsm65Section* psSection)
{
	if ((muiBankSize != 0) && (psSection->eKind == ASK65_Text) && (psSection->uiSize > muiBankSize))
	{
		mcErrors.Add(pcObject->GetName(), 0, 0, "Code is bigger than a bank", psSection->szName.Text());
	}
}


//////////////////////////////////////////////////////////////////////////
//
// __<kind>_start, __<kind>_end, __end (the kinds' end, not the late code's),
// and with a late region __late_start and __late_end, unless an object
// defines them.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::DefineLinkerSymbols(void)
{
	int		i;
	uint32	uiEnd;
	uint32	uiValue;
	CChars	szName;

	uiEnd = 0;
	for (i = 0; i < ASK65_NumKinds; i++)
	{
		if (mauiEnd[i] > uiEnd)
		{
			uiEnd = mauiEnd[i];
		}
	}

	for (i = 0; i < (mbLate ? ASK65_NUM_LINKER_SYMBOLS : ASK65_NumKinds * 2 + 1); i++)
	{
		if (i == ASK65_NumKinds * 2)
		{
			uiValue = uiEnd;
		}
		else if (i == ASK65_NumKinds * 2 + 1)
		{
			uiValue = muiLateStart;
		}
		else if (i == ASK65_NumKinds * 2 + 2)
		{
			uiValue = muiLateUsed;
		}
		else
		{
			uiValue = (i % 2 == 0) ? mauiStart[i / 2] : mauiEnd[i / 2];
		}
		LinkerSymbolName(&szName, i);
		if (GetGlobal(szName.Text()) == NULL)
		{
			AddGlobal(szName.Text(), -1, 0, false, uiValue);
		}
		szName.Kill();
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::ResolveSymbols(void)
{
	size				i;
	SAsm65LinkSymbol*	psGlobal;

	for (i = 0; i < masSymbols.NumElements(); i++)
	{
		psGlobal = masSymbols.Get(i);
		if (psGlobal->iObject >= 0)
		{
			psGlobal->bPlaced = SymbolAddress(psGlobal->iObject, masObjects.Get(psGlobal->iObject)->pcObject->GetSymbol(psGlobal->uiSymbol), &psGlobal->iValue);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A defined symbol's value: its section's address plus its offset, or its absolute
// value.  A symbol in a lazy unit or in seldom code is its trampoline.  False when its
// section is not placed (a dropped COMDAT copy or removed), or in a unit or seldom code
// with no trampoline there.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::SymbolAddress(size uiObject, SAsm65ObjectSymbol* psSymbol, int64* piValue)
{
	SAsm65LinkSection*	psLinkSection;
	int32				iTrampoline;

	*piValue = psSymbol->iValue;
	if (psSymbol->iSection < 0)
	{
		return true;
	}
	psLinkSection = GetLinkSection(uiObject, psSymbol->iSection);
	if (psLinkSection->iUnit >= 0)
	{
		iTrampoline = FindTrampoline(psLinkSection->iUnit, (uint32)psSymbol->iValue);
		if (iTrampoline < 0)
		{
			return false;
		}
		*piValue = TrampolineAddress(iTrampoline);
		return true;
	}
	if (psLinkSection->bSeldom)
	{
		iTrampoline = FindSeldomTrampoline(SectionIndex(uiObject, psSymbol->iSection), (uint32)psSymbol->iValue);
		if (iTrampoline < 0)
		{
			return false;
		}
		*piValue = SeldomTrampolineAddress(iTrampoline);
		return true;
	}
	*piValue += psLinkSection->uiAddress;
	return IsPlaced(psLinkSection);
}


//////////////////////////////////////////////////////////////////////////
//
// Where the relocation's target is: an offset (with the addend) in a section
// (*piSection, an index into masSections) or a value (*piSection is -1).  An undefined
// weak name is 0.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::TargetPlace(size uiObject, SAsm65Relocation* psRelocation, int64* piSection, int64* piValue)
{
	CAsm65Object*		pcObject;
	SAsm65ObjectSymbol*	psSymbol;
	SAsm65LinkSymbol*	psGlobal;
	size				uiDefiner;

	pcObject = masObjects.Get(uiObject)->pcObject;
	*piSection = -1;
	*piValue = psRelocation->iAddend;
	miTargetImport = -1;
	mbTargetMoves = false;
	if (psRelocation->iTargetSection != ASM65_TARGET_SYMBOL)
	{
		if (!GetLinkSection(uiObject, psRelocation->iTargetSection)->bKept)
		{
			Error(pcObject, psRelocation, "Refers to a dropped COMDAT section", pcObject->GetSection(psRelocation->iTargetSection)->szName.Text());
			return false;
		}
		*piSection = (int64)SectionIndex(uiObject, psRelocation->iTargetSection);
		mbTargetMoves = true;
		return true;
	}

	psSymbol = pcObject->GetSymbol(psRelocation->uiTargetSymbol);
	uiDefiner = uiObject;
	if ((psSymbol->eBinding != AB65_Local) || (psSymbol->iSection == ASM65_SECTION_UNDEFINED))
	{
		psGlobal = GetGlobal(psSymbol->szName.Text());
		if (psGlobal == NULL)
		{
			//The linker's own symbols are values in the core, defined once the core is laid out.
			if ((psSymbol->eBinding == AB65_Weak) || IsLinkerSymbol(psSymbol->szName.Text()))
			{
				mbTargetMoves = IsLinkerSymbol(psSymbol->szName.Text());
				return true;
			}
			if (mbRelocatable)
			{
				miTargetImport = FindImport(psSymbol->szName.Text());
				if (miTargetImport >= 0)
				{
					return true;
				}
			}
			Error(pcObject, psRelocation, "Undefined symbol", psSymbol->szName.Text());
			return false;
		}
		if (psGlobal->iObject < 0)
		{
			//The linker's own symbols are addresses in the link.
			*piValue += psGlobal->iValue;
			mbTargetMoves = true;
			return true;
		}
		uiDefiner = (size)psGlobal->iObject;
		psSymbol = masObjects.Get(uiDefiner)->pcObject->GetSymbol(psGlobal->uiSymbol);
	}

	*piValue += psSymbol->iValue;
	if (psSymbol->iSection >= 0)
	{
		if (!GetLinkSection(uiDefiner, psSymbol->iSection)->bKept)
		{
			Error(pcObject, psRelocation, "Refers to a dropped COMDAT section", psSymbol->szName.Text());
			return false;
		}
		*piSection = (int64)SectionIndex(uiDefiner, psSymbol->iSection);
		mbTargetMoves = true;
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The import szName's index (in GetMissing), -1 if it isn't one.
//
//////////////////////////////////////////////////////////////////////////
int32 CAsm65Linker::FindImport(const char* szName)
{
	size	i;

	for (i = 0; i < maszMissing.NumElements(); i++)
	{
		if (StringCompare(maszMissing.GetText(i), szName) == 0)
		{
			return (int32)i;
		}
	}
	return -1;
}


//////////////////////////////////////////////////////////////////////////
//
// A field at uiAddress for the loader to write, from psRelocation, whose
// target (plus its addend) TargetPlace found to be iValue: a relocatable
// link's (masFixups) or the seldom module's (masSeldomFixups).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AddFixup(CArrayAsm65Fixups* pasFixups, uint32 uiAddress, SAsm65Relocation* psRelocation, int64 iValue)
{
	SAsm65Fixup*	psFixup;

	psFixup = pasFixups->Add();
	psFixup->uiAddress = uiAddress;
	psFixup->iImport = miTargetImport;
	psFixup->iValue = iValue;
	psFixup->uiBytes = psRelocation->uiBytes;
	psFixup->bSigned = psRelocation->bSigned;
	psFixup->bRelative = psRelocation->bRelative;
	psFixup->uiForm = psRelocation->uiForm;
}


//////////////////////////////////////////////////////////////////////////
//
// The relocation's target plus its addend as an address: a place in a lazy unit or in
// seldom code is its trampoline.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::Target(size uiObject, SAsm65Relocation* psRelocation, int64* piValue)
{
	SAsm65LinkSection*	psLinkSection;
	int64				iSection;
	int32				iTrampoline;

	if (!TargetPlace(uiObject, psRelocation, &iSection, piValue))
	{
		return false;
	}
	if (iSection < 0)
	{
		return true;
	}
	psLinkSection = masSections.Get((size)iSection);
	if (psLinkSection->bSeldom)
	{
		iTrampoline = FindSeldomTrampoline((size)iSection, (uint32)*piValue);
		if (iTrampoline < 0)
		{
			Error(masObjects.Get(uiObject)->pcObject, psRelocation, "Refers inside seldom code", NULL);
			return false;
		}
		*piValue = SeldomTrampolineAddress(iTrampoline);
		return true;
	}
	if (psLinkSection->iUnit < 0)
	{
		*piValue += psLinkSection->uiAddress;
		return true;
	}
	iTrampoline = FindTrampoline(psLinkSection->iUnit, (uint32)*piValue);
	if (iTrampoline < 0)
	{
		Error(masObjects.Get(uiObject)->pcObject, psRelocation, "Refers inside a lazy unit", NULL);
		return false;
	}
	*piValue = TrampolineAddress(iTrampoline);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The debug info: the line table (each placed section's source lines at
// their addresses, then a line of 0, no line, at the end of a section that
// has any, so code after it isn't taken for its last line; the
// fingerprints of the objects with a placed section) and each object's
// debug records at their placed sections' addresses.  The core's
// (bSeldom false) or the seldom module's, at its offsets (bSeldom).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::BuildDebugInfo(CAsmDebugInfo* pcDebugInfo, bool bSeldom)
{
	SAsm65LinkObject*	psObject;
	SAsm65LinkSection*	psLinkSection;
	SAsm65SourceLine*	psSourceLine;
	SAsm65Fingerprint*	psFingerprint;
	CAsm65Object*		pcObject;
	CAsmLineTable*		pcLines;
	CArrayUint8			auiHasLines;
	CArrayUint32		auiAddresses;
	size				i;
	size				j;
	bool				bPlaced;

	pcDebugInfo->Clear();
	pcLines = pcDebugInfo->GetLines();
	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		pcObject = psObject->pcObject;
		if (!ReadObject(pcObject, AOP65_Debug))
		{
			return;
		}

		auiAddresses.Init();
		for (j = 0; j < pcObject->NumSections(); j++)
		{
			psLinkSection = GetLinkSection(i, (uint32)j);
			auiAddresses.Add((IsPlaced(psLinkSection) && (psLinkSection->bSeldom == bSeldom)) ? psLinkSection->uiAddress : ASM_DEBUG_NONE);
		}
		pcDebugInfo->GetRecords()->Append(pcObject->GetDebug(), &auiAddresses);
		auiAddresses.Kill();

		if (pcObject->NumSourceLines() == 0)
		{
			pcObject->DropPart(AOP65_Debug);
			continue;
		}
		auiHasLines.Init();
		auiHasLines.GrowToAtLeastNumElements(pcObject->NumSections(), true, 0);
		bPlaced = false;
		for (j = 0; j < pcObject->NumSourceLines(); j++)
		{
			psSourceLine = pcObject->GetSourceLine(j);
			psLinkSection = GetLinkSection(i, psSourceLine->uiSection);
			if (IsPlaced(psLinkSection) && (psLinkSection->bSeldom == bSeldom))
			{
				pcLines->AddLine(psLinkSection->uiAddress + psSourceLine->uiOffset, pcObject->GetSourceFile(psSourceLine->uiFile), psSourceLine->uiLine);
				auiHasLines.SetValue(psSourceLine->uiSection, 1);
				bPlaced = true;
			}
		}
		for (j = 0; j < pcObject->NumSections(); j++)
		{
			if (auiHasLines.GetValue(j))
			{
				psLinkSection = GetLinkSection(i, j);
				pcLines->AddLine(psLinkSection->uiAddress + pcObject->GetSection(j)->uiSize, "", 0);
			}
		}
		auiHasLines.Kill();
		for (j = 0; bPlaced && (j < pcObject->NumFingerprints()); j++)
		{
			psFingerprint = pcObject->GetFingerprint(j);
			pcLines->AddFingerprint(psFingerprint->szLabel.Text(), psFingerprint->uiHash, psFingerprint->iTime);
		}
		pcObject->DropPart(AOP65_Debug);
	}
	pcLines->Sort();
	pcDebugInfo->GetRecords()->Sort();
}


//////////////////////////////////////////////////////////////////////////
//
// The sections paiPlacement lists have their places in pcOutput, in its
// order, which is what its segments are made in: zeros until CopyBytes.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::PlaceBytes(CArraySize* paiPlacement, CAsm65Output* pcOutput)
{
	SAsm65LinkSection*	psLinkSection;
	SAsm65LinkObject*	psObject;
	size				uiSection;
	size				i;

	for (i = 0; i < paiPlacement->NumElements(); i++)
	{
		uiSection = paiPlacement->GetValue(i);
		psLinkSection = masSections.Get(uiSection);
		psObject = masObjects.Get(ObjectOfSection(uiSection));
		psLinkSection->sBytes = pcOutput->Reserve(psLinkSection->uiAddress, psObject->pcObject->NumSectionBytes(uiSection - psObject->uiFirstSection));
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The object's sections' bytes, as they are before they are relocated, into
// their places in pcOutput: the core's (IsCore) or, if bSeldom, the seldom
// module's.  False, with an error, if they can't be read.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::CopyBytes(size uiObject, CAsm65Output* pcOutput, bool bSeldom)
{
	CAsm65Object*		pcObject;
	SAsm65LinkSection*	psLinkSection;
	CArrayUint8*		pcBytes;
	size				i;

	pcObject = masObjects.Get(uiObject)->pcObject;
	if (!ReadObject(pcObject, AOP65_Bytes))
	{
		return false;
	}
	for (i = 0; i < pcObject->NumSections(); i++)
	{
		psLinkSection = GetLinkSection(uiObject, i);
		pcBytes = &pcObject->GetSection(i)->cBytes;
		if ((bSeldom ? psLinkSection->bSeldom : IsCore(psLinkSection)) && (pcBytes->NumElements() != 0))
		{
			memcpy(pcOutput->GetBytes(psLinkSection->sBytes), pcBytes->GetData(), pcBytes->NumElements());
		}
	}
	pcObject->DropPart(AOP65_Bytes);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// iValue written into psRelocation's field, at iField, whose bytes are at
// puiField: made relative to the field if the relocation is, put in its
// form, and checked to fit.  An error if it can't be.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::WriteField(CAsm65Object* pcObject, SAsm65Relocation* psRelocation, uint8* puiField, int64 iField, int64 iValue)
{
	CChars	szValue;
	uint8	k;

	if (psRelocation->bRelative)
	{
		iValue -= iField;
	}
	if (!Asm65ApplyForm(psRelocation->uiForm, iField, &iValue))
	{
		Error(pcObject, psRelocation, "Address is not in the bank of the instruction using it", pcObject->GetSection(psRelocation->uiSection)->szName.Text());
		return;
	}
	if (!Asm65Fits(iValue, psRelocation->uiBytes, psRelocation->bSigned))
	{
		szValue.Init();
		szValue.Append(iValue);
		szValue.Append(" in ");
		szValue.Append((uint32)psRelocation->uiBytes);
		szValue.Append(psRelocation->bSigned ? " signed bytes" : " bytes");
		Error(pcObject, psRelocation, "Relocated value does not fit", szValue.Text());
		szValue.Kill();
		return;
	}
	for (k = 0; k < psRelocation->uiBytes; k++)
	{
		puiField[k] = (uint8)((uint64)iValue >> (8 * k));
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The core's sections relocated into mcOutput, an object's at a time.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::Relocate(void)
{
	uint8*						puiField;
	SAsm65LinkObject*			psObject;
	SAsm65Section*				psSection;
	SAsm65LinkSection*			psLinkSection;
	SAsm65Relocation*			psRelocation;
	int64						iValue;
	size						i;
	size						j;
	uint8						k;

	PlaceBytes(&maiPlacement, &mcOutput);

	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		if (!CopyBytes(i, &mcOutput, false))
		{
			return;
		}
		for (j = 0; j < psObject->pcObject->NumRelocations(); j++)
		{
			psRelocation = psObject->pcObject->GetRelocation(j);
			psSection = psObject->pcObject->GetSection(psRelocation->uiSection);
			psLinkSection = GetLinkSection(i, psRelocation->uiSection);
			if (!IsCore(psLinkSection))
			{
				continue;
			}
			if ((uint64)psRelocation->uiOffset + psRelocation->uiBytes > psObject->pcObject->NumSectionBytes(psRelocation->uiSection))
			{
				Error(psObject->pcObject, psRelocation, "Relocation is outside its section", psSection->szName.Text());
				continue;
			}
			puiField = mcOutput.GetBytes(psLinkSection->sBytes) + psRelocation->uiOffset;
			if (!Target(i, psRelocation, &iValue))
			{
				continue;
			}
			if (mbRelocatable && ((miTargetImport >= 0) || (mbTargetMoves && !psRelocation->bRelative)))
			{
				AddFixup(&masFixups, psLinkSection->uiAddress + psRelocation->uiOffset, psRelocation, iValue);
				if (miTargetImport >= 0)
				{
					//The loader writes it.
					for (k = 0; k < psRelocation->uiBytes; k++)
					{
						puiField[k] = 0;
					}
					continue;
				}
			}
			WriteField(psObject->pcObject, psRelocation, puiField, (int64)psLinkSection->uiAddress + psRelocation->uiOffset, iValue);
		}
	}

	if (mbLazy)
	{
		BuildUnitImages();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The placed sections, the dropped COMDAT copies, the removed unused sections, the
// lazy units and every placed symbol by address (a symbol in a unit at its trampoline).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::WriteMap(void)
{
	CArrayTemplate<SAsm65MapSymbol>	asSymbols;
	SAsm65MapSymbol*				psMapSymbol;
	SAsm65LinkObject*				psObject;
	SAsm65ObjectSymbol*				psSymbol;
	SAsm65LinkSymbol*				psGlobal;
	size							i;
	size							j;
	size							uiObject;
	size							uiSection;
	int64							iValue;

	mszMap.Append("Sections\n");
	for (i = 0; i < maiPlacement.NumElements(); i++)
	{
		uiSection = maiPlacement.GetValue(i);
		uiObject = ObjectOfSection(uiSection);
		AppendMapSection(uiObject, uiSection - masObjects.Get(uiObject)->uiFirstSection, true);
	}
	AppendMapSections("Dropped COMDAT sections\n", false);
	AppendMapSections("Removed unused sections\n", true);
	if (mbSeldom)
	{
		AppendMapSeldom();
	}
	if (masUnits.NumElements() > 0)
	{
		mszMap.Append("Lazy units (sector, size)\n");
		for (i = 0; i < masUnits.NumElements(); i++)
		{
			uiSection = masUnits.Get(i)->uiSection;
			uiObject = ObjectOfSection(uiSection);
			mszMap.Append("  ");
			AppendAddress(&mszMap, masUnits.Get(i)->uiSector);
			AppendMapSection(uiObject, uiSection - masObjects.Get(uiObject)->uiFirstSection, false);
		}
	}

	asSymbols.Init();
	for (i = 0; i < masObjects.NumElements(); i++)
	{
		psObject = masObjects.Get(i);
		for (j = 0; j < psObject->pcObject->NumSymbols(); j++)
		{
			psSymbol = psObject->pcObject->GetSymbol(j);
			if ((psSymbol->iSection == ASM65_SECTION_UNDEFINED) || !SymbolAddress(i, psSymbol, &iValue))
			{
				continue;
			}
			psMapSymbol = asSymbols.Add();
			psMapSymbol->iValue = iValue;
			psMapSymbol->szName = psSymbol->szName.Text();
			psMapSymbol->szObject = psObject->pcObject->GetName();
			psMapSymbol->bGlobal = psSymbol->eBinding != AB65_Local;
		}
	}
	for (i = 0; i < masSymbols.NumElements(); i++)
	{
		psGlobal = masSymbols.Get(i);
		if (psGlobal->iObject < 0)
		{
			psMapSymbol = asSymbols.Add();
			psMapSymbol->iValue = psGlobal->iValue;
			psMapSymbol->szName = psGlobal->szName.Text();
			psMapSymbol->szObject = "linker";
			psMapSymbol->bGlobal = true;
		}
	}
	asSymbols.Sort(CompareMapSymbols);

	mszMap.Append("Symbols\n");
	for (i = 0; i < asSymbols.NumElements(); i++)
	{
		psMapSymbol = asSymbols.Get(i);
		mszMap.Append("  ");
		AppendAddress(&mszMap, (uint32)psMapSymbol->iValue);
		mszMap.Append(psMapSymbol->bGlobal ? " G " : " L ");
		mszMap.Append(psMapSymbol->szName);
		mszMap.Append(" (");
		mszMap.Append(psMapSymbol->szObject);
		mszMap.Append(")\n");
	}
	asSymbols.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The dropped COMDAT copies (bRemoved false) or the removed unused sections, under
// szTitle when there are any.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AppendMapSections(const char* szTitle, bool bRemoved)
{
	size				i;
	size				j;
	SAsm65LinkSection*	psLinkSection;
	bool				bAny;

	bAny = false;
	for (i = 0; i < masObjects.NumElements(); i++)
	{
		for (j = 0; j < masObjects.Get(i)->pcObject->NumSections(); j++)
		{
			psLinkSection = GetLinkSection(i, j);
			if (bRemoved ? (!psLinkSection->bKept || psLinkSection->bUsed) : psLinkSection->bKept)
			{
				continue;
			}
			if (!bAny)
			{
				mszMap.Append(szTitle);
				bAny = true;
			}
			AppendMapSection(i, j, false);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// "  $address $size name (object)" for a placed section, "  $size name (object)" for
// a removed one, and "  name comdat group (object)" for a dropped COMDAT copy.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AppendMapSection(size uiObject, size uiSection, bool bPlaced)
{
	CAsm65Object*		pcObject;
	SAsm65Section*		psSection;
	SAsm65LinkSection*	psLinkSection;

	pcObject = masObjects.Get(uiObject)->pcObject;
	psSection = pcObject->GetSection(uiSection);
	psLinkSection = GetLinkSection(uiObject, uiSection);
	mszMap.Append("  ");
	if (bPlaced)
	{
		AppendAddress(&mszMap, psLinkSection->uiAddress);
		mszMap.Append(" ");
	}
	if (psLinkSection->bKept)
	{
		AppendAddress(&mszMap, psSection->uiSize);
		mszMap.Append(" ");
		mszMap.Append(psSection->szName.Text());
	}
	else
	{
		mszMap.Append(psSection->szName.Text());
		mszMap.Append(" comdat ");
		mszMap.Append(psSection->szGroup.Text());
	}
	mszMap.Append(" (");
	mszMap.Append(pcObject->GetName());
	mszMap.Append(")\n");
}


//////////////////////////////////////////////////////////////////////////
//
// The object whose sections include uiSection (an index into masSections): the last one whose first section is at
// or before it.  Objects are added in order, so their first sections only go up (objects without sections share
// the next one's).
//
//////////////////////////////////////////////////////////////////////////
size CAsm65Linker::ObjectOfSection(size uiSection)
{
	size	uiLow;
	size	uiHigh;
	size	uiMiddle;

	//The answer is in [uiLow, uiHigh).  Object 0's first section is 0.
	uiLow = 0;
	uiHigh = masObjects.NumElements();
	while (uiHigh - uiLow > 1)
	{
		uiMiddle = uiLow + (uiHigh - uiLow) / 2;
		if (masObjects.Get(uiMiddle)->uiFirstSection <= uiSection)
		{
			uiLow = uiMiddle;
		}
		else
		{
			uiHigh = uiMiddle;
		}
	}
	return uiLow;
}


//////////////////////////////////////////////////////////////////////////
//
// The object's section that uiSection (an index into masSections) is.
//
//////////////////////////////////////////////////////////////////////////
SAsm65Section* CAsm65Linker::GetSection(size uiSection)
{
	SAsm65LinkObject*	psObject;

	psObject = masObjects.Get(ObjectOfSection(uiSection));
	return psObject->pcObject->GetSection(uiSection - psObject->uiFirstSection);
}


//////////////////////////////////////////////////////////////////////////
//
// The index into masSections of an object's section.
//
//////////////////////////////////////////////////////////////////////////
size CAsm65Linker::SectionIndex(size uiObject, size uiSection)
{
	return masObjects.Get(uiObject)->uiFirstSection + uiSection;
}


//////////////////////////////////////////////////////////////////////////
//
// iObject is -1 for the linker's own symbols (iValue is then their value).
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::AddGlobal(const char* szName, int32 iObject, uint32 uiSymbol, bool bWeak, int64 iValue)
{
	SAsm65LinkSymbol*	psGlobal;
	uint32				uiIndex;

	uiIndex = (uint32)masSymbols.NumElements();
	psGlobal = masSymbols.Add();
	psGlobal->szName.Init(szName);
	psGlobal->iObject = iObject;
	psGlobal->uiSymbol = uiSymbol;
	psGlobal->bWeak = bWeak;
	psGlobal->bPlaced = true;
	psGlobal->iValue = iValue;
	mcSymbolIndices.Put(szName, &uiIndex);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
SAsm65LinkSymbol* CAsm65Linker::GetGlobal(const char* szName)
{
	uint32*	puiIndex;

	puiIndex = mcSymbolIndices.Get(szName);
	if (puiIndex == NULL)
	{
		return NULL;
	}
	return masSymbols.Get(*puiIndex);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
SAsm65LinkSection* CAsm65Linker::GetLinkSection(size uiObject, size uiSection)
{
	return masSections.Get(SectionIndex(uiObject, uiSection));
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::Error(CAsm65Object* pcObject, SAsm65Relocation* psRelocation, const char* szMessage, const char* szDetail)
{
	mcErrors.Add(pcObject->GetName(), psRelocation->uiLine, psRelocation->uiColumn, szMessage, szDetail);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CAsm65Output* CAsm65Linker::GetOutput(void)
{
	return &mcOutput;
}


//////////////////////////////////////////////////////////////////////////
//
// The placed code's source lines (.line) and the objects' fingerprints,
// after Link.
//
//////////////////////////////////////////////////////////////////////////
CAsmLineTable* CAsm65Linker::GetLineTable(void)
{
	return mcDebugInfo.GetLines();
}


//////////////////////////////////////////////////////////////////////////
//
// The program's line table and debug records, as the last link made them.
//
//////////////////////////////////////////////////////////////////////////
CAsmDebugInfo* CAsm65Linker::GetDebugInfo(void)
{
	return &mcDebugInfo;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
const char* CAsm65Linker::GetMap(void) const
{
	return mszMap.Text();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
const char* CAsm65Linker::GetErrors(void) const
{
	return mcErrors.Text();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
size CAsm65Linker::NumErrors(void) const
{
	return mcErrors.NumErrors();
}


//////////////////////////////////////////////////////////////////////////
//
// A global's address after Link (or a linker symbol such as __end).  False for a
// global in a removed section.
//
//////////////////////////////////////////////////////////////////////////
bool CAsm65Linker::GetSymbol(const char* szName, int64* piValue)
{
	SAsm65LinkSymbol*	psGlobal;

	psGlobal = GetGlobal(szName);
	if ((psGlobal == NULL) || !psGlobal->bPlaced)
	{
		return false;
	}
	*piValue = psGlobal->iValue;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Why szName, which the link's output needs (szWhat: "The entry"), has no
// address: nothing defines it, or its section was removed because
// nothing in the link uses it (SetRemoveUnused; KeepSymbol keeps it).
// One line, appended to pszDest.
//
//////////////////////////////////////////////////////////////////////////
void CAsm65Linker::DescribeMissing(const char* szWhat, const char* szName, CChars* pszDest)
{
	SAsm65LinkSymbol*	psGlobal;

	psGlobal = GetGlobal(szName);
	pszDest->Append(szWhat)->Append(' ')->Append(szName);
	if (psGlobal == NULL)
	{
		pszDest->Append(" is not defined.\n");
	}
	else
	{
		pszDest->Append(" was removed: nothing in the link uses it.\n");
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The names nothing defined (stp stubs with SetStubMissing).
//
//////////////////////////////////////////////////////////////////////////
size CAsm65Linker::NumMissing(void) const
{
	return maszMissing.NumElements();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
char* CAsm65Linker::GetMissing(size uiIndex)
{
	return maszMissing.GetText(uiIndex);
}


//////////////////////////////////////////////////////////////////////////
//
// The object (a unit, by its name) that needs GetMissing(uiIndex): the
// first of them, if several do.
//
//////////////////////////////////////////////////////////////////////////
char* CAsm65Linker::GetMissingUser(size uiIndex)
{
	return maszMissingUsers.GetText(uiIndex);
}
