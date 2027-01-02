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
#ifndef __ASM65_LINKER_H__
#define __ASM65_LINKER_H__
#include "BaseLib/ArrayTemplate.h"
#include "BaseLib/ArrayTemplatePtr.h"
#include "BaseLib/HashMapString.h"
#include "BaseLib/ArrayChars.h"
#include "BaseLib/ArraySize.h"
#include "Asm65Object.h"
#include "Asm65Library.h"
#include "Asm65Output.h"
#include "AssemblerLib/AsmDebugInfo.h"
#include "AssemblerLib/AsmErrors.h"
#include "AssemblerLib/AsmLinker.h"


#define ASM65_DEFAULT_TEXT_ADDRESS	0x10000

//A lazy unit's relocation record is two 32 bit values: the field's offset in the unit (with
//ASM65_LAZY_RELATIVE set when the field is relative) and, for a relative field, its target.
#define ASM65_LAZY_RELATIVE			0x80000000
#define ASM65_LAZY_RECORD_BYTES		8
#define ASM65_LAZY_DIRECTORY_BYTES	24
#define ASM65_SELDOM_TRAMPOLINES		"__seldom_trampolines"		//The seldom code's trampolines (SetSeldom),
#define ASM65_SELDOM_TRAMPOLINES_END	"__seldom_trampolines_end"	//4 bytes each, which the loader fills.
#define ASM65_SELDOM_TRAMPOLINE_BYTES	4			//A trampoline: a jml (ASM65_SELDOM_JML),
#define ASM65_SELDOM_JML				0x5C		//the W65C816's jml long,
#define ASM65_SELDOM_OPERAND			1			//then its operand, a place's offset in the module,
#define ASM65_SELDOM_OPERAND_BYTES		3			//3 bytes,
#define ASM65_SELDOM_MOST_BYTES			0x1000000	//so the module is at most 16MB.

//An included object: its sections are uiFirstSection onwards in the linker's list.
struct SAsm65LinkObject
{
	CAsm65Object*	pcObject;
	size			uiFirstSection;
};


//An input section's place.  A dropped COMDAT copy is not kept; a section nothing uses
//is not used (SetRemoveUnused).  Its relocations are uiNumRelocations indices from
//uiFirstRelocation in the linker's maiRelocations.  A section loaded lazily is
//iUnit (-1 when it is in the core).  With a late region (SetLate) a used section is early
//when what runs before the late code is loaded reaches it, and a used text section that
//isn't is late.  With seldom code (SetSeldom) a used text or rodata section is seldom when
//nothing reaches it but through a seldom entry (bReached false): uiAddress is then its
//offset in the module.
struct SAsm65LinkSection
{
	uint32	uiAddress;
	bool	bKept;
	bool	bUsed;
	bool	bEarly;
	bool	bLate;
	bool	bReached;
	bool	bSeldom;
	bool	bWalked;
	int32	iUnit;
	size	uiFirstRelocation;
	size	uiNumRelocations;
	SAsm65OutputPlace	sBytes;		//In the core's or the seldom module's output, once placed there (PlaceBytes).
};


//A section loaded when it is first called (SetLazy): its sectors on the drive and its
//relocation records.
struct SAsm65LinkUnit
{
	size	uiSection;
	uint32	uiSector;
	uint32	uiSectors;
	uint32	uiRecords;
};


//A place in a unit that the core refers to: calls and addresses go to its trampoline.
struct SAsm65LinkTrampoline
{
	int32	iUnit;
	uint32	uiOffset;
};


//A place in the seldom module that code outside it refers to: its trampoline, jml offset, has the module's base
//added by the loader.  uiSection indexes the linker's sections; uiOffset is in that section.
struct SAsm65SeldomTrampoline
{
	size	uiSection;
	uint32	uiOffset;
};


//What CAsm65Linker::Walk marks.
enum EAsm65Walk
{
	AW65_Used,			//The sections the roots use (bUsed): the rest are removed.
	AW65_Early,			//Those reached without a late entry (bEarly): the rest are late.
	AW65_Reached,		//Those reached without a seldom entry (bReached): the rest are seldom.
	AW65_Forbidden,		//Those the roots AddSeldomForbidden names lead to (bWalked): none may be seldom.
};


//How a field in a lazy unit is written.
enum EAsm65LazyField
{
	ALF65_Error,
	ALF65_Value,		//The value is written now.
	ALF65_Base,			//The value (an offset in the unit) has the unit's address added when it is loaded.
	ALF65_Relative,		//The value is a target; the field is the target minus its own address when loaded.
};


//A global definition (iObject is -1 for the linker's own symbols).  bPlaced is false
//when its section was removed.
struct SAsm65LinkSymbol
{
	CChars	szName;
	int32	iObject;
	uint32	uiSymbol;
	bool	bWeak;
	bool	bPlaced;
	int64	iValue;
};


//A name some included object uses but does not define.  bStrong when any use is not weak.
struct SAsm65LinkReference
{
	bool	bStrong;
	size	uiObject;
};


typedef CHashMapString<SAsm65LinkReference, SArrayLargeSize>	CAsm65LinkReferences;


//A field a relocatable link (SetRelocatable) leaves for its loader to write, at uiAddress as linked: the target plus
//the addend, in the form, size and sign of the relocation it came from.  The target is a place in the link (iImport
//-1: iValue is its linked address, which the loader moves by as much as it moves the link) or an import (iImport, a
//name nothing in the link defines, which the loader finds: iValue is the addend).  A relative field whose target is
//in the link needs no fixup: it is the same wherever the link is put.
struct SAsm65Fixup
{
	uint32	uiAddress;
	int32	iImport;
	int64	iValue;
	uint8	uiBytes;
	bool	bSigned;
	bool	bRelative;
	uint8	uiForm;
};


typedef CArrayTemplate<SAsm65Fixup>	CArrayAsm65Fixups;


//Links objects (and the library members they need) into bytes at absolute addresses.
//Sections are placed by kind: text, rodata, init, fini, data then bss.  Text starts at
//$10000 and each kind follows the one before unless SetAddress fixes it.  The linker
//defines __<kind>_start and __<kind>_end for each kind and __end after the last.
//A section with an address (.section name, at address) is placed there first and the
//others flow around it.  With SetBankSize (the W65C816's $10000) a section no bigger
//than a bank is never placed across the end of one, and only sections with an address
//are in bank 0 (it is the stack and the direct page, plus the vectors and their stubs).
//A relocatable link (SetRelocatable) can be put anywhere by its loader: names nothing defines are its imports
//(GetMissing) instead of errors, and the fields that change when it moves are its fixups.
//A late region (SetLate, AddLateEntry) is code the program loads itself once it has started, such as the kernal's
//OS2.SYS: the text sections that what runs first can't reach go there, from its start, as many as fit (the rest go
//with the other text).  What runs first is what the roots of removing unused sections reach (kept sections, every
//linked init and fini entry, KeepSymbol's), not following a reference to a late entry: the program calls those only
//once it has loaded the late code.  Only text is late.  The linker defines __late_start and __late_end, where the late code is.
//Seldom code (SetSeldom, AddSeldomEntry) is a module the program loads itself, anywhere, such as the kernal's OS3.SYS:
//the text, and the rodata, that nothing reaches but through a seldom entry, linked from address 0 (GetSeldomOutput) with
//its own relocations (GetSeldomFixup).  Everything outside the module refers to a place in it through a trampoline.
//Design page: Docs/compiler/design/assembler.md
class CAsm65Linker : public CAsmLinker
{
protected:
	CAsmErrors							mcErrors;
	CArrayTemplatePtr<CAsm65Object>			mapcInputs;
	CArrayTemplatePtr<CAsm65Library>		mapcLibraries;

	CArrayTemplate<SAsm65LinkObject>		masObjects;
	CArrayTemplate<SAsm65LinkSection>		masSections;
	CArrayTemplate<SAsm65LinkSymbol>		masSymbols;
	CHashMapString<uint32, SArrayLargeSize>	mcSymbolIndices;
	CAsm65LinkReferences					mcReferences;		//In the order first referenced.
	CAsm65LinkReferences					mcUsedReferences;
	CAsm65LinkReferences*					mpcPulling;			//Those PullLibraries is including objects for, or NULL.
	CAsm65NameHashes						mcWantedNames;		//Hashes of the names in them that an object could be wanted for.
	bool									mbUnreadable;		//An object's file couldn't be read: the link stops.
	CArraySize								maiRelocations;
	CHashMapString<uint32, SArrayLargeSize>	mcGroups;
	CArrayChars								maszMissing;
	CArrayChars								maszMissingUsers;	//The object that needs each missing name.
	CArraySize								maiPlacement;
	size									muiNumAtPlacements;	//The sections with an address (at) are maiPlacement's first ones.
	CAsm65Object							mcStubs;

	bool									mbLazy;
	uint32									muiLazyEnd;
	uint32									muiSectorSize;
	uint32									muiFirstSector;
	CArrayTemplatePtr<CAsm65Object>			mapcResidents;
	CArrayTemplate<SAsm65LinkUnit>			masUnits;
	CArrayTemplate<SAsm65LinkTrampoline>	masTrampolines;
	CAsm65Object							mcLazy;
	size									muiLazyObject;
	CArrayUint8								mcLazyImage;

	uint32									mauiAddress[ASK65_NumKinds];
	bool									mabFixed[ASK65_NumKinds];
	uint32									mauiStart[ASK65_NumKinds];
	uint32									mauiEnd[ASK65_NumKinds];
	uint32									muiLimit;
	uint32									muiBankSize;
	bool									mbStubMissing;
	bool									mbRelocatable;
	CArrayAsm65Fixups						masFixups;
	int32									miTargetImport;		//What TargetPlace found: an import (-1 if not) or a place in the link.
	bool									mbTargetMoves;
	int										miStubOpcode;	//The stub's one byte stp (SetStubOpcode); -1: the 65C64's stp.
	bool									mbRemoveUnused;
	CArrayChars								maszForbidden;		//Objects nothing else may use (ForbidObject).
	CArrayChars								maszKept;			//Symbols whose sections are always used (KeepSymbol).
	CChars									mszForbiddenReason;
	CArraySize								maiForbiddenUsers;	//The sections already reported for using one.
	size									muiUsingSection;	//The section MarkUsed is following the relocations of.
	bool									mbLate;
	uint32									muiLateStart;
	uint32									muiLateEnd;
	uint32									muiLateUsed;		//Where the last late section ends.
	CArrayChars								maszLateEntries;
	EAsm65Walk								meWalk;				//What Walk marks.
	bool									mbSeldom;
	CArrayChars								maszSeldomEntries;
	CArrayChars								maszSeldomForbidden;
	CArraySize								maiWalkFrom;		//The section the forbidden roots' walk came from to each.
	CArraySize								maiSeldomPlacement;
	CArrayTemplate<SAsm65SeldomTrampoline>	masSeldomTrampolines;
	CAsm65Object							mcSeldom;			//The trampolines.
	size									muiSeldomObject;
	uint32									muiSeldomSize;
	CAsm65Output							mcSeldomOutput;
	CArrayAsm65Fixups						masSeldomFixups;
	CAsmDebugInfo							mcSeldomDebugInfo;

	CAsm65Output							mcOutput;
	CChars									mszMap;
	CAsmDebugInfo							mcDebugInfo;

public:
	void				Init(void) override;
	void				Kill(void) override;

	void				AddObject(CAsmObject* pcObject) override;	//A CAsm65Object, as are a resident one and a library's.
	void				AddResidentObject(CAsmObject* pcObject) override;
	void				AddLibrary(CAsmLibrary* pcLibrary) override;	//A CAsm65Library.
	void				SetAddress(EAsm65SectionKind eKind, uint32 uiAddress);
	void				SetTextAddress(uint32 uiAddress) override;
	void				SetLimit(uint32 uiLimit) override;
	void				SetBankSize(uint32 uiBankSize) override;
	void				SetStubMissing(bool bStubMissing) override;
	void				SetStubOpcode(uint8 uiOpcode) override;
	void				SetRelocatable(bool bRelocatable);
	void				SetRemoveUnused(bool bRemoveUnused) override;
	void				ForbidObject(const char* szObjectName, const char* szReason) override;
	void				KeepSymbol(const char* szName);
	void				SetLazy(uint32 uiCodeEnd, uint32 uiSectorSize, uint32 uiFirstSector) override;
	void				SetLate(uint32 uiStart, uint32 uiEnd) override;
	void				AddLateEntry(const char* szName) override;
	void				SetSeldom(void) override;
	void				AddSeldomEntry(const char* szName) override;
	void				AddSeldomForbidden(const char* szName) override;

	bool				Link(void) override;

	CAsm65Output*		GetOutput(void);
	CAsmLineTable*		GetLineTable(void) override;
	CAsmDebugInfo*		GetDebugInfo(void) override;
	const char*			GetMap(void) const override;
	const char*			GetErrors(void) const override;
	size				NumErrors(void) const;
	bool				GetSymbol(const char* szName, int64* piValue) override;
	void				DescribeMissing(const char* szWhat, const char* szName, CChars* pszDest);
	size				NumMissing(void) const override;
	char*				GetMissing(size uiIndex) override;
	char*				GetMissingUser(size uiIndex);
	size				NumFixups(void) const;
	SAsm65Fixup*		GetFixup(size uiIndex);
	size				NumUnits(void) const override;
	CArrayUint8*		GetLazyImage(void) override;
	CAsm65Output*		GetSeldomOutput(void);
	uint32				GetSeldomSize(void) const;
	size				NumSeldomFixups(void) const;
	SAsm65Fixup*		GetSeldomFixup(size uiIndex);
	size				NumSeldomTrampolines(void) const;
	CAsmDebugInfo*		GetSeldomDebugInfo(void);

protected:
	bool				LinkInputs(void);
	bool				ReadObject(CAsm65Object* pcObject, EAsm65ObjectPart ePart);
	void				DropObjects(EAsm65ObjectPart ePart);
	void				Include(CAsm65Object* pcObject);
	bool				IsIncluded(CAsm65Object* pcObject);
	bool				Wanted(CAsm65Object* pcObject, CAsm65LinkReferences* pcReferences);
	bool				PullLibraries(CAsm65LinkReferences* pcReferences);
	void				HashWantedNames(void);
	bool				IsLinkerSymbol(const char* szName);
	void				FindMissing(CAsm65LinkReferences* pcReferences);
	void				AddReference(CAsm65LinkReferences* pcReferences, const char* szName, bool bStrong, size uiObject);
	void				IndexRelocations(void);
	void				MarkUsed(void);
	void				MarkEarly(void);
	void				Walk(EAsm65Walk eWalk);
	bool				GlobalSection(const char* szName, int64* piSection);
	void				CheckEntries(CArrayChars* paszEntries, bool SAsm65LinkSection::* pbIn, const char* szUndefined, const char* szReached);
	void				WalkRoots(CArraySize* paiWork);
	void				Follow(CArraySize* paiWork);
	bool*				WalkFlag(SAsm65LinkSection* psLinkSection);
	bool				IsEntry(CArrayChars* paszEntries, const char* szName);
	void				UseSection(size uiSection, CArraySize* paiWork);
	void				UseTarget(size uiObject, SAsm65Relocation* psRelocation, CArraySize* paiWork);
	bool				IsForbidden(size uiObject);
	void				ForbiddenUse(size uiObject, SAsm65Relocation* psRelocation, const char* szName);
	bool				IsPlaced(SAsm65LinkSection* psLinkSection);
	bool				IsCore(SAsm65LinkSection* psLinkSection);
	void				AddStubs(void);
	void				Layout(void);
	void				LayoutAt(void);
	void				LayoutLate(void);
	uint64				FlowAddress(uint64 uiAddress, SAsm65Section* psSection);
	uint64				FillBank(uint64 uiAddress, int iKind, size uiObject, size uiSection, bool* pbPlaced);
	bool				InBank(uint64 uiAddress, uint32 uiSize);
	uint64				NextBank(uint64 uiAddress);
	uint64				AlignInBank(uint64 uiAddress, SAsm65Section* psSection);
	void				CheckBankSize(CAsm65Object* pcObject, SAsm65Section* psSection);
	void				DefineLinkerSymbols(void);
	void				ResolveSymbols(void);
	bool				TargetPlace(size uiObject, SAsm65Relocation* psRelocation, int64* piSection, int64* piValue);
	bool				Target(size uiObject, SAsm65Relocation* psRelocation, int64* piValue);
	void				Relocate(void);
	int32				FindImport(const char* szName);
	void				AddFixup(CArrayAsm65Fixups* pasFixups, uint32 uiAddress, SAsm65Relocation* psRelocation, int64 iValue);
	void				PlaceBytes(CArraySize* paiPlacement, CAsm65Output* pcOutput);
	bool				CopyBytes(size uiObject, CAsm65Output* pcOutput, bool bSeldom);
	void				WriteField(CAsm65Object* pcObject, SAsm65Relocation* psRelocation, uint8* puiField, int64 iField, int64 iValue);
	void				WriteMap(void);
	void				BuildDebugInfo(CAsmDebugInfo* pcDebugInfo, bool bSeldom);
	void				AppendMapSections(const char* szTitle, bool bRemoved);
	void				AppendMapSection(size uiObject, size uiSection, bool bPlaced);
	size				ObjectOfSection(size uiSection);
	size				SectionIndex(size uiObject, size uiSection);

	SAsm65LinkSymbol*	GetGlobal(const char* szName);
	void				AddGlobal(const char* szName, int32 iObject, uint32 uiSymbol, bool bWeak, int64 iValue);
	bool				SymbolAddress(size uiObject, SAsm65ObjectSymbol* psSymbol, int64* piValue);
	SAsm65LinkSection*	GetLinkSection(size uiObject, size uiSection);

	//Asm65LinkerLazy.cpp: units loaded when they are first called.
	bool				IsResident(CAsm65Object* pcObject);
	void				PlanLazy(void);
	EAsm65LazyField		LazyField(size uiObject, SAsm65Relocation* psRelocation, int32 iUnit, bool bPlan, int64* piValue);
	int32				FindTrampoline(int32 iUnit, uint32 uiOffset);
	int32				PutTrampoline(int32 iUnit, uint32 uiOffset);
	int64				TrampolineAddress(int32 iTrampoline);
	void				AssembleLazyObject(void);
	void				BuildUnitImages(void);
	void				PadLazyImage(uint32 uiSector);
	SAsm65Section*		UnitSection(SAsm65LinkUnit* psUnit);
	void				Error(CAsm65Object* pcObject, SAsm65Relocation* psRelocation, const char* szMessage, const char* szDetail);

	//Asm65LinkerSeldom.cpp: the module of seldom code.
	void				KeepPointedAtRodata(void);
	void				MarkSeldom(void);
	void				CheckForbidden(void);
	void				ForbiddenPath(size uiSection, CChars* pszDest);
	void				PlanSeldom(void);
	int32				FindSeldomTrampoline(size uiSection, uint32 uiOffset);
	int64				SeldomTrampolineAddress(int32 iTrampoline);
	void				LayoutSeldom(void);
	void				FillSeldomTrampolines(void);
	void				RelocateSeldom(void);
	void				AppendMapSeldom(void);
	SAsm65Section*		GetSection(size uiSection);
	const char*			SectionName(size uiSection);
	EAsm65SectionKind	SectionKind(size uiSection);
	bool				SeldomAddressTaken(size uiObject, SAsm65Relocation* psRelocation, size uiTarget, int64 iValue);
};


#endif // __ASM65_LINKER_H__
