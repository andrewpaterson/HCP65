#include <string.h>
#include "UserLib/HCP65User.h"
#include "UserLib/HCP65CoprocessorBoard.h"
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


//A handle: unit uiUnit of the board in uiSlot, open by uiProcess (0 when the handle is free), the driver's owner: the
//process, or the page another processor's calls run as.  uiCaller is whose it is (KernalCallerID, C6).
struct SKernalHandle
{
	uint8	uiProcess;
	uint8	uiSlot;
	uint16	uiUnit;
	uint16	uiCaller;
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
static_assert(KERNAL_DRIVER_BAD_HANDLE == KERNAL_DEVICE_BAD_HANDLE, "KERNAL_DRIVER_BAD_HANDLE");


KERNAL_NO_INLINE static uint16 KernalOpenHandle(CKernalDriver* pcDriver, uint16 uiUnit, uint8 uiOwner, uint16 uiCaller, uint32* puiHandle);
KERNAL_NO_INLINE static uint16 KernalCloseHandle(uint16 uiHandle, uint16 uiCaller);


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
// The driver and unit of uiHandle if uiCaller (KernalCallerID, or
// KernalKernalCaller) has it open, NULL if not.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static CKernalDriver* KernalOwnedDriver(uint16 uiHandle, uint16 uiCaller, uint16* puiUnit)
{
	SKernalHandle*	psHandle;

	psHandle = KernalGetHandle(uiHandle);
	if (!psHandle)
	{
		return NULL;
	}
	if ((psHandle->uiProcess == 0) || (psHandle->uiCaller != uiCaller))
	{
		return NULL;
	}
	*puiUnit = psHandle->uiUnit;
	return KernalGetDriver(psHandle->uiSlot);
}


static CKernalDriver* KernalHandleDriver(uint16 uiHandle, uint16* puiUnit)
{
	return KernalOwnedDriver(uiHandle, KernalCallerID(), puiUnit);
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's or a driver's handles' caller (KERNAL_DRIVER_KERNAL_OWNER).
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalKernalCaller(void)
{
	return (uint16)(((uint16)KernalProcessorNumber() << KERNAL_DEVICE_PROCESSOR_SHIFT) | KERNAL_DRIVER_KERNAL_OWNER);
}


//////////////////////////////////////////////////////////////////////////
//
// The running device call, run by processor uiTo (C5), up to uiTicks: its
// result, KERNAL_DEVICE_NOT_FOUND if it wasn't run (no such processor, or
// it didn't answer).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalForwardDevice(uint16 uiTo, uint32 uiTicks)
{
	if ((uiTo >= KERNAL_MAX_PROCESSORS) || !KernalForwardRunningCall((uint8)uiTo, uiTicks))
	{
		return KERNAL_DEVICE_NOT_FOUND;
	}
	return gsKernalCall.uiA;
}


//////////////////////////////////////////////////////////////////////////
//
// The uiIndex'th board in the device sockets, written to the running
// process's memory at uiAddress.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalDeviceInfoCall(uint16 uiIndex, uint32 uiAddress)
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
		strcpy(sInfo.szName, psROM->szName);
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
	strcpy(sInfo.szName, psBoard->szName);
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
	return KernalOpenHandle(KernalFindDriver(szManufacturer, szName, uiIndex), uiUnit, KernalCurrentProcess(), KernalCallerID(), puiHandle);
}


//////////////////////////////////////////////////////////////////////////
//
// A handle on pcDriver's uiUnit for uiCaller, the driver's unit opened for
// uiOwner (it can refuse).  The handle has this processor's number above
// KERNAL_DEVICE_PROCESSOR_SHIFT.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalOpenHandle(CKernalDriver* pcDriver, uint16 uiUnit, uint8 uiOwner, uint16 uiCaller, uint32* puiHandle)
{
	SKernalHandle*	psHandle;
	uint16			uiHandle;
	uint16			uiResult;

	*puiHandle = 0;
	if (!pcDriver)
	{
		return KERNAL_DEVICE_NOT_FOUND;
	}
	for (uiHandle = 0; uiHandle < KERNAL_MAX_HANDLES; uiHandle++)
	{
		if (gasKernalHandles[uiHandle].uiProcess == 0)
		{
			break;
		}
	}
	if (uiHandle == KERNAL_MAX_HANDLES)
	{
		return KERNAL_DEVICE_NO_HANDLES;
	}

	KernalTakeGates(KERNAL_GATE(pcDriver->GetSlot()));
	uiResult = pcDriver->Open(uiUnit, uiOwner);
	KernalLeaveGates(KERNAL_GATE(pcDriver->GetSlot()));
	if (uiResult != KERNAL_DRIVER_SUCCESS)
	{
		return uiResult;
	}
	psHandle = &gasKernalHandles[uiHandle];
	psHandle->uiProcess = uiOwner;
	psHandle->uiSlot = (uint8)pcDriver->GetSlot();
	psHandle->uiUnit = uiUnit;
	psHandle->uiCaller = uiCaller;
	*puiHandle = ((uint32)KernalProcessorNumber() << KERNAL_DEVICE_PROCESSOR_SHIFT) | (uiHandle + KERNAL_FIRST_DEVICE_HANDLE);
	return KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Frees uiCaller's handle; its unit is let go when it was the driver
// owner's last handle on it.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalCloseHandle(uint16 uiHandle, uint16 uiCaller)
{
	CKernalDriver*	pcDriver;
	uint16			uiUnit;
	SKernalHandle*	psHandle;
	uint8			uiProcess;
	uint8			uiSlot;
	uint16			i;

	pcDriver = KernalOwnedDriver(uiHandle, uiCaller, &uiUnit);
	if (!pcDriver)
	{
		return KERNAL_DEVICE_BAD_HANDLE;
	}
	psHandle = KernalGetHandle(uiHandle);
	uiProcess = psHandle->uiProcess;
	uiSlot = psHandle->uiSlot;
	psHandle->uiProcess = 0;
	for (i = 0; i < KERNAL_MAX_HANDLES; i++)
	{
		psHandle = &gasKernalHandles[i];
		if ((psHandle->uiProcess == uiProcess) && (psHandle->uiSlot == uiSlot) && (psHandle->uiUnit == uiUnit))
		{
			return KERNAL_DEVICE_SUCCESS;
		}
	}
	KernalTakeGates(KERNAL_GATE(uiSlot));
	pcDriver->Close(uiUnit, uiProcess);
	KernalLeaveGates(KERNAL_GATE(uiSlot));
	return KERNAL_DEVICE_SUCCESS;
}


static uint16 KernalDeviceCloseCall(uint16 uiHandle)
{
	return KernalCloseHandle(uiHandle, KernalCallerID());
}


//////////////////////////////////////////////////////////////////////////
//
// A wait on the console's input for uiValue, up to uiTicks.  A process in
// the background sleeps until it has the foreground first.  Only the
// input board's gate is held while it sleeps for what is typed, so the
// console's output goes on meanwhile.  Another processor's caller's wait
// doesn't sleep, as the forwarding context would keep every other
// processor's calls waiting: it asks again (KernalForwardConsoleWait).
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

	if (KernalCallerID() >> KERNAL_DEVICE_PROCESSOR_SHIFT)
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
// A satellite (C12): a wait on the console's input, up to uiTicks: MPU0
// answers at once (KernalConsoleWait), so the process asks again every
// KERNAL_CONSOLE_POLL_TICKS until it has the input or the time is up.
// The call's registers are kept here, as once the process has slept
// the running call's may be another's.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalForwardConsoleWait(uint16 uiTicks)
{
	SKernalCall	sRegisters;
	uint32		uiStart;
	uint32		uiWaited;
	uint16		uiResult;

	uiStart = KernalTicks();
	for (;;)
	{
		sRegisters.uiA = gsKernalCall.uiA;
		sRegisters.uiX = gsKernalCall.uiX;
		sRegisters.uiY = gsKernalCall.uiY;
		uiResult = KernalForwardCallAgain(0, KERNAL_CALL_DEVICE, &sRegisters, KERNAL_FORWARD_TICKS) ? sRegisters.uiA : KERNAL_DEVICE_NOT_FOUND;
		uiWaited = KernalTicks() - uiStart;
		if ((uiResult != KERNAL_DEVICE_TIMEOUT) || (uiWaited >= uiTicks))
		{
			return uiResult;
		}
		if (!KernalSleepTicks(((uiTicks - uiWaited) < KERNAL_CONSOLE_POLL_TICKS) ? (uiTicks - uiWaited) : KERNAL_CONSOLE_POLL_TICKS))
		{
			return KERNAL_DEVICE_TIMEOUT;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The device call whose block is at uiAddress in the running process's
// memory.  On Mainboard Full (C5) a board on another processor is opened
// with its number above KERNAL_DEVICE_PROCESSOR_SHIFT in the index, and
// its handle has it too: that processor runs the call, a wait up to its
// ticks and KERNAL_FORWARD_TICKS more, so a processor that has stopped
// answering gives an error (C7).  MPU0 has the one list of the boards.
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
	else if ((sCall.uiCall != KERNAL_DEVICE_CALL_OPEN) && (sCall.uiHandle < KERNAL_FIRST_DEVICE_HANDLE))
	{
		//The standard handles are the console's, which is MPU0's (C12).
		uiProcessor = 0;
		if ((sCall.uiCall == KERNAL_DEVICE_CALL_WAIT) && (sCall.uiHandle == KERNAL_STANDARD_INPUT) && (KernalProcessorNumber() != 0))
		{
			return KernalForwardConsoleWait(sCall.uiCode);
		}
	}
	if (uiProcessor != KernalProcessorNumber())
	{
		return KernalForwardDevice(uiProcessor, (sCall.uiCall == KERNAL_DEVICE_CALL_WAIT) ? (uint32)sCall.uiCode + KERNAL_FORWARD_TICKS : KERNAL_FORWARD_TICKS);
	}

	switch (sCall.uiCall)
	{
	case KERNAL_DEVICE_CALL_INFO:
		return KernalDeviceInfoCall(sCall.uiHandle, sCall.uiAddress);

	case KERNAL_DEVICE_CALL_OPEN:
		uiResult = KernalDeviceOpenCall(sCall.uiAddress, sCall.uiLength, sCall.uiHandle & KERNAL_DEVICE_SOCKET_MASK, sCall.uiUnit, &sCall.uiResult);
		KernalCopyToUser(uiAddress + KERNAL_DEVICE_CALL_RESULT, (uint8*)&sCall.uiResult, sizeof(uint32));
		return uiResult;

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

	case KERNAL_DEVICE_CALL_WAIT:
		uiResult = pcDriver->Wait(uiUnit, sCall.uiValue, sCall.uiCode);
		KernalLeaveGates(uiGate);
		return uiResult;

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
	uint16	uiCaller;
	uint16	i;

	uiCaller = (uint16)(((uint16)KernalProcessorNumber() << KERNAL_DEVICE_PROCESSOR_SHIFT) | uiProcess);
	for (i = 0; i < KERNAL_MAX_HANDLES; i++)
	{
		if (gasKernalHandles[i].uiCaller == uiCaller)
		{
			gasKernalHandles[i].uiProcess = 0;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Another processor's process (uiCaller, KernalCallerID) has ended: its
// handles here are closed, each unit let go once no other process of
// that processor has it open (C6).
//
//////////////////////////////////////////////////////////////////////////
void KernalCloseCallerHandles(uint16 uiCaller)
{
	uint16	i;

	for (i = 0; i < KERNAL_MAX_HANDLES; i++)
	{
		if ((gasKernalHandles[i].uiProcess != 0) && (gasKernalHandles[i].uiCaller == uiCaller))
		{
			KernalCloseHandle((uint16)(((uint16)KernalProcessorNumber() << KERNAL_DEVICE_PROCESSOR_SHIFT) | (i + KERNAL_FIRST_DEVICE_HANDLE)), uiCaller);
		}
	}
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

	uiResult = KernalOpenHandle(KernalFindDriver(COPROCESSOR_BOARD_MANUFACTURER, COPROCESSOR_BOARD_NAME, uiBoard), uiUnit, KERNAL_DRIVER_KERNAL_OWNER, KernalKernalCaller(), &uiHandle);
	*puiHandle = (uint16)uiHandle;
	return uiResult;
}


uint16 KernalCoprocessorControl(uint16 uiHandle, uint16 uiCode, uint32 uiValue, uint32* puiResult)
{
	CKernalDriver*	pcDriver;
	uint16			uiUnit;
	uint32			uiResult;
	uint16			uiReturn;

	pcDriver = KernalOwnedDriver(uiHandle, KernalKernalCaller(), &uiUnit);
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
	uint16			uiResult;

	pcDriver = KernalOwnedDriver(uiHandle, KernalKernalCaller(), &uiUnit);
	if (!pcDriver)
	{
		return KERNAL_DEVICE_BAD_HANDLE;
	}
	KernalTakeGates(KERNAL_GATE(pcDriver->GetSlot()));
	uiResult = pcDriver->Wait(uiUnit, 0, uiTicks);
	KernalLeaveGates(KERNAL_GATE(pcDriver->GetSlot()));
	return uiResult;
}


uint16 KernalCoprocessorClose(uint16 uiHandle)
{
	return KernalCloseHandle(uiHandle, KernalKernalCaller());
}

