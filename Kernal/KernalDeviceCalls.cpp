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


//A handle: unit uiUnit of the board in uiSlot, open by uiProcess (0 when the handle is free).
struct SKernalHandle
{
	uint8	uiProcess;
	uint8	uiSlot;
	uint16	uiUnit;
};


static SKernalHandle	gasKernalHandles[KERNAL_MAX_HANDLES];


static uint16 KernalOpenHandle(CKernalDriver* pcDriver, uint16 uiUnit, uint8 uiOwner, uint32* puiHandle);


//////////////////////////////////////////////////////////////////////////
//
// The handle table's entry for uiHandle (KERNAL_FIRST_DEVICE_HANDLE on),
// NULL if it isn't one.
//
//////////////////////////////////////////////////////////////////////////
static SKernalHandle* KernalGetHandle(uint16 uiHandle)
{
	if ((uiHandle < KERNAL_FIRST_DEVICE_HANDLE) || (uiHandle >= KERNAL_FIRST_DEVICE_HANDLE + KERNAL_MAX_HANDLES))
	{
		return NULL;
	}
	return &gasKernalHandles[uiHandle - KERNAL_FIRST_DEVICE_HANDLE];
}


//////////////////////////////////////////////////////////////////////////
//
// The driver and unit of uiHandle if uiOwner (the running process, or
// KERNAL_DRIVER_KERNAL_OWNER) has it open, NULL if not.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static CKernalDriver* KernalOwnedDriver(uint16 uiHandle, uint8 uiOwner, uint16* puiUnit)
{
	SKernalHandle*	psHandle;

	psHandle = KernalGetHandle(uiHandle);
	if (!psHandle)
	{
		return NULL;
	}
	if ((psHandle->uiProcess == 0) || (psHandle->uiProcess != uiOwner))
	{
		return NULL;
	}
	*puiUnit = psHandle->uiUnit;
	return KernalGetDriver(psHandle->uiSlot);
}


static CKernalDriver* KernalHandleDriver(uint16 uiHandle, uint16* puiUnit)
{
	return KernalOwnedDriver(uiHandle, KernalCurrentProcess(), puiUnit);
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
// process's memory).  *puiHandle is its handle.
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
	return KernalOpenHandle(KernalFindDriver(szManufacturer, szName, uiIndex), uiUnit, KernalCurrentProcess(), puiHandle);
}


//////////////////////////////////////////////////////////////////////////
//
// A handle on pcDriver's uiUnit for uiOwner, the driver's unit opened
// (it can refuse).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalOpenHandle(CKernalDriver* pcDriver, uint16 uiUnit, uint8 uiOwner, uint32* puiHandle)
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
	*puiHandle = (uint32)uiHandle + KERNAL_FIRST_DEVICE_HANDLE;
	return KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Frees the handle; its unit is let go when it was the process's last
// handle on it.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static uint16 KernalCloseHandle(uint16 uiHandle, uint8 uiOwner)
{
	CKernalDriver*	pcDriver;
	uint16			uiUnit;
	SKernalHandle*	psHandle;
	uint8			uiProcess;
	uint8			uiSlot;
	uint16			i;

	pcDriver = KernalOwnedDriver(uiHandle, uiOwner, &uiUnit);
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
	return KernalCloseHandle(uiHandle, KernalCurrentProcess());
}


//////////////////////////////////////////////////////////////////////////
//
// A wait on the console's input for uiValue, up to uiTicks.  A process in
// the background sleeps until it has the foreground first.  Only the
// input board's gate is held while it sleeps for what is typed, so the
// console's output goes on meanwhile.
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

	uiStart = KernalTicks();
	while (!KernalIsForeground())
	{
		uiWaited = KernalTicks() - uiStart;
		if ((uiWaited > uiTicks) || KernalIsEndAsked())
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
	bShown = KernalIsForeground() || (KernalProcessFlags(KernalCurrentProcess()) & KERNAL_PROCESS_SHARE);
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
// The device call whose block is at uiAddress in the running process's
// memory.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE uint16 KernalCallDevice(uint32 uiAddress)
{
	SKernalDeviceCall	sCall;
	CKernalDriver*		pcDriver;
	uint32				uiGate;
	uint16				uiUnit;
	uint16				uiResult;

	if (!KernalCopyFromUser((uint8*)&sCall, uiAddress, sizeof(SKernalDeviceCall)))
	{
		return KERNAL_DEVICE_BAD_ARGUMENT;
	}

	switch (sCall.uiCall)
	{
	case KERNAL_DEVICE_CALL_INFO:
		return KernalDeviceInfoCall(sCall.uiHandle, sCall.uiAddress);

	case KERNAL_DEVICE_CALL_OPEN:
		uiResult = KernalDeviceOpenCall(sCall.uiAddress, sCall.uiLength, sCall.uiHandle, sCall.uiUnit, &sCall.uiResult);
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
//
//////////////////////////////////////////////////////////////////////////
void KernalCloseHandles(uint8 uiProcess)
{
	uint16	i;

	for (i = 0; i < KERNAL_MAX_HANDLES; i++)
	{
		if (gasKernalHandles[i].uiProcess == uiProcess)
		{
			gasKernalHandles[i].uiProcess = 0;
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
	uint16			uiResult;

	pcDriver = KernalOwnedDriver(uiHandle, KERNAL_DRIVER_KERNAL_OWNER, &uiUnit);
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
	return KernalCloseHandle(uiHandle, KERNAL_DRIVER_KERNAL_OWNER);
}

