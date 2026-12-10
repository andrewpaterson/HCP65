#include "HCP65.h"
#include "HCP65ProcessorDevices.h"


//////////////////////////////////////////////////////////////////////////
//
// Not yet reset: as after one, MPU1 to MPU3 would be held.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ProcessorFullDevice::Init(void)
{
	int		i;

	CHCP65Device::Init(HCP65_SMALL_SLOT_SIZE);
	for (i = 0; i < HCP65_PROCESSOR_DEVICE_OTHERS; i++)
	{
		mapcOthers[i] = NULL;
		mapcSmall[i] = NULL;
	}
	muiResets = (1 << HCP65_PROCESSOR_DEVICE_OTHERS) - 1;
	muiNMIs = 0;
	muiIRQs = 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ProcessorFullDevice::Kill(void)
{
	int		i;

	for (i = 0; i < HCP65_PROCESSOR_DEVICE_OTHERS; i++)
	{
		mapcOthers[i] = NULL;
		mapcSmall[i] = NULL;
	}
	CHCP65Device::Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// MPUn (1 to 3) is pcHCP65, with pcSmall in its device 7; NULL for both
// when it isn't fitted.  It is held in reset at once if the register says.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ProcessorFullDevice::SetProcessor(int iMPU, CHCP65* pcHCP65, CHCP65ProcessorSmallDevice* pcSmall)
{
	int		i;

	if ((iMPU < 1) || (iMPU > HCP65_PROCESSOR_DEVICE_OTHERS))
	{
		return;
	}
	i = iMPU - 1;
	mapcOthers[i] = pcHCP65;
	mapcSmall[i] = pcSmall;
	if (pcSmall)
	{
		pcSmall->SetFull(this, iMPU);
	}
	if (pcHCP65)
	{
		pcHCP65->SetHeldInReset((muiResets & (1 << i)) != 0);
		pcHCP65->UpdateInterrupts();
	}
	RequestChanged();
}


//////////////////////////////////////////////////////////////////////////
//
// The registers, through the inverting '540s: each reads back as written,
// and the requests as 1 for a processor asking.
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65ProcessorFullDevice::Read(uint32 uiOffset)
{
	switch (uiOffset & 0x1F)
	{
	case HCP65_PROCESSOR_FULL_REQUESTS:
		return Requests();
	case HCP65_PROCESSOR_FULL_RESETS:
		return muiResets;
	case HCP65_PROCESSOR_FULL_NMIS:
		return muiNMIs;
	case HCP65_PROCESSOR_FULL_IRQS:
		return muiIRQs;
	default:
		return HCP65_PROCESSOR_DEVICE_OPEN_BUS;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The '273s load at the end of the write (their fault 2 fixed), and not
// while the device's reset holds them clear.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ProcessorFullDevice::Write(uint32 uiOffset, uint8 uiValue)
{
	uint8	uiBits;

	if (mbHeldInReset)
	{
		return;
	}
	uiBits = (uint8)(uiValue & ((1 << HCP65_PROCESSOR_DEVICE_OTHERS) - 1));
	switch (uiOffset & 0x1F)
	{
	case HCP65_PROCESSOR_FULL_RESETS:
		Change(uiBits, muiNMIs, muiIRQs);
		break;
	case HCP65_PROCESSOR_FULL_NMIS:
		Change(muiResets, uiBits, muiIRQs);
		break;
	case HCP65_PROCESSOR_FULL_IRQS:
		Change(muiResets, muiNMIs, uiBits);
		break;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// ~{Device Reset} clears the '273s: the others are held in reset, with no
// NMI or IRQ to them.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ProcessorFullDevice::Reset(void)
{
	Change((1 << HCP65_PROCESSOR_DEVICE_OTHERS) - 1, 0, 0);
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0's device 7 interrupt: any of the others asking (IC5's AND).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65ProcessorFullDevice::IsInterrupting(void)
{
	return Requests() != 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether MPUn's device 7 interrupt line is held low.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65ProcessorFullDevice::IsInterruptingOther(int iMPU) const
{
	if ((iMPU < 1) || (iMPU > HCP65_PROCESSOR_DEVICE_OTHERS))
	{
		return false;
	}
	return (muiIRQs & (1 << (iMPU - 1))) != 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65ProcessorFullDevice::IsHoldingInReset(int iMPU) const
{
	if ((iMPU < 1) || (iMPU > HCP65_PROCESSOR_DEVICE_OTHERS))
	{
		return false;
	}
	return (muiResets & (1 << (iMPU - 1))) != 0;
}


//////////////////////////////////////////////////////////////////////////
//
// A Small Device's request changed: MPU0's IRQ follows.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ProcessorFullDevice::RequestChanged(void)
{
	if (mpcHCP65)
	{
		mpcHCP65->UpdateInterrupts();
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65ProcessorFullDevice::Requests(void)
{
	uint8	uiRequests;
	int		i;

	uiRequests = 0;
	for (i = 0; i < HCP65_PROCESSOR_DEVICE_OTHERS; i++)
	{
		if (mapcSmall[i] && mapcSmall[i]->IsRequesting())
		{
			uiRequests |= (uint8)(1 << i);
		}
	}
	return uiRequests;
}


//////////////////////////////////////////////////////////////////////////
//
// The registers become these, and the others see the change: a reset held
// or released (a release starts the processor from its reset vector), an
// NMI's falling edge latching Break 2, an IRQ line's level.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ProcessorFullDevice::Change(uint8 uiResets, uint8 uiNMIs, uint8 uiIRQs)
{
	uint8	uiOldResets;
	uint8	uiOldNMIs;
	uint8	uiOldIRQs;
	uint8	uiBit;
	int		i;
	CHCP65*	pcOther;

	uiOldResets = muiResets;
	uiOldNMIs = muiNMIs;
	uiOldIRQs = muiIRQs;
	muiResets = uiResets;
	muiNMIs = uiNMIs;
	muiIRQs = uiIRQs;
	for (i = 0; i < HCP65_PROCESSOR_DEVICE_OTHERS; i++)
	{
		pcOther = mapcOthers[i];
		if (pcOther == NULL)
		{
			continue;
		}
		uiBit = (uint8)(1 << i);
		if ((uiOldResets ^ uiResets) & uiBit)
		{
			pcOther->SetHeldInReset((uiResets & uiBit) != 0);
		}
		if ((uiNMIs & uiBit) && !(uiOldNMIs & uiBit))
		{
			pcOther->SetBreak(2);
		}
		if ((uiOldIRQs ^ uiIRQs) & uiBit)
		{
			pcOther->UpdateInterrupts();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ProcessorSmallDevice::Init(void)
{
	CHCP65Device::Init(HCP65_SMALL_SLOT_SIZE);
	mbRequest = false;
	mpcFull = NULL;
	miMPU = 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ProcessorSmallDevice::Kill(void)
{
	mpcFull = NULL;
	CHCP65Device::Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The Full Device, on MPU0, of which this is MPUn's.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ProcessorSmallDevice::SetFull(CHCP65ProcessorFullDevice* pcFull, int iMPU)
{
	mpcFull = pcFull;
	miMPU = iMPU;
}


//////////////////////////////////////////////////////////////////////////
//
// D0 is the request; D1-D7 read 0 (IC1's inputs are grounded).
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65ProcessorSmallDevice::Read(uint32 uiOffset)
{
	if ((uiOffset & 0x1F) == HCP65_PROCESSOR_SMALL_REQUEST)
	{
		return mbRequest ? 1 : 0;
	}
	return HCP65_PROCESSOR_DEVICE_OPEN_BUS;
}


//////////////////////////////////////////////////////////////////////////
//
// The '74 loads D0 at the end of the write (as the Full Device's fault 2
// fix), and not while its reset holds it clear.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ProcessorSmallDevice::Write(uint32 uiOffset, uint8 uiValue)
{
	bool	bRequest;

	if (mbHeldInReset || ((uiOffset & 0x1F) != HCP65_PROCESSOR_SMALL_REQUEST))
	{
		return;
	}
	bRequest = (uiValue & 1) != 0;
	if (bRequest != mbRequest)
	{
		mbRequest = bRequest;
		if (mpcFull)
		{
			mpcFull->RequestChanged();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ProcessorSmallDevice::Reset(void)
{
	if (mbRequest)
	{
		mbRequest = false;
		if (mpcFull)
		{
			mpcFull->RequestChanged();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The slot's interrupt line is the Full Device's IRQ to this processor,
// whatever this board's reset.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65ProcessorSmallDevice::IsInterrupting(void)
{
	return mpcFull && mpcFull->IsInterruptingOther(miMPU);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65ProcessorSmallDevice::IsRequesting(void) const
{
	return mbRequest;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int CHCP65ProcessorSmallDevice::GetMPU(void) const
{
	return miMPU;
}
