#include <string.h>
#include "User/HCP65User.h"
#include "User/HCP65CoprocessorBoard.h"
#include "KernalDriver.h"
#include "KernalProcessors.h"
#include "Kernal.h"
#include "KernalProcess.h"
#include "KernalScheduler.h"
#include "KernalInterrupts.h"
#include "KernalConsole.h"
#include "KernalDeviceCalls.h"


//KERNAL_DEVICE_SUCCESS to KERNAL_DEVICE_TIMEOUT are a driver's KERNAL_DRIVER_* results, passed on as they are.
#define KERNAL_DEVICE_CALL_RESULT	20		//SKernalDeviceCall's uiResult.


//A handle: unit uiUnit of the board in uiSlot, uiOwner's (the driver's owner of the unit too: KernalCallerOwner, or
//KERNAL_DRIVER_KERNAL_OWNER for the kernal's and the drivers'), KERNAL_DRIVER_NO_OWNER when the handle is free.
struct SKernalHandle
{
	uint8	uiOwner;
	uint8	uiSlot;
	uint16	uiUnit;
};


static SKernalHandle	gasKernalHandles[KERNAL_MAX_HANDLES];


//A driver's result is the device call's (KernalDriver.h's codes are HCP65User.h's).
static_assert(KERNAL_DRIVER_SUCCESS == KERNAL_DEVICE_SUCCESS, "KERNAL_DRIVER_SUCCESS");
static_assert(KERNAL_DRIVER_NOT_SUPPORTED == KERNAL_DEVICE_NOT_SUPPORTED, "KERNAL_DRIVER_NOT_SUPPORTED");
static_assert(KERNAL_DRIVER_BAD_UNIT == KERNAL_DEVICE_BAD_UNIT, "KERNAL_DRIVER_BAD_UNIT");
static_assert(KERNAL_DRIVER_IN_USE == KERNAL_DEVICE_IN_USE, "KERNAL_DRIVER_IN_USE");
static_assert(KERNAL_DRIVER_NOT_OPEN == KERNAL_DEVICE_NOT_OPEN, "KERNAL_DRIVER_NOT_OPEN");
static_assert(KERNAL_DRIVER_BAD_ARGUMENT == KERNAL_DEVICE_BAD_ARGUMENT, "KERNAL_DRIVER_BAD_ARGUMENT");
static_assert(KERNAL_DRIVER_FAILED == KERNAL_DEVICE_FAILED, "KERNAL_DRIVER_FAILED");
static_assert(KERNAL_DRIVER_TIMEOUT == KERNAL_DEVICE_TIMEOUT, "KERNAL_DRIVER_TIMEOUT");
static_assert(KERNAL_DRIVER_NOT_FOUND == KERNAL_DEVICE_NOT_FOUND, "KERNAL_DRIVER_NOT_FOUND");
static_assert(KERNAL_DRIVER_NO_HANDLES == KERNAL_DEVICE_NO_HANDLES, "KERNAL_DRIVER_NO_HANDLES");

//KernalDeviceInfoCall copies a device ROM's names, whose last byte is 0, into an SKernalDeviceInfo.
static_assert(DEVICE_ROM_NAME_LENGTH <= KERNAL_DEVICE_NAME_LENGTH, "DEVICE_ROM_NAME_LENGTH");
static_assert(DEVICE_ROM_MAKER_LENGTH <= KERNAL_DEVICE_NAME_LENGTH, "DEVICE_ROM_MAKER_LENGTH");
static_assert(KERNAL_DRIVER_BAD_HANDLE == KERNAL_DEVICE_BAD_HANDLE, "KERNAL_DRIVER_BAD_HANDLE");


KERNAL_NO_INLINE static uint16 KernalOpenHandle(CKernalDriver* pcDriver, uint16 uiUnit, uint8 uiOwner, uint32* puiHandle);
KERNAL_NO_INLINE static uint16 KernalCloseHandle(uint16 uiHandle, uint8 uiOwner);


//////////////////////////////////////////////////////////////////////////
//
// The handle table's entry for uiHandle (KERNAL_FIRST_DEVICE_HANDLE on,
// this processor's number above KERNAL_DEVICE_PROCESSOR_SHIFT), NULL if
// it isn't one.
//
//////////////////////////////////////////////////////////////////////////
static SKernalHandle* KernalGetHandle(uint16 uiHandle)
{
	if ((uiHandle >> KERNAL_DEVICE_PROCESSOR_SHIFT) != KernalProcessorNumber())
	{
		return NULL;
	}
	uiHandle &= KERNAL_DEVICE_SOCKET_MASK;
	if ((uiHandle < KERNAL_FIRST_DEVICE_HANDLE) || (uiHandle >= KERNAL_FIRST_DEVICE_HANDLE + KERNAL_MAX_HANDLES))
	{
		return NULL;
	}
	return &gasKernalHandles[uiHandle - KERNAL_FIRST_DEVICE_HANDLE];
}


//////////////////////////////////////////////////////////////////////////
//
// The driver and unit of uiHandle if uiOwner (SKernalHandle's) has it
// open, NULL if not.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static CKernalDriver* KernalOwnedDriver(uint16 uiHandle, uint8 uiOwner, uint16* puiUnit)
{
	SKernalHandle*	psHandle;

	psHandle = KernalGetHandle(uiHandle);
	if (!psHandle || (psHandle->uiOwner != uiOwner))
	{
		return NULL;
	}
	*puiUnit = psHandle->uiUnit;
	return KernalGetDriver(psHandle->uiSlot);
}


static CKernalDriver* KernalHandleDriver(uint16 uiHandle, uint16* puiUnit)
{
	return KernalOwnedDriver(uiHandle, KernalCallerOwner(KernalCallerID()), puiUnit);
}


//////////////////////////////////////////////////////////////////////////
//
// The running device call, run by processor uiTo (C5): its result,
// KERNAL_DEVICE_NOT_FOUND if it wasn't run (no such processor, or it
// didn't answer).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalForwardDevice(uint16 uiTo)
{
	if ((uiTo >= KERNAL_MAX_PROCESSORS) || !KernalForwardRunningCall((uint8)uiTo, KERNAL_FORWARD_TICKS))
	{
		return KERNAL_DEVICE_NOT_FOUND;
	}
	return gsKernalCall.uiA;
}


//////////////////////////////////////////////////////////////////////////
//
// The uiIndex'th board in the device sockets, written to the running
// process's memory at uiAddress.  A seldom entry (Kernal.h).
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE uint16 KernalDeviceInfoCall(uint16 uiIndex, uint32 uiAddress)
{
	SKernalDeviceInfo	sInfo;
	SKernalDeviceROM*	psROM;
	SKernalSharedBoard*	psBoard;
	CKernalDriver*		pcDriver;
	uint16				uiSlot;

	for (uiSlot = 0; uiSlot < KERNAL_NUM_DEVICE_SLOTS; uiSlot++)
	{
		psROM = gasKernalDevices[uiSlot].psROM;
		if (!psROM)
		{
			continue;
		}
		if (uiIndex > 0)
		{
			uiIndex--;
			continue;
		}

		memset(&sInfo, 0, sizeof(SKernalDeviceInfo));
		pcDriver = KernalGetDriver(uiSlot);
		sInfo.uiSlot = uiSlot;
		sInfo.uiNumUnits = pcDriver ? pcDriver->NumUnits() : 0;
		sInfo.uiRevision = psROM->uiRevision;
		sInfo.uiOpen = (pcDriver && pcDriver->IsOpen()) ? 1 : 0;
		//noinspection UnboundedFormat: a device ROM's text ends in its own field, no longer than this one (the static_asserts above).
		strcpy(sInfo.szName, psROM->szName);
		//noinspection UnboundedFormat: as szName.
		strcpy(sInfo.szManufacturer, psROM->szManufacturer);
		if (pcDriver && (gsKernalStatus.uiLoadedDrivers & ((uint32)1 << uiSlot)))
		{
			strncpy(sInfo.szDriverFile, psROM->szDriverFile, KERNAL_DEVICE_DRIVER_LENGTH - 1);
		}
		return KernalCopyToUser(uiAddress, (uint8*)&sInfo, sizeof(SKernalDeviceInfo)) ? KERNAL_DEVICE_SUCCESS : KERNAL_DEVICE_BAD_ARGUMENT;
	}

	//Then the satellites' boards, on Mainboard Full (C5).
	psBoard = KernalSatelliteBoard(uiIndex, &uiSlot);
	if (psBoard == NULL)
	{
		return KERNAL_DEVICE_NOT_FOUND;
	}
	memset(&sInfo, 0, sizeof(SKernalDeviceInfo));
	sInfo.uiSlot = uiSlot;
	sInfo.uiNumUnits = psBoard->uiNumUnits;
	sInfo.uiRevision = psBoard->uiRevision;
	//noinspection UnboundedFormat: a device ROM's text ends in its own field, no longer than this one (the static_asserts above).
	strcpy(sInfo.szName, psBoard->szName);
	//noinspection UnboundedFormat: as szName.
	strcpy(sInfo.szManufacturer, psBoard->szManufacturer);
	if (psBoard->uiLoaded)
	{
		strncpy(sInfo.szDriverFile, psBoard->szDriverFile, KERNAL_DEVICE_DRIVER_LENGTH - 1);
	}
	return KernalCopyToUser(uiAddress, (uint8*)&sInfo, sizeof(SKernalDeviceInfo)) ? KERNAL_DEVICE_SUCCESS : KERNAL_DEVICE_BAD_ARGUMENT;
}


//////////////////////////////////////////////////////////////////////////
//
// Opens unit uiUnit of the uiIndex'th board made by the manufacturer called
// the name (the strings at uiManufacturer and uiName in the running
// process's memory) in this processor's sockets.  *puiHandle is its
// handle.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalDeviceOpenCall(uint32 uiManufacturer, uint32 uiName, uint16 uiIndex, uint16 uiUnit, uint32* puiHandle)
{
	char	szManufacturer[KERNAL_DEVICE_NAME_LENGTH];
	char	szName[KERNAL_DEVICE_NAME_LENGTH];

	*puiHandle = 0;
	if (!KernalUserString(uiManufacturer, szManufacturer, KERNAL_DEVICE_NAME_LENGTH) || !KernalUserString(uiName, szName, KERNAL_DEVICE_NAME_LENGTH))
	{
		return KERNAL_DEVICE_BAD_ARGUMENT;
	}
	return KernalOpenHandle(KernalFindDriver(szManufacturer, szName, uiIndex), uiUnit, KernalCallerOwner(KernalCallerID()), puiHandle);
}


//////////////////////////////////////////////////////////////////////////
//
// A handle on pcDriver's uiUnit for uiOwner, the driver's unit opened for
// it (it can refuse).  The caller has the board's gate.  The handle is
// taken before the driver's Open, which can sleep, so nobody else is
// given it.  It has this processor's number above
// KERNAL_DEVICE_PROCESSOR_SHIFT.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalOpenUnit(CKernalDriver* pcDriver, uint16 uiUnit, uint8 uiOwner, uint32* puiHandle)
{
	SKernalHandle*	psHandle;
	uint16			uiHandle;
	uint16			uiResult;

	for (uiHandle = 0; uiHandle < KERNAL_MAX_HANDLES; uiHandle++)
	{
		if (gasKernalHandles[uiHandle].uiOwner == KERNAL_DRIVER_NO_OWNER)
		{
			break;
		}
	}
	if (uiHandle == KERNAL_MAX_HANDLES)
	{
		return KERNAL_DEVICE_NO_HANDLES;
	}

	psHandle = &gasKernalHandles[uiHandle];
	psHandle->uiOwner = uiOwner;
	psHandle->uiSlot = (uint8)pcDriver->GetSlot();
	psHandle->uiUnit = uiUnit;
	uiResult = pcDriver->Open(uiUnit, uiOwner);
	if (uiResult != KERNAL_DRIVER_SUCCESS)
	{
		psHandle->uiOwner = KERNAL_DRIVER_NO_OWNER;
		return uiResult;
	}
	*puiHandle = ((uint32)KernalProcessorNumber() << KERNAL_DEVICE_PROCESSOR_SHIFT) | (uiHandle + KERNAL_FIRST_DEVICE_HANDLE);
	return KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// KernalOpenUnit, the board's gate taken for it.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalOpenHandle(CKernalDriver* pcDriver, uint16 uiUnit, uint8 uiOwner, uint32* puiHandle)
{
	uint16	uiResult;

	*puiHandle = 0;
	if (!pcDriver)
	{
		return KERNAL_DEVICE_NOT_FOUND;
	}
	KernalTakeGates(KERNAL_GATE(pcDriver->GetSlot()));
	uiResult = KernalOpenUnit(pcDriver, uiUnit, uiOwner, puiHandle);
	KernalLeaveGates(KERNAL_GATE(pcDriver->GetSlot()));
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Frees uiOwner's handle uiHandle, on pcDriver's uiUnit, which is let go
// when it was its last on it.  The caller has the board's gate.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalCloseUnit(CKernalDriver* pcDriver, uint16 uiUnit, uint8 uiOwner, uint16 uiHandle)
{
	SKernalHandle*	psHandle;
	uint16			i;

	KernalGetHandle(uiHandle)->uiOwner = KERNAL_DRIVER_NO_OWNER;
	for (i = 0; i < KERNAL_MAX_HANDLES; i++)
	{
		psHandle = &gasKernalHandles[i];
		if ((psHandle->uiOwner == uiOwner) && (psHandle->uiSlot == pcDriver->GetSlot()) && (psHandle->uiUnit == uiUnit))
		{
			return;
		}
	}
	pcDriver->Close(uiUnit, uiOwner);
}


//////////////////////////////////////////////////////////////////////////
//
// KernalCloseUnit, the board's gate taken for it: another of the owner's
// threads can have closed the handle while it waited.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalCloseHandle(uint16 uiHandle, uint8 uiOwner)
{
	CKernalDriver*	pcDriver;
	uint32			uiGate;
	uint16			uiUnit;
	uint16			uiResult;

	pcDriver = KernalOwnedDriver(uiHandle, uiOwner, &uiUnit);
	if (!pcDriver)
	{
		return KERNAL_DEVICE_BAD_HANDLE;
	}
	uiGate = KERNAL_GATE(pcDriver->GetSlot());
	KernalTakeGates(uiGate);
	uiResult = KERNAL_DEVICE_BAD_HANDLE;
	if (KernalOwnedDriver(uiHandle, uiOwner, &uiUnit) == pcDriver)
	{
		KernalCloseUnit(pcDriver, uiUnit, uiOwner, uiHandle);
		uiResult = KERNAL_DEVICE_SUCCESS;
	}
	KernalLeaveGates(uiGate);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// uiCount units nobody has, uiOwner included, of this processor's boards
// made by szManufacturer called szName, the first board's first, opened
// for uiOwner with a handle for each in puiHandles: all of them, or none.
// Every such board's gate is held throughout, so two programs that each
// want more than half can't take some each.  KERNAL_DEVICE_IN_USE if too
// few are free, KERNAL_DEVICE_NOT_FOUND if there are too few at all.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalAllocateHandles(const char* szManufacturer, const char* szName, uint16 uiCount, uint8 uiOwner, uint16* puiHandles)
{
	CKernalDriver*	pcDriver;
	uint32			uiGates;
	uint32			uiHandle;
	uint16			uiBoard;
	uint16			uiUnit;
	uint16			uiUnits;
	uint16			uiOpened;
	uint16			uiResult;

	uiGates = 0;
	for (uiBoard = 0; (pcDriver = KernalFindDriver(szManufacturer, szName, uiBoard)) != NULL; uiBoard++)
	{
		uiGates |= KERNAL_GATE(pcDriver->GetSlot());
	}
	if (uiGates == 0)
	{
		return KERNAL_DEVICE_NOT_FOUND;
	}

	KernalTakeGates(uiGates);
	uiUnits = 0;
	uiOpened = 0;
	uiResult = KERNAL_DEVICE_SUCCESS;
	for (uiBoard = 0; (uiResult == KERNAL_DEVICE_SUCCESS) && ((pcDriver = KernalFindDriver(szManufacturer, szName, uiBoard)) != NULL); uiBoard++)
	{
		for (uiUnit = 0; (uiResult == KERNAL_DEVICE_SUCCESS) && (uiOpened < uiCount) && (uiUnit < pcDriver->NumUnits()); uiUnit++)
		{
			if (pcDriver->IsFree(uiUnit, uiOwner))
			{
				uiResult = KernalOpenUnit(pcDriver, uiUnit, uiOwner, &uiHandle);
				if (uiResult == KERNAL_DEVICE_BAD_UNIT)
				{
					//Not fitted, between others that are.
					uiResult = KERNAL_DEVICE_SUCCESS;
					continue;
				}
				if (uiResult == KERNAL_DEVICE_SUCCESS)
				{
					puiHandles[uiOpened] = (uint16)uiHandle;
					uiOpened++;
				}
			}
			uiUnits++;
		}
	}
	if ((uiResult == KERNAL_DEVICE_SUCCESS) && (uiOpened < uiCount))
	{
		uiResult = (uiUnits < uiCount) ? KERNAL_DEVICE_NOT_FOUND : KERNAL_DEVICE_IN_USE;
	}
	while ((uiResult != KERNAL_DEVICE_SUCCESS) && (uiOpened > 0))
	{
		uiOpened--;
		pcDriver = KernalOwnedDriver(puiHandles[uiOpened], uiOwner, &uiUnit);
		KernalCloseUnit(pcDriver, uiUnit, uiOwner, puiHandles[uiOpened]);
	}
	KernalLeaveGates(uiGates);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Allocates psCall's uiUnit units for the running call's process, the
// handles written to its memory at uiValue.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalDeviceAllocateCall(const SKernalDeviceCall* psCall)
{
	char	szManufacturer[KERNAL_DEVICE_NAME_LENGTH];
	char	szName[KERNAL_DEVICE_NAME_LENGTH];
	uint16	auiHandles[KERNAL_MAX_HANDLES];
	uint16	uiResult;
	uint16	i;
	uint8	uiOwner;

	if ((psCall->uiUnit == 0) || !KernalUserString(psCall->uiAddress, szManufacturer, KERNAL_DEVICE_NAME_LENGTH) || !KernalUserString(psCall->uiLength, szName, KERNAL_DEVICE_NAME_LENGTH))
	{
		return KERNAL_DEVICE_BAD_ARGUMENT;
	}
	if (psCall->uiUnit > KERNAL_MAX_HANDLES)
	{
		return KERNAL_DEVICE_NOT_FOUND;
	}
	uiOwner = KernalCallerOwner(KernalCallerID());
	uiResult = KernalAllocateHandles(szManufacturer, szName, psCall->uiUnit, uiOwner, auiHandles);
	if ((uiResult != KERNAL_DEVICE_SUCCESS) || KernalCopyToUser(psCall->uiValue, (uint8*)auiHandles, (uint32)psCall->uiUnit * sizeof(uint16)))
	{
		return uiResult;
	}
	for (i = 0; i < psCall->uiUnit; i++)
	{
		KernalCloseHandle(auiHandles[i], uiOwner);
	}
	return KERNAL_DEVICE_BAD_ARGUMENT;
}


static uint16 KernalDeviceCloseCall(uint16 uiHandle)
{
	return KernalCloseHandle(uiHandle, KernalCallerOwner(KernalCallerID()));
}


//////////////////////////////////////////////////////////////////////////
//
// A wait on the console's input for uiValue, up to uiTicks.  A process in
// the background sleeps until it has the foreground first.  Only the
// input board's gate is held while it sleeps for what is typed, so the
// console's output goes on meanwhile.  Another processor's caller's wait
// doesn't sleep, as the forwarding context would keep every other
// processor's calls waiting: it asks again (KernalForwardWait).
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalConsoleWait(uint32 uiValue, uint16 uiTicks)
{
	uint32	uiStart;
	uint32	uiWaited;
	uint32	uiGates;
	uint32	uiInputGate;
	uint16	uiResult;
	bool	bSleep;

	if (KernalIsCallerRemote())
	{
		uiTicks = 0;
	}
	uiStart = KernalTicks();
	while (!KernalIsForeground())
	{
		uiWaited = KernalTicks() - uiStart;
		if ((uiWaited >= uiTicks) || KernalIsEndAsked())
		{
			return KERNAL_DEVICE_TIMEOUT;
		}
		KernalSleepForEventOrTicks(uiTicks - uiWaited + 1);
	}

	uiGates = gcKernalConsole.Enter();
	uiResult = gcKernalConsole.Wait(uiValue, &bSleep);
	if (!bSleep)
	{
		gcKernalConsole.Leave(uiGates);
		return uiResult;
	}
	uiInputGate = gcKernalConsole.InputGate();
	gcKernalConsole.Leave(uiGates & ~uiInputGate);
	uiWaited = KernalTicks() - uiStart;
	uiResult = gcKernalConsole.WaitInput((uiWaited < uiTicks) ? (uint16)(uiTicks - uiWaited) : 0);
	KernalLeaveGates(uiInputGate);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// A read, write, control or wait on a standard handle: the console's
// (input on KERNAL_STANDARD_INPUT, output and control on
// KERNAL_STANDARD_OUTPUT).  *psCall is the process's block at uiAddress.
// A process in the background reads nothing, and what it writes, and its
// changes to the console, are dropped unless it was started to share it
// (KERNAL_PROCESS_SHARE); it can still ask the console's size.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalConsoleCall(SKernalDeviceCall* psCall, uint32 uiAddress)
{
	uint32	uiGates;
	bool	bInput;
	bool	bShown;
	uint16	uiResult;

	bInput = psCall->uiHandle == KERNAL_STANDARD_INPUT;
	bShown = KernalIsForeground() || (KernalCallerFlags() & KERNAL_PROCESS_SHARE);
	psCall->uiResult = 0;
	switch (psCall->uiCall)
	{
	case KERNAL_DEVICE_CALL_READ:
		if (!bInput)
		{
			uiResult = KERNAL_DEVICE_NOT_SUPPORTED;
		}
		else if (!KernalIsForeground())
		{
			uiResult = KERNAL_DEVICE_SUCCESS;
		}
		else
		{
			uiGates = gcKernalConsole.Enter();
			uiResult = gcKernalConsole.Read(psCall->uiAddress, psCall->uiLength, &psCall->uiResult);
			gcKernalConsole.Leave(uiGates);
		}
		break;

	case KERNAL_DEVICE_CALL_WRITE:
		if (bInput)
		{
			uiResult = KERNAL_DEVICE_NOT_SUPPORTED;
		}
		else if (!bShown)
		{
			psCall->uiResult = psCall->uiLength;
			uiResult = KERNAL_DEVICE_SUCCESS;
		}
		else
		{
			uiGates = gcKernalConsole.Enter();
			uiResult = gcKernalConsole.Write(psCall->uiAddress, psCall->uiLength, &psCall->uiResult);
			gcKernalConsole.Leave(uiGates);
		}
		break;

	case KERNAL_DEVICE_CALL_CONTROL:
		if (bInput)
		{
			uiResult = KERNAL_DEVICE_NOT_SUPPORTED;
		}
		else if (!bShown && (psCall->uiCode != KERNAL_CONSOLE_GET_COLUMNS) && (psCall->uiCode != KERNAL_CONSOLE_GET_ROWS))
		{
			uiResult = KERNAL_DEVICE_SUCCESS;
		}
		else
		{
			uiGates = gcKernalConsole.Enter();
			uiResult = gcKernalConsole.Control(psCall->uiCode, psCall->uiValue, &psCall->uiResult);
			gcKernalConsole.Leave(uiGates);
		}
		break;

	case KERNAL_DEVICE_CALL_WAIT:
		return bInput ? KernalConsoleWait(psCall->uiValue, psCall->uiCode) : KERNAL_DEVICE_NOT_SUPPORTED;

	default:
		return KERNAL_DEVICE_BAD_HANDLE;
	}
	KernalCopyToUser(uiAddress + KERNAL_DEVICE_CALL_RESULT, (uint8*)&psCall->uiResult, sizeof(uint32));
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The running device call, a wait of up to uiTicks on processor uiTo's
// board or MPU0's console (C12).  A wait that sleeps there holds its
// forwarding context and this processor's one forwarded call, so nothing
// else here could call it.  The console's and an ungated one
// (CKernalDriver::IsWaitUngated) are answered at once instead, so the
// process asks again every uiPollTicks until what it waits for has
// happened or the time is up.  The other boards' do sleep there: what
// they wait for can begin with the call (the Sound Board's, the Video
// Board's), and their time is up by the answer.  The forwarding context
// (MPU2's wait on MPU1's board, through MPU0) asks once, as the process
// asks again.  The call's registers are kept here, as once the process
// has slept the running call's may be another's.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalForwardWait(uint16 uiTo, uint16 uiTicks, uint16 uiPollTicks)
{
	SKernalCall	sRegisters;
	uint32		uiStart;
	uint32		uiWaited;
	uint16		uiResult;

	if (uiTo >= KERNAL_MAX_PROCESSORS)
	{
		return KERNAL_DEVICE_NOT_FOUND;
	}
	uiStart = KernalTicks();
	for (;;)
	{
		sRegisters.uiA = gsKernalCall.uiA;
		sRegisters.uiX = gsKernalCall.uiX;
		sRegisters.uiY = gsKernalCall.uiY;
		uiResult = KernalForwardCallAgain((uint8)uiTo, KERNAL_CALL_DEVICE, &sRegisters, (uint32)uiTicks + KERNAL_FORWARD_TICKS) ? sRegisters.uiA : KERNAL_DEVICE_NOT_FOUND;
		uiWaited = KernalTicks() - uiStart;
		if ((uiResult != KERNAL_DEVICE_TIMEOUT) || (uiWaited >= uiTicks) || KernalIsCallerRemote())
		{
			return uiResult;
		}
		if (!KernalSleepTicks(((uiTicks - uiWaited) < uiPollTicks) ? (uiTicks - uiWaited) : uiPollTicks))
		{
			return KERNAL_DEVICE_TIMEOUT;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A wait on pcDriver's uiUnit, up to uiTicks: in the board's gate, unless
// the driver's doesn't need it.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalWaitForUnit(CKernalDriver* pcDriver, uint16 uiUnit, uint32 uiValue, uint16 uiTicks)
{
	uint32	uiGate;
	uint16	uiResult;

	if (pcDriver->IsWaitUngated())
	{
		return pcDriver->Wait(uiUnit, uiValue, uiTicks);
	}
	uiGate = KERNAL_GATE(pcDriver->GetSlot());
	KernalTakeGates(uiGate);
	uiResult = pcDriver->Wait(uiUnit, uiValue, uiTicks);
	KernalLeaveGates(uiGate);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The device call whose block is at uiAddress in the running process's
// memory.  On Mainboard Full (C5) a board on another processor is opened
// with its number above KERNAL_DEVICE_PROCESSOR_SHIFT in the index, and
// its handle has it too: that processor runs the call, and one that has
// stopped answering gives an error (C7).  A wait that is answered at once
// is asked again until it is over (KernalForwardWait).
// MPU0 has the one list of the boards.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE uint16 KernalCallDevice(uint32 uiAddress)
{
	SKernalDeviceCall	sCall;
	CKernalDriver*		pcDriver;
	uint32				uiGate;
	uint16				uiUnit;
	uint16				uiResult;
	uint16				uiProcessor;

	if (!KernalCopyFromUser((uint8*)&sCall, uiAddress, sizeof(SKernalDeviceCall)))
	{
		return KERNAL_DEVICE_BAD_ARGUMENT;
	}

	uiProcessor = sCall.uiHandle >> KERNAL_DEVICE_PROCESSOR_SHIFT;
	if (sCall.uiCall == KERNAL_DEVICE_CALL_INFO)
	{
		uiProcessor = 0;
	}
	else if ((sCall.uiCall != KERNAL_DEVICE_CALL_OPEN) && (sCall.uiCall != KERNAL_DEVICE_CALL_ALLOCATE) && (sCall.uiHandle < KERNAL_FIRST_DEVICE_HANDLE))
	{
		//The standard handles are the console's, which is MPU0's (C12).
		uiProcessor = 0;
	}
	if (uiProcessor != KernalProcessorNumber())
	{
		if (sCall.uiCall == KERNAL_DEVICE_CALL_WAIT)
		{
			return KernalForwardWait(uiProcessor, sCall.uiCode, (sCall.uiHandle == KERNAL_STANDARD_INPUT) ? KERNAL_CONSOLE_POLL_TICKS : KERNAL_FORWARD_WAIT_TICKS);
		}
		return KernalForwardDevice(uiProcessor);
	}

	switch (sCall.uiCall)
	{
	case KERNAL_DEVICE_CALL_INFO:
		return KernalDeviceInfoCall(sCall.uiHandle, sCall.uiAddress);

	case KERNAL_DEVICE_CALL_OPEN:
		uiResult = KernalDeviceOpenCall(sCall.uiAddress, sCall.uiLength, sCall.uiHandle & KERNAL_DEVICE_SOCKET_MASK, sCall.uiUnit, &sCall.uiResult);
		KernalCopyToUser(uiAddress + KERNAL_DEVICE_CALL_RESULT, (uint8*)&sCall.uiResult, sizeof(uint32));
		return uiResult;

	case KERNAL_DEVICE_CALL_ALLOCATE:
		return KernalDeviceAllocateCall(&sCall);

	case KERNAL_DEVICE_CALL_CLOSE:
		return KernalDeviceCloseCall(sCall.uiHandle);
	}

	if ((sCall.uiHandle == KERNAL_STANDARD_INPUT) || (sCall.uiHandle == KERNAL_STANDARD_OUTPUT))
	{
		return KernalConsoleCall(&sCall, uiAddress);
	}

	pcDriver = KernalHandleDriver(sCall.uiHandle, &uiUnit);
	if (!pcDriver)
	{
		return KERNAL_DEVICE_BAD_HANDLE;
	}

	//A pending IRQ is let in before the driver is: the call runs with I set, and a call and a copy job of a satellite's
	//board together were longer than a UART's FIFO waits.  No driver is in a call here.
	KernalTakeInterrupts();

	if (sCall.uiCall == KERNAL_DEVICE_CALL_WAIT)
	{
		//Another processor's process asks again (KernalForwardWait).
		return KernalWaitForUnit(pcDriver, uiUnit, sCall.uiValue, (pcDriver->IsWaitUngated() && KernalIsCallerRemote()) ? 0 : sCall.uiCode);
	}

	//One process at a time in a board's driver (KernalScheduler.h): a call that sleeps in it keeps the others out.
	uiGate = KERNAL_GATE(pcDriver->GetSlot());
	sCall.uiResult = 0;
	KernalTakeGates(uiGate);
	switch (sCall.uiCall)
	{
	case KERNAL_DEVICE_CALL_READ:
		uiResult = pcDriver->Read(uiUnit, sCall.uiValue, sCall.uiAddress, sCall.uiLength, &sCall.uiResult);
		break;

	case KERNAL_DEVICE_CALL_WRITE:
		uiResult = pcDriver->Write(uiUnit, sCall.uiValue, sCall.uiAddress, sCall.uiLength, &sCall.uiResult);
		break;

	case KERNAL_DEVICE_CALL_CONTROL:
		uiResult = pcDriver->Control(uiUnit, sCall.uiCode, sCall.uiValue, &sCall.uiResult);
		break;

	default:
		KernalLeaveGates(uiGate);
		return KERNAL_DEVICE_BAD_ARGUMENT;
	}
	KernalLeaveGates(uiGate);
	KernalCopyToUser(uiAddress + KERNAL_DEVICE_CALL_RESULT, (uint8*)&sCall.uiResult, sizeof(uint32));
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// This processor's process uiProcess has ended: its handles are freed
// (KernalCloseDrivers lets its units go).
//
//////////////////////////////////////////////////////////////////////////
void KernalCloseHandles(uint8 uiProcess)
{
	uint16	i;

	for (i = 0; i < KERNAL_MAX_HANDLES; i++)
	{
		if (gasKernalHandles[i].uiOwner == uiProcess)
		{
			gasKernalHandles[i].uiOwner = KERNAL_DRIVER_NO_OWNER;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Another processor's process (uiCaller, KernalCallerID) has ended: its
// handles here are closed and its units let go (C6).
//
//////////////////////////////////////////////////////////////////////////
void KernalCloseCallerHandles(uint16 uiCaller)
{
	uint16	i;
	uint8	uiOwner;

	uiOwner = KernalCallerOwner(uiCaller);
	for (i = 0; i < KERNAL_MAX_HANDLES; i++)
	{
		if (gasKernalHandles[i].uiOwner == uiOwner)
		{
			KernalCloseHandle((uint16)(((uint16)KernalProcessorNumber() << KERNAL_DEVICE_PROCESSOR_SHIFT) | (i + KERNAL_FIRST_DEVICE_HANDLE)), uiOwner);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// uiCount coprocessors nobody has allocated for the kernal or a driver,
// all or none (KernalAllocateHandles).
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalCoprocessorAllocate(uint16 uiCount, uint16* puiHandles)
{
	return KernalAllocateHandles(COPROCESSOR_BOARD_MANUFACTURER, COPROCESSOR_BOARD_NAME, uiCount, KERNAL_DRIVER_KERNAL_OWNER, puiHandles);
}


//////////////////////////////////////////////////////////////////////////
//
// Coprocessor uiUnit of the uiBoard'th Coprocessor Board opened for the
// kernal or a driver (KERNAL_DRIVER_KERNAL_OWNER): its handle in
// *puiHandle.  KERNAL_DEVICE_IN_USE if a program has it.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalCoprocessorOpen(uint16 uiBoard, uint16 uiUnit, uint16* puiHandle)
{
	uint32	uiHandle;
	uint16	uiResult;

	uiResult = KernalOpenHandle(KernalFindDriver(COPROCESSOR_BOARD_MANUFACTURER, COPROCESSOR_BOARD_NAME, uiBoard), uiUnit, KERNAL_DRIVER_KERNAL_OWNER, &uiHandle);
	*puiHandle = (uint16)uiHandle;
	return uiResult;
}


uint16 KernalCoprocessorControl(uint16 uiHandle, uint16 uiCode, uint32 uiValue, uint32* puiResult)
{
	CKernalDriver*	pcDriver;
	uint16			uiUnit;
	uint32			uiResult;
	uint16			uiReturn;

	pcDriver = KernalOwnedDriver(uiHandle, KERNAL_DRIVER_KERNAL_OWNER, &uiUnit);
	if (!pcDriver)
	{
		return KERNAL_DEVICE_BAD_HANDLE;
	}
	uiResult = 0;
	KernalTakeGates(KERNAL_GATE(pcDriver->GetSlot()));
	uiReturn = pcDriver->Control(uiUnit, uiCode, uiValue, puiResult ? puiResult : &uiResult);
	KernalLeaveGates(KERNAL_GATE(pcDriver->GetSlot()));
	return uiReturn;
}


uint16 KernalCoprocessorWait(uint16 uiHandle, uint16 uiTicks)
{
	CKernalDriver*	pcDriver;
	uint16			uiUnit;

	pcDriver = KernalOwnedDriver(uiHandle, KERNAL_DRIVER_KERNAL_OWNER, &uiUnit);
	if (!pcDriver)
	{
		return KERNAL_DEVICE_BAD_HANDLE;
	}
	return KernalWaitForUnit(pcDriver, uiUnit, 0, uiTicks);
}


uint16 KernalCoprocessorClose(uint16 uiHandle)
{
	return KernalCloseHandle(uiHandle, KERNAL_DRIVER_KERNAL_OWNER);
}

