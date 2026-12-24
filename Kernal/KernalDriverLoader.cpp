#include <string.h>
#include "BaseLib/StringHelper.h"
#include "BaseLib/FatFile.h"
#include "BaseLib/FatAbstractFile.h"
#include "BaseLib/ChunkFile.h"
#include "Assembler65Lib/Asm65Object.h"
#include "KernalDebug.h"
#include "KernalDriverLoader.h"
#include "KernalStartUp.h"
#include "KernalProcess.h"
#include "Kernal.h"
#include "KernalVolumes.h"


#define KERNAL_DRIVER_PATH_LENGTH	(sizeof(KERNAL_DRIVER_DIRECTORY) + DEVICE_ROM_DRIVER_LENGTH)
#define KERNAL_MODULE_SECTION		"module"			//Assembler65Lib's ASM65_MODULE_SECTION.
#define KERNAL_MODULE_INIT_START	"__init_start"
#define KERNAL_MODULE_INIT_END		"__init_end"


typedef void			(*KernalInitRoutine)(void);
typedef CKernalDriver*	(*KernalCreateDriverFunction)(uint16 uiIndex);


//A driver file loaded: its create function and how many boards it drives.
struct SKernalModule
{
	char						szFile[DEVICE_ROM_DRIVER_LENGTH];
	KernalCreateDriverFunction	fCreate;
	uint16						uiNumDrivers;
};


//Where a module read is placed: a driver's (its module, for the board in uiSlot) or the seldom code (neither).  szPath
//is the file's, for the debug port.
struct SKernalModulePlace
{
	SKernalModule*	psModule;
	uint16			uiSlot;
	const char*		szPath;
};


//The MPU RAM left for drivers (KernalDriverMemory): the next free, 0 until the first, and the ends of banks a driver
//skipped, their starts and ends, a start of 0 for none.
struct SKernalDriverRoom
{
	uint32	uiNext;
	uint32	aauiGaps[KERNAL_DRIVER_GAPS][2];
};


//Places a module read (KernalReadModule): KernalPlaceDriver or KernalPlaceSeldom.
typedef uint16	(*KernalModulePlacer)(CAsm65Object* pcObject, CAbstractFile* pcFile, SKernalModulePlace* psPlace);


extern "C" uint8	_end;		//The linker's __end: the end of the kernal's bss.

static SKernalDriverRoom	gsKernalDriverRoom;
static SKernalModule		gasKernalModules[KERNAL_MAX_MODULES];
static uint16				guiKernalNumModules;


//////////////////////////////////////////////////////////////////////////
//
// The export called szName in the table puiTable of uiNumExports
// SKernalExports, NULL if it has none.
//
//////////////////////////////////////////////////////////////////////////
static void* KernalFindExportIn(const uint8* puiTable, uint16 uiNumExports, const char* szName)
{
	const SKernalExport*	psExport;
	uint16					i;

	psExport = (const SKernalExport*)puiTable;
	for (i = 0; i < uiNumExports; i++)
	{
		if (StringCompare(psExport[i].szName, szName) == 0)
		{
			return psExport[i].pvAddress;
		}
	}
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's export called szName, from either table, NULL if there is
// none.
//
//////////////////////////////////////////////////////////////////////////
void* KernalFindExport(const char* szName)
{
	void*	pvAddress;

	pvAddress = KernalFindExportIn(&gauiKernalExports, guiKernalNumExports, szName);
	if (!pvAddress)
	{
		pvAddress = KernalFindExportIn(&gauiKernalCallExports, guiKernalNumCallExports, szName);
	}
	return pvAddress;
}


//////////////////////////////////////////////////////////////////////////
//
// uiSize bytes of MPU RAM in one bank for a driver, after the kernal and
// the drivers loaded before it.  NULL if there's no room.  Drivers are
// never unloaded.  A driver that doesn't fit in the rest of a bank starts
// the next, and the rest is a gap a later, smaller driver goes in if it
// fits (the Video Board's driver is most of a bank, and skips the end of
// the kernal's).
//
//////////////////////////////////////////////////////////////////////////
static uint8* KernalDriverMemory(uint32 uiSize)
{
	uint32	uiStart;
	uint16	i;

	for (i = 0; i < KERNAL_DRIVER_GAPS; i++)
	{
		uiStart = gsKernalDriverRoom.aauiGaps[i][0];
		if ((uiStart != 0) && (uiStart + uiSize <= gsKernalDriverRoom.aauiGaps[i][1]))
		{
			gsKernalDriverRoom.aauiGaps[i][0] = (uiStart + uiSize + 3) & ~(uint32)3;
			return (uint8*)uiStart;
		}
	}

	if (gsKernalDriverRoom.uiNext == 0)
	{
		gsKernalDriverRoom.uiNext = (uint32)&_end;
	}
	uiStart = (gsKernalDriverRoom.uiNext + 3) & ~(uint32)3;
	if (((uiStart & 0xFFFF) + uiSize) > 0x10000)
	{
		for (i = 0; i < KERNAL_DRIVER_GAPS; i++)
		{
			if (gsKernalDriverRoom.aauiGaps[i][0] == 0)
			{
				gsKernalDriverRoom.aauiGaps[i][0] = uiStart;
				gsKernalDriverRoom.aauiGaps[i][1] = (uiStart + 0xFFFF) & ~(uint32)0xFFFF;
				break;
			}
		}
		uiStart = (uiStart + 0xFFFF) & ~(uint32)0xFFFF;
	}
	if ((uiSize > 0x10000) || (uiStart + uiSize > KERNAL_DRIVER_MEMORY_END))
	{
		return NULL;
	}
	gsKernalDriverRoom.uiNext = uiStart + uiSize;
	return (uint8*)uiStart;
}


//////////////////////////////////////////////////////////////////////////
//
// The offset in the module of its symbol szName, -1 if it has none.
//
//////////////////////////////////////////////////////////////////////////
static int32 KernalModuleSymbol(CAsm65Object* pcObject, const char* szName)
{
	int32				iSymbol;
	SAsm65ObjectSymbol*	psSymbol;

	iSymbol = pcObject->FindSymbol(szName);
	if (iSymbol < 0)
	{
		return -1;
	}
	psSymbol = pcObject->GetSymbol((size)iSymbol);
	return (psSymbol->iSection == 0) ? (int32)psSymbol->iValue : -1;
}


//////////////////////////////////////////////////////////////////////////
//
// The module's one section, KERNAL_MODULE_SECTION; NULL if it isn't a
// module.
//
//////////////////////////////////////////////////////////////////////////
static SAsm65Section* KernalModuleSection(CAsm65Object* pcObject)
{
	if ((pcObject->NumSections() != 1) || (StringCompare(pcObject->GetSection(0)->szName.Text(), KERNAL_MODULE_SECTION) != 0))
	{
		return NULL;
	}
	return pcObject->GetSection(0);
}


//////////////////////////////////////////////////////////////////////////
//
// The module's section's bytes read from pcFile to puiBase, and its bss
// after them zeroed.  False if they can't be read.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalReadModuleBytes(CAbstractFile* pcFile, SAsm65Section* psSection, uint8* puiBase)
{
	if (!pcFile->Seek(psSection->iBytesPosition, EFSO_SET) || (pcFile->Read(puiBase, 1, psSection->uiNumBytes) != (lsize)psSection->uiNumBytes))
	{
		return false;
	}
	memset32(&puiBase[psSection->uiNumBytes], 0, psSection->uiSize - psSection->uiNumBytes);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Writes the module's relocated fields now that it is at puiBase: its own
// places and the kernal's exports it imports.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalRelocateModule(CAsm65Object* pcObject, uint8* puiBase)
{
	SAsm65Relocation*	psRelocation;
	void*				pvExport;
	int64				iField;
	int64				iValue;
	size				i;
	uint8				j;

	for (i = 0; i < pcObject->NumRelocations(); i++)
	{
		psRelocation = pcObject->GetRelocation(i);
		iField = (int64)(uint32)puiBase + psRelocation->uiOffset;
		if (psRelocation->iTargetSection == 0)
		{
			iValue = (int64)(uint32)puiBase;
		}
		else if (psRelocation->iTargetSection == ASM65_TARGET_SYMBOL)
		{
			pvExport = KernalFindExport(pcObject->GetSymbol(psRelocation->uiTargetSymbol)->szName.Text());
			if (!pvExport)
			{
				return KERNAL_LOAD_MISSING_EXPORT;
			}
			iValue = (int64)(uint32)pvExport;
		}
		else
		{
			return KERNAL_LOAD_BAD_FILE;
		}
		iValue += psRelocation->iAddend;
		if (psRelocation->bRelative)
		{
			iValue -= iField;
		}
		if (!Asm65ApplyForm(psRelocation->uiForm, iField, &iValue) || !Asm65Fits(iValue, psRelocation->uiBytes, psRelocation->bSigned))
		{
			return KERNAL_LOAD_BAD_RELOCATION;
		}
		for (j = 0; j < psRelocation->uiBytes; j++)
		{
			puiBase[psRelocation->uiOffset + j] = (uint8)(iValue >> (8 * j));
		}
	}
	return KERNAL_LOAD_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The driver's module read from pcFile (its section's bytes still in the
// file) is put in MPU RAM, relocated (the emulator is told where, for the
// board in psPlace's slot) and its globals constructed.  psPlace's module
// gets its create function.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalPlaceDriver(CAsm65Object* pcObject, CAbstractFile* pcFile, SKernalModulePlace* psPlace)
{
	SAsm65Section*				psSection;
	uint8*						puiBase;
	int32						iInitStart;
	int32						iInitEnd;
	int32						iEntry;
	int32						iInit;
	uint16						uiResult;

	psSection = KernalModuleSection(pcObject);
	if (!psSection)
	{
		return KERNAL_LOAD_BAD_FILE;
	}
	iInitStart = KernalModuleSymbol(pcObject, KERNAL_MODULE_INIT_START);
	iInitEnd = KernalModuleSymbol(pcObject, KERNAL_MODULE_INIT_END);
	iEntry = KernalModuleSymbol(pcObject, KERNAL_DRIVER_ENTRY);
	if ((iInitStart < 0) || (iInitEnd < iInitStart) || (iEntry < 0))
	{
		return KERNAL_LOAD_BAD_FILE;
	}

	puiBase = KernalDriverMemory(psSection->uiSize);
	if (!puiBase)
	{
		return KERNAL_LOAD_NO_MEMORY;
	}
	if (!KernalReadModuleBytes(pcFile, psSection, puiBase))
	{
		return KERNAL_LOAD_BAD_FILE;
	}
	uiResult = KernalRelocateModule(pcObject, puiBase);
	if (uiResult != KERNAL_LOAD_SUCCESS)
	{
		return uiResult;
	}
	KernalDebugDriver(psPlace->uiSlot, psPlace->szPath, (uint32)puiBase, psSection->uiSize);

	//Its globals' constructors, in link order, as the start up runs the kernal's.
	for (iInit = iInitStart; iInit < iInitEnd; iInit += 4)
	{
		((KernalInitRoutine)(*(uint32*)&puiBase[iInit]))();
	}

	psPlace->psModule->fCreate = (KernalCreateDriverFunction)&puiBase[iEntry];
	return KERNAL_LOAD_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The seldom code's module read from pcFile (its section's bytes still in
// the file) is put at the start of the highest free run of main memory
// banks that holds it, relocated, and its trampolines given its place.  The
// debug port is told where it went (psPlace's path's).
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalPlaceSeldom(CAsm65Object* pcObject, CAbstractFile* pcFile, SKernalModulePlace* psPlace)
{
	SAsm65Section*	psSection;
	uint8*			puiBase;
	uint8			uiBank;
	uint16			uiResult;

	psSection = KernalModuleSection(pcObject);
	if (!psSection)
	{
		return KERNAL_LOAD_BAD_FILE;
	}
	if ((psSection->uiSize == 0) || !KernalTakeBanks(KERNAL_BANK_SELDOM, (uint16)((psSection->uiSize + KERNAL_BANK_SIZE - 1) / KERNAL_BANK_SIZE), &uiBank))
	{
		return KERNAL_LOAD_NO_MEMORY;
	}
	puiBase = (uint8*)((uint32)uiBank << 16);
	if (!KernalReadModuleBytes(pcFile, psSection, puiBase))
	{
		return KERNAL_LOAD_BAD_FILE;
	}
	uiResult = KernalRelocateModule(pcObject, puiBase);
	if (uiResult == KERNAL_LOAD_SUCCESS)
	{
		KernalFixSeldom((uint32)puiBase);
		KernalDebugSeldom(psPlace->szPath, (uint32)puiBase, psSection->uiSize);
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// A file's bytes in memory, read as a file (KernalDriverLoader.h): a
// satellite's driver or program, which MPU0 read into main memory.  In
// 32 bits, which is all such a file is: the kernal has no use for the 64
// bit runtime.
//
//////////////////////////////////////////////////////////////////////////
void CKernalBytesFile::Init(const uint8* puiBytes, uint32 uiSize)
{
	CAbstractFile::Init();
	mpuiBytes = puiBytes;
	muiSize = uiSize;
	muiPosition = 0;
}


void CKernalBytesFile::Kill(void) {}
bool CKernalBytesFile::Open(EFileMode eFileMode) { muiPosition = 0; return eFileMode == EFM_Read; }
bool CKernalBytesFile::Close(void) { return true; }
lsize CKernalBytesFile::Write(const void* pvBuffer, lsize iSize, lsize iCount) { return 0; }
filePos CKernalBytesFile::Tell(void) { return muiPosition; }
bool CKernalBytesFile::IsOpen(void) { return true; }
filePos CKernalBytesFile::Size(void) { return muiSize; }
bool CKernalBytesFile::Truncate(filePos iSize) { return false; }
bool CKernalBytesFile::Flush(void) { return true; }
bool CKernalBytesFile::Delete(void) { return false; }
const char* CKernalBytesFile::GetFilename(void) const { return ""; }


lsize CKernalBytesFile::Read(void* pvBuffer, lsize iSize, lsize iCount)
{
	uint32	uiBytes;

	uiBytes = (uint32)iSize * (uint32)iCount;
	if ((iSize == 0) || (uiBytes > muiSize - muiPosition))
	{
		return 0;
	}
	memcpy(pvBuffer, &mpuiBytes[muiPosition], uiBytes);
	muiPosition += uiBytes;
	return iCount;
}


bool CKernalBytesFile::Seek(filePos iOffset, EFileSeekOrigin iSeekOrigin)
{
	uint32	uiPosition;

	uiPosition = (uint32)iOffset;
	if (iSeekOrigin == EFSO_CURRENT)
	{
		uiPosition += muiPosition;
	}
	else if (iSeekOrigin == EFSO_END)
	{
		uiPosition += muiSize;
	}
	if (((int32)iOffset != iOffset) || (uiPosition > muiSize))
	{
		return false;
	}
	muiPosition = uiPosition;
	return true;
}




//////////////////////////////////////////////////////////////////////////
//
// The module in pcFile placed by fPlace (a driver in MPU RAM,
// KernalPlaceDriver, or the seldom code in main memory,
// KernalPlaceSeldom): its symbols and relocations go in the heap, its
// bytes are read straight to their place once it has one.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalReadModule(CAbstractFile* pcFile, KernalModulePlacer fPlace, SKernalModulePlace* psPlace)
{
	CAsm65Object	cObject;
	CChunkFile		cChunkFile;
	bool			bLoaded;
	uint16			uiResult;

	cObject.Init("");
	cObject.SetSkipSectionBytes(true);
	cChunkFile.Init(pcFile);
	bLoaded = cChunkFile.ReadOpen();
	bLoaded = bLoaded && cObject.ReadChunks(&cChunkFile);
	uiResult = bLoaded ? fPlace(&cObject, pcFile, psPlace) : KERNAL_LOAD_BAD_FILE;
	cChunkFile.ReadClose();		//Frees what a read that failed allocated too.
	cChunkFile.Kill();
	cObject.Kill();
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The module at psPlace's path on the card, read and placed by fPlace:
// KERNAL_LOAD_NOT_FOUND if there isn't one.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalReadModuleFile(KernalModulePlacer fPlace, SKernalModulePlace* psPlace)
{
	CFatFile			cFile;
	CFatAbstractFile	cFatAbstractFile;
	uint16				uiResult;

	if (KernalOpenOn(&cFile, &gcKernalVolume, psPlace->szPath, FAT_FILE_ACCESS_READ) != FAT_SUCCESS)
	{
		return KERNAL_LOAD_NOT_FOUND;
	}
	cFatAbstractFile.Init(&cFile);
	uiResult = KernalReadModule(&cFatAbstractFile, fPlace, psPlace);
	cFile.Close();
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The driver file szFile, loaded if it isn't already: from puiBytes (its
// uiSize bytes) if they are given, else from KERNAL_DRIVER_DIRECTORY.
// Unless it is KERNAL_LOAD_SUCCESS *ppsModule is NULL, and any MPU RAM the
// driver was given is free again (none of the driver has run).
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalLoadModule(const char* szFile, uint16 uiSlot, const uint8* puiBytes, uint32 uiSize, SKernalModule** ppsModule)
{
	char				szPath[KERNAL_DRIVER_PATH_LENGTH];
	CKernalBytesFile	cBytesFile;
	SKernalModulePlace	sPlace;
	SKernalDriverRoom	sRoom;
	SKernalModule*		psModule;
	uint16				uiResult;
	uint16				i;

	*ppsModule = NULL;
	for (i = 0; i < guiKernalNumModules; i++)
	{
		if (StringCompare(gasKernalModules[i].szFile, szFile) == 0)
		{
			*ppsModule = &gasKernalModules[i];
			return KERNAL_LOAD_SUCCESS;
		}
	}
	if (guiKernalNumModules == KERNAL_MAX_MODULES)
	{
		return KERNAL_LOAD_TOO_MANY;
	}

	strcpy(szPath, KERNAL_DRIVER_DIRECTORY);
	//noinspection UnboundedFormat: szFile is a device ROM's, which ends in DEVICE_ROM_DRIVER_LENGTH: szPath is the directory's length more.
	strcat(szPath, szFile);
	psModule = &gasKernalModules[guiKernalNumModules];
	sPlace.psModule = psModule;
	sPlace.uiSlot = uiSlot;
	sPlace.szPath = szPath;
	sRoom = gsKernalDriverRoom;
	if (puiBytes)
	{
		cBytesFile.Init(puiBytes, uiSize);
		uiResult = KernalReadModule(&cBytesFile, KernalPlaceDriver, &sPlace);
	}
	else
	{
		uiResult = KernalReadModuleFile(KernalPlaceDriver, &sPlace);
	}
	if (uiResult == KERNAL_LOAD_SUCCESS)
	{
		//noinspection UnboundedFormat: szFile is a device ROM's, whose field is as long as this one.
		strcpy(psModule->szFile, szFile);
		psModule->uiNumDrivers = 0;
		guiKernalNumModules++;
		*ppsModule = psModule;
	}
	else
	{
		gsKernalDriverRoom = sRoom;
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Starts a driver for the board in uiSlot from the driver file its device
// ROM names (loaded once, however many boards use it: each gets the next
// driver it creates), from KERNAL_DRIVER_DIRECTORY, or from puiBytes (the
// file's uiSize bytes) if they are given.  Returns KERNAL_LOAD_SUCCESS or
// why it couldn't.  A seldom entry (Kernal.h).
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalLoadDriverFrom(uint16 uiSlot, const uint8* puiBytes, uint32 uiSize)
{
	SKernalModule*	psModule;
	CKernalDriver*	pcDriver;
	uint16			uiResult;

	uiResult = KernalLoadModule(gasKernalDevices[uiSlot].psROM->szDriverFile, uiSlot, puiBytes, uiSize, &psModule);
	if (uiResult != KERNAL_LOAD_SUCCESS)
	{
		return uiResult;
	}
	pcDriver = psModule->fCreate(psModule->uiNumDrivers);
	if (!pcDriver || (KernalStartDriver(pcDriver, uiSlot) != KERNAL_DRIVER_SUCCESS))
	{
		return KERNAL_LOAD_NO_DRIVER;
	}
	psModule->uiNumDrivers++;
	return KERNAL_LOAD_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The seldom code, \OS\OS3.SYS, loaded into main memory (main, once the
// late code is loaded, before anything can call it): KERNAL_LOAD_SUCCESS
// or why it couldn't be.  The module must be there: the kernal stops
// without it.
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalLoadSeldom(void)
{
	SKernalModulePlace	sPlace;

	sPlace.psModule = NULL;
	sPlace.uiSlot = 0;
	sPlace.szPath = KERNAL_SELDOM_FILE;
	return KernalReadModuleFile(KernalPlaceSeldom, &sPlace);
}


//////////////////////////////////////////////////////////////////////////
//
// KernalLoadDriverFrom with the file from the card.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalLoadDriver(uint16 uiSlot)
{
	return KernalLoadDriverFrom(uiSlot, NULL, 0);
}
