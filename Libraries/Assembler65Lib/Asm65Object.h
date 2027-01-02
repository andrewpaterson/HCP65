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
#ifndef __ASM65_OBJECT_H__
#define __ASM65_OBJECT_H__
#include "BaseLib/ArrayTemplate.h"
#include "BaseLib/ArrayUint8.h"
#include "BaseLib/ArrayChars.h"
#include "BaseLib/HashMapString.h"
#include "BaseLib/Chars.h"
#include "BaseLib/AbstractFile.h"
#include "BaseLib/ChunkFile.h"
#include "AssemblerLib/AsmDebugRecords.h"


//An object's debug records (CAsmDebugRecords) are the host's: a program on the HCP65 that reads objects (the kernal's
//module loader) has none in them, and reads no further than their sources.  So is its interface (CAsmObject, which
//the compiler and the linker see it through): the kernal's reader has no virtual functions.
#ifndef __LIBC65__
#define ASM65_DEBUG_RECORDS
#define ASM65_OBJECT_INTERFACE
#include "BaseLib/HashSetTemplate.h"
#include "BaseLib/DirectoryWatcher.h"
#include "AssemblerLib/AsmObject.h"
#endif


//A symbol's section when it is not in one.
#define ASM65_SECTION_ABSOLUTE	-1
#define ASM65_SECTION_UNDEFINED	-2

//A relocation that targets a symbol instead of a section.
#define ASM65_TARGET_SYMBOL		-1

//The object file: a ChunkFile with Header, Sections, Symbols, Relocations and Sources chunks, then its debug records'
//(CAsmDebugRecords::WriteChunks).
#define ASM65_OBJECT_MAGIC		"Asm65Object"
#define ASM65_OBJECT_VERSION	6


//The kind of a section comes from its name: "text", "text.anything", "rodata.x" ...  The linker places the kinds in
//Asm65PlacedKind's order: text, rodata, init, fini, tinit, data, bss, tdata.  tinit is the table of the routines that
//make a thread's thread_local objects, which a new thread runs (an init table's main runs too); tdata is the
//thread_local data, all of it a thread's block, which a new thread has a copy of.  tdata
//is zeros, as bss is (a thread_local's initialiser runs as code), so it has no bytes in an object or an image: it
//follows bss, and what clears bss clears it too, to __tdata_end.  They are last in the enum so that an object's kinds
//keep their numbers.
enum EAsm65SectionKind
{
	ASK65_Text,
	ASK65_ReadOnly,
	ASK65_Init,
	ASK65_Fini,
	ASK65_Data,
	ASK65_Bss,
	ASK65_ThreadInit,
	ASK65_ThreadData,
	ASK65_NumKinds,
};


enum EAsm65Binding
{
	AB65_Local,
	AB65_Global,
	AB65_Weak,
};


//Bytes that move together.  A bss section has a size but no bytes.  A section in a
//COMDAT group (szGroup not empty) is kept from the first object that has the group
//and dropped from the others.  When the linker removes unused sections, a keep
//section is always used, and an associated section (iAssociated, in this object) is
//used when the section it is associated with is.  A resident section is never loaded
//lazily.
struct SAsm65Section
{
	CChars				szName;
	CChars				szGroup;
	EAsm65SectionKind	eKind;
	uint32				uiAlignment;
	uint32				uiSize;
	int32				iAssociated;
	bool				bKeep;
	bool				bResident;
	bool				bAt;			//Placed at uiAt (.section name, at address), not after the others.
	uint32				uiAt;
	CArrayUint8			cBytes;
	filePos				iBytesPosition;	//With SetSkipSectionBytes: where the bytes are in the file, and how many, instead of cBytes.
	uint32				uiNumBytes;
};


//A section offset, an absolute value or an undefined name (to be found by the linker).
struct SAsm65ObjectSymbol
{
	CChars			szName;
	int32			iSection;
	int64			iValue;
	EAsm65Binding	eBinding;
};


//A field the linker writes: the target (a section's address or a symbol's value) plus
//iAddend.  A relative field holds the result minus the field's own address.  The
//field is uiBytes little endian bytes and must hold the result, signed or unsigned.
//What the linker writes into a relocated field (the W65C816 uses the last three).
enum EAsm65RelocationForm
{
	ASM65RF_Plain,		//The value.
	ASM65RF_Bank,		//The value >> 16: an address's bank.
	ASM65RF_Low16,		//The value & $FFFF.
	ASM65RF_InBank,		//The value & $FFFF, an error unless it is in the field's own bank.
	ASM65RF_NumForms,
};


struct SAsm65Relocation
{
	uint32	uiSection;
	uint32	uiOffset;
	int32	iTargetSection;
	uint32	uiTargetSymbol;
	int64	iAddend;
	uint8	uiBytes;
	bool	bSigned;
	bool	bRelative;
	uint8	uiForm;
	uint32	uiLine;
	uint32	uiColumn;
};


//Where the code for a line of a source file starts (.line): the linker makes them its output's line table.
struct SAsm65SourceLine
{
	uint32	uiSection;
	uint32	uiOffset;
	uint32	uiFile;			//In the object's source files.
	uint32	uiLine;			//1 based.
};


//A function's fingerprint (.fingerprint): a hash of what it was compiled from and when its unit was compiled (seconds
//since 1970), which say if a profile of it is still about the same code.
struct SAsm65Fingerprint
{
	CChars	szLabel;
	uint32	uiHash;
	int64	iTime;
};


typedef CArrayTemplate<SAsm65Section>		CArrayAsm65Sections;
typedef CArrayTemplate<SAsm65ObjectSymbol>	CArrayAsm65ObjectSymbols;
typedef CArrayTemplate<SAsm65Relocation>	CArrayAsm65Relocations;
typedef CArrayTemplate<SAsm65SourceLine>	CArrayAsm65SourceLines;
typedef CArrayTemplate<SAsm65Fingerprint>	CArrayAsm65Fingerprints;


#ifdef ASM65_OBJECT_INTERFACE
//What an object in a file (CAsm65Object::UseFile) has read of it: each part is read when the linker comes to it
//(ReadPart), and can be let go again (DropPart).
enum EAsm65ObjectPart
{
	AOP65_Names,		//The sections, without their bytes, and the symbols.
	AOP65_Relocations,	//After the names.
	AOP65_Bytes,		//The sections' bytes, after the names.
	AOP65_Debug,		//The source lines, fingerprints and debug records, after the names.
	AOP65_NumParts,
};


typedef CHashSetTemplate<uint64>	CAsm65NameHashes;	//Asm65NameHash's.
#endif


//An assembled translation unit: sections, symbols and relocations.  All of it is in memory, or with UseFile it is in a
//file and only what is being used is: a program's link has the names and relocations of the objects it takes, and the
//bytes and debug records of one of them at a time.
#ifdef ASM65_OBJECT_INTERFACE
class CAsm65Object : public CAsmObject
#else
class CAsm65Object
#endif
{
protected:
	CChars						mszName;
	CArrayAsm65Sections			mcSections;
	CArrayAsm65ObjectSymbols	mcSymbols;
	CHashMapString<uint32, SArrayLargeSize>	mcSymbolIndices;
	CArrayAsm65Relocations		mcRelocations;
	CArrayChars					maszSourceFiles;
	CArrayAsm65SourceLines		mcSourceLines;
	CArrayAsm65Fingerprints		mcFingerprints;
#ifdef ASM65_DEBUG_RECORDS
	CAsmDebugRecords			mcDebug;			//Its functions' frames and variables, globals and types, at places in its sections.
#endif
	bool						mbSkipSectionBytes;
#ifdef ASM65_OBJECT_INTERFACE
	CChars						mszFile;			//Empty for an object in memory.
	SFileStamp					msFileStamp;		//The file's, as UseFile found it.
	bool						mabParts[AOP65_NumParts];	//Those read of it.
	CArrayTemplate<uint64>		mauiDefined;		//Hashes of the names it defines for other objects.
#endif

public:
	//Init, Kill and GetName are CAsmObject's, outside the kernal.
	void				Init(const char* szName);
	void				Kill(void);

	const char*			GetName(void) const;
#ifdef ASM65_OBJECT_INTERFACE
	bool				DefinesSymbol(const char* szName);
#endif

	uint32				AddSection(const char* szName, const char* szGroup, EAsm65SectionKind eKind);
	size				NumSections(void) const;
	SAsm65Section*		GetSection(size uiIndex);
	int32				FindSection(const char* szName, const char* szGroup);

	uint32				PutSymbol(const char* szName);
	size				NumSymbols(void) const;
	SAsm65ObjectSymbol*	GetSymbol(size uiIndex);
	int32				FindSymbol(const char* szName);

	SAsm65Relocation*	AddRelocation(void);
	size				NumRelocations(void) const;
	SAsm65Relocation*	GetRelocation(size uiIndex);

	void				AddSourceLine(uint32 uiSection, uint32 uiOffset, const char* szFile, uint32 uiLine);
	size				NumSourceLines(void) const;
	SAsm65SourceLine*	GetSourceLine(size uiIndex);
	char*				GetSourceFile(size uiIndex);
	void				AddFingerprint(const char* szLabel, uint32 uiHash, int64 iTime);
	size				NumFingerprints(void) const;
	SAsm65Fingerprint*	GetFingerprint(size uiIndex);
#ifdef ASM65_DEBUG_RECORDS
	CAsmDebugRecords*	GetDebug(void);
#endif

	void				Dump(CChars* psz);

	bool				Write(CAbstractFile* pcFile);
	bool				WriteBytes(CArrayUint8* pacDest);
#ifdef ASM65_OBJECT_INTERFACE
	bool				ReadBytes(void* pvBytes, size uiLength);	//As WriteBytes made them.
#endif
	bool				Read(CAbstractFile* pcFile);
#ifdef ASM65_OBJECT_INTERFACE
	bool				UseFile(const char* szFilename);		//As Write made it.
	bool				ReadPart(EAsm65ObjectPart ePart);
	void				DropPart(EAsm65ObjectPart ePart);
	bool				MayDefine(CAsm65NameHashes* pcNames);
	size				NumSectionBytes(size uiSection);
#endif
	bool				ReadChunks(CChunkFile* pcChunkFile);	//From a chunk file opened for reading (Read's, or one without hashes).
	void				SetSkipSectionBytes(bool bSkip);		//Read leaves sections' bytes in the file (iBytesPosition, uiNumBytes), unhashed.

protected:
	bool				WriteChunks(CChunkFile* pcChunkFile);
	bool				ReadHeader(CChunkFile* pcChunkFile);
	bool				ReadSections(CChunkFile* pcChunkFile);
	bool				ReadSymbols(CChunkFile* pcChunkFile);
	bool				ReadRelocations(CChunkFile* pcChunkFile);
	bool				ReadSources(CChunkFile* pcChunkFile);
#ifdef ASM65_OBJECT_INTERFACE
	bool				ReadPart(CChunkFile* pcChunkFile, EAsm65ObjectPart ePart);
	bool				ReadDefined(CChunkFile* pcChunkFile);
	bool				ReadSectionBytes(CChunkFile* pcChunkFile);
	void				KillNames(void);
	void				KillSources(void);
#endif
};


#ifdef ASM65_OBJECT_INTERFACE
uint64		Asm65NameHash(const char* szName);
#endif
bool		Asm65SectionKind(const char* szName, size uiLength, EAsm65SectionKind* peKind);
const char*	Asm65SectionKindName(EAsm65SectionKind eKind);
EAsm65SectionKind	Asm65PlacedKind(int iIndex);
bool		Asm65Fits(int64 iValue, uint8 uiBytes, bool bSigned);
bool		Asm65ApplyForm(uint8 uiForm, int64 iFieldAddress, int64* piValue);
bool		Asm65WriteText(CFileWriter* pcWriter, const char* szText);
bool		Asm65ReadText(CFileReader* pcReader, CChars* psz);
bool		Asm65WriteMagic(CFileWriter* pcWriter, const char* szMagic, int32 iVersion);
bool		Asm65ReadMagic(CFileReader* pcReader, const char* szMagic, int32 iVersion);
bool		Asm65WriteFile(const char* szFilename, CArrayUint8* pacBytes);


#endif // __ASM65_OBJECT_H__
