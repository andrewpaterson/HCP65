#ifndef __HCP65_DEVICE_H__
#define __HCP65_DEVICE_H__
#include "BaseLib/PrimitiveTypes.h"
#include "DeviceRomLib/DeviceROM.h"


#define HCP65_NEVER				0xFFFFFFFFFFFFFFFFULL	//A NextEvent that will not happen.
#define HCP65_SMALL_SLOT_SIZE	0x8000					//Devices 0 to 7.
#define HCP65_LARGE_SLOT_SIZE	0x20000					//Devices 16 to 19.

#define HCP65_DEVICE_MANUFACTURER	"HCP65"				//The HCP65's own boards' device ROMs.


class CHCP65;
class CHCP65CoprocessorBoard;
class CMarkupTag;
class CChars;
class CXMLWriter;


//A board in one of the HCP65's device sockets (or the processor board's own registers in slot 0).
//
//Read and Write are given the offset within the device's slot.  A device that changes over time keeps
//its own time: CatchUp is called before every access with the CPU cycle being accessed, and at the end of
//every run chunk.  NextEvent says when the device's interrupt will next change on its own, so that the
//computer can stop the processor then and raise it on time.
//
//LoadXML sets the board up from its <Board> tag in a mainboard description (CHCP65Mainboard), after Init; SaveXML
//writes what LoadXML reads into the open <Board> tag.
//
//A board with memory windows gives the HCP65 its chips (GetMemoryChip), which it maps into main memory and reads and
//writes directly.  A chip whose writes the board must see (IsMemoryChipWatched: the Video Board's, while a pixel write
//also writes its palette byte) has them given to WriteMemoryChip in place; the board calls CHCP65::MapMainMemory when
//what it would answer to either changes.  The HCP65 maps a chip a bank at a time (GetMemoryChipBank), so a board whose
//window is in parts (the Coprocessor Board's, a coprocessor's 1MB at a time) answers only the banks it has on the bus.
class CHCP65Device
{
protected:
	CHCP65*		mpcHCP65;
	uint32		muiMinimumSlotSize;
	bool		mbHeldInReset;

public:
	void			Init(uint32 uiMinimumSlotSize);
	virtual void	Kill(void);

	void			Attach(CHCP65* pcHCP65);
	uint32			GetMinimumSlotSize(void) const;
	virtual bool	LoadXML(CMarkupTag* pcTag, const char* szDirectory, CChars* pszError);
	virtual void	SaveXML(CXMLWriter* pcWriter);

	virtual uint8	Read(uint32 uiOffset) = 0;
	virtual void	Write(uint32 uiOffset, uint8 uiValue) = 0;

	virtual void	Reset(void);
	virtual void	SetHeldInReset(bool bHeld);
	bool			IsHeldInReset(void) const;

	virtual void	CatchUp(uint64 uiCycle);
	virtual uint64	NextEvent(void);
	virtual bool	IsInterrupting(void);
	virtual uint8*	GetMemoryChip(int iChip);
	virtual uint8*	GetMemoryChipBank(int iChip, int iBank);
	virtual bool	IsMemoryChipWatched(int iChip);
	virtual void	WriteMemoryChip(int iChip, uint32 uiOffset, uint8 uiValue);

	virtual CHCP65CoprocessorBoard*	AsCoprocessorBoard(void);
};


#endif // __HCP65_DEVICE_H__
