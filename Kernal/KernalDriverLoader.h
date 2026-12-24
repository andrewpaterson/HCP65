#ifndef __KERNAL_DRIVER_LOADER_H__
#define __KERNAL_DRIVER_LOADER_H__
#include "BaseLib/PrimitiveTypes.h"
#include "KernalMemory.h"
#include "Kernal.h"
#include "BaseLib/AbstractFile.h"


#define KERNAL_DRIVER_DIRECTORY			"\\OS\\Drivers\\"		//Where a board's device ROM's driver file is.
#define KERNAL_DRIVER_ENTRY				"_KernalCreateDriver"	//extern "C" CKernalDriver* KernalCreateDriver(uint16 uiIndex).
#define KERNAL_MAX_MODULES				16						//Different driver files loaded.
#define KERNAL_DRIVER_MEMORY_END		KERNAL_MPU_HEAP_START	//Drivers go in MPU RAM after the kernal, up to its heap.
#define KERNAL_DRIVER_GAPS				4						//The ends of banks a driver skipped that are kept for smaller ones.

//What loading a board's driver or the seldom code (KernalLoadSeldom) came to.
#define KERNAL_LOAD_SUCCESS				0
#define KERNAL_LOAD_NOT_FOUND			1		//No such file.
#define KERNAL_LOAD_BAD_FILE			2		//Not a module, or a driver's without its entry and init table.
#define KERNAL_LOAD_NO_MEMORY			3		//No room: a driver's in MPU RAM, the seldom code's in main memory.
#define KERNAL_LOAD_MISSING_EXPORT		4		//It uses a name the kernal doesn't export.
#define KERNAL_LOAD_BAD_RELOCATION		5		//A field it can't be written in where it was put.
#define KERNAL_LOAD_NO_DRIVER			6		//A driver's create function gave no driver, or the driver couldn't drive the board.
#define KERNAL_LOAD_TOO_MANY			7		//KERNAL_MAX_MODULES driver files are loaded already.


//A file's bytes in memory, read as a file: a satellite's driver or program, which MPU0 read into main memory
//(KernalLoadDriverFrom, KernalCreateProcess).
class CKernalBytesFile : public CAbstractFile
{
protected:
	const uint8*	mpuiBytes;
	uint32			muiSize;
	uint32			muiPosition;

public:
	void		Init(const uint8* puiBytes, uint32 uiSize);
	void		Kill(void) override;
	bool		Open(EFileMode eFileMode) override;
	bool		Close(void) override;
	lsize		Read(void* pvBuffer, lsize iSize, lsize iCount) override;
	bool		Seek(filePos iOffset, EFileSeekOrigin iSeekOrigin) override;
	lsize		Write(const void* pvBuffer, lsize iSize, lsize iCount) override;
	filePos		Tell(void) override;
	bool		IsOpen(void) override;
	filePos		Size(void) override;
	bool		Truncate(filePos iSize) override;
	bool		Flush(void) override;
	bool		Delete(void) override;
	const char*	GetFilename(void) const override;
};


//A name a loaded driver may use and what it is (KernalExports.asm).
struct SKernalExport
{
	const char*	szName;
	void*		pvAddress;
};


//The tables (KernalExports.asm): each one's first byte and how many exports it has.  gauiKernalExports is what a
//driver may call from its interrupt handler too, gauiKernalCallExports what it calls only outside it (main memory and
//the SD card's: the bus rule).
extern "C" const uint8			gauiKernalExports;
extern "C" const uint16			guiKernalNumExports;
extern "C" const uint8			gauiKernalCallExports;
extern "C" const uint16			guiKernalNumCallExports;


void*	KernalFindExport(const char* szName);
uint16	KernalLoadDriver(uint16 uiSlot);
extern "C" KERNAL_NO_INLINE uint16	KernalLoadDriverFrom(uint16 uiSlot, const uint8* puiBytes, uint32 uiSize);	//A seldom entry (Kernal.h).

//The seldom code (Kernal.h's KERNAL_SELDOM_FILE), which main loads once the late code is: a late entry, so never inlined.
extern "C" KERNAL_NO_INLINE uint16	KernalLoadSeldom(void);


#endif // __KERNAL_DRIVER_LOADER_H__
