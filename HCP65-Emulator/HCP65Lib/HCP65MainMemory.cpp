#include "HCP65.h"
#include "HCP65MainMemory.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65MainMemory::Init(void)
{
	memset(mapuiBanks, 0, sizeof(mapuiBanks));
	memset(mapcWatchedBanks, 0, sizeof(mapcWatchedBanks));
	memset(mapcProcessors, 0, sizeof(mapcProcessors));
	miProcessors = 0;
	mcPhysicalDataWatches.Init();
	mbContention = false;
	memset(mauiBusyUntil, 0, sizeof(mauiBusyUntil));
	mbFill = false;
	muiFillByte = HCP65_DEBUG_FILL_BYTE;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65MainMemory::Kill(void)
{
	mcPhysicalDataWatches.Kill();
	miProcessors = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// pcProcessor shares this main memory, after those added before it.  The
// first's memory boards are main memory.  False if there are already
// HCP65_MAX_PROCESSORS.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65MainMemory::AddProcessor(CHCP65* pcProcessor)
{
	if (miProcessors >= HCP65_MAX_PROCESSORS)
	{
		return false;
	}
	mapcProcessors[miProcessors] = pcProcessor;
	miProcessors++;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// pcProcessor's place among the processors sharing this main memory: 0
// for one never added (a processor alone, with a main memory of its own).
//
//////////////////////////////////////////////////////////////////////////
int CHCP65MainMemory::IndexOf(CHCP65* pcProcessor) const
{
	int		i;

	for (i = 0; i < miProcessors; i++)
	{
		if (mapcProcessors[i] == pcProcessor)
		{
			return i;
		}
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int CHCP65MainMemory::NumProcessors(void) const
{
	return miProcessors;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CHCP65* CHCP65MainMemory::GetProcessor(int iIndex) const
{
	return ((iIndex >= 0) && (iIndex < miProcessors)) ? mapcProcessors[iIndex] : NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The machine's reset: Contention and a device's use of the bus are
// cleared.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65MainMemory::Reset(void)
{
	mbContention = false;
	memset(mauiBusyUntil, 0, sizeof(mauiBusyUntil));
}


//////////////////////////////////////////////////////////////////////////
//
// Each 64KB bank of main memory as the first processor's memory boards
// and channel have it: a socket's chip A is the lower 2MB of its window,
// chip B the upper.  Where two sockets share a window the first in the
// channel's order answers.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65MainMemory::Map(void)
{
	CHCP65MemoryChannel*	pcChannel;
	CHCP65Device*			pcDevice;
	uint8*					puiBank;
	uint32					uiBank;
	int						iSocket;
	int						iSlot;
	int						iChip;
	int						i;

	memset(mapuiBanks, 0, sizeof(mapuiBanks));
	memset(mapcWatchedBanks, 0, sizeof(mapcWatchedBanks));
	pcChannel = (miProcessors > 0) ? mapcProcessors[0]->GetMemoryChannel() : NULL;
	if (!pcChannel)
	{
		return;
	}
	for (iSocket = 0; iSocket < HCP65_MEMORY_NUM_SOCKETS; iSocket++)
	{
		iSlot = pcChannel->GetSocketSlot(iSocket);
		pcDevice = (iSlot >= 0) ? mapcProcessors[0]->GetDevice(iSlot) : NULL;
		for (iChip = 0; pcDevice && (iChip < 2); iChip++)
		{
			uiBank = (uint32)pcChannel->GetSocketWindow(iSocket) * (HCP65_MEMORY_WINDOW_SIZE >> 16) + (uint32)iChip * (HCP65_MEMORY_CHIP_SIZE >> 16);
			for (i = 0; i < (HCP65_MEMORY_CHIP_SIZE >> 16); i++, uiBank++)
			{
				puiBank = pcDevice->GetMemoryChipBank(iChip, i);
				if (puiBank && !mapuiBanks[uiBank])
				{
					mapuiBanks[uiBank] = puiBank;
					if (pcDevice->IsMemoryChipWatched(iChip))
					{
						mapcWatchedBanks[uiBank] = pcDevice;
						mauiWatchedChips[uiBank] = (uint8)iChip;
						mauiWatchedBanks[uiBank] = (uint8)i;
					}
				}
			}
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The 64KB bank uiBank's memory, NULL if no chip answers it.
//
//////////////////////////////////////////////////////////////////////////
uint8* CHCP65MainMemory::GetBank(uint32 uiBank) const
{
	return mapuiBanks[uiBank & 0xFF];
}


//////////////////////////////////////////////////////////////////////////
//
// The byte at uiPhysical, NULL if no chip answers it.
//
//////////////////////////////////////////////////////////////////////////
uint8* CHCP65MainMemory::At(uint32 uiPhysical) const
{
	uint8*	puiBank;

	puiBank = mapuiBanks[(uiPhysical >> 16) & 0xFF];
	return puiBank ? &puiBank[uiPhysical & 0xFFFF] : NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The byte at uiPhysical as the bus reads it: $FF where no chip answers,
// or once Contention has shut main memory off.
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65MainMemory::Read(uint32 uiPhysical) const
{
	uint8*	puiBank;

	puiBank = mapuiBanks[(uiPhysical >> 16) & 0xFF];
	return (!mbContention && puiBank) ? puiBank[uiPhysical & 0xFFFF] : 0xFF;
}


//////////////////////////////////////////////////////////////////////////
//
// uiValue written at uiPhysical: a watched chip's board is given it,
// nothing is written where no chip answers or once Contention is latched.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65MainMemory::Write(uint32 uiPhysical, uint8 uiValue)
{
	uint8*	puiBank;
	uint32	uiBank;

	uiBank = (uiPhysical >> 16) & 0xFF;
	puiBank = mapuiBanks[uiBank];
	if (mbContention || !puiBank)
	{
		return;
	}
	if (mapcWatchedBanks[uiBank])
	{
		mapcWatchedBanks[uiBank]->WriteMemoryChip(mauiWatchedChips[uiBank], ((uint32)mauiWatchedBanks[uiBank] << 16) | (uiPhysical & 0xFFFF), uiValue);
	}
	else
	{
		puiBank[uiPhysical & 0xFFFF] = uiValue;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A device in pcProcessor's socket (the SD Card Board's DMA) uses main
// memory in that processor's slot until cycle uiUntil.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65MainMemory::SetBusy(CHCP65* pcProcessor, uint64 uiUntil)
{
	int		iIndex;

	iIndex = IndexOf(pcProcessor);
	if (uiUntil > mauiBusyUntil[iIndex])
	{
		mauiBusyUntil[iIndex] = uiUntil;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a device has main memory in pcProcessor's slot at cycle
// uiCycle.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65MainMemory::IsBusy(CHCP65* pcProcessor, uint64 uiCycle) const
{
	int		iIndex;

	iIndex = IndexOf(pcProcessor);
	return (mauiBusyUntil[iIndex] != 0) && (uiCycle < mauiBusyUntil[iIndex]);
}


//////////////////////////////////////////////////////////////////////////
//
// Two masters met on main memory: it is shut off, and every processor's
// NMI is held low until the machine is reset.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65MainMemory::SetContention(void)
{
	int		i;

	if (mbContention)
	{
		return;
	}
	mbContention = true;
	for (i = 0; i < miProcessors; i++)
	{
		mapcProcessors[i]->UpdateInterrupts();
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65MainMemory::IsContention(void) const
{
	return mbContention;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65MainMemory::SetFill(bool bFill, uint8 uiFillByte)
{
	mbFill = bFill;
	muiFillByte = uiFillByte;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65MainMemory::IsFill(void) const
{
	return mbFill;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65MainMemory::GetFillByte(void) const
{
	return muiFillByte;
}


//////////////////////////////////////////////////////////////////////////
//
// In fill mode, the 64KB bank uiBank is filled (by the host).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65MainMemory::FillBank(uint8 uiBank)
{
	if (mbFill && mapuiBanks[uiBank])
	{
		memset(mapuiBanks[uiBank], muiFillByte, 0x10000);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Watches at main memory's physical addresses, whoever accesses it.
//
//////////////////////////////////////////////////////////////////////////
CDataWatches* CHCP65MainMemory::GetPhysicalDataWatches(void)
{
	return &mcPhysicalDataWatches;
}
