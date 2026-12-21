#include <stddef.h>
#include "HCP65User.h"
#include "HCP65CoprocessorBoard.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CCoprocessor::Init(void)
{
	muiHandle = 0;
	muiJob = 0;
	muiError = 0;
	mbOpen = false;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CCoprocessor::Kill(void)
{
	Close();
}


//////////////////////////////////////////////////////////////////////////
//
// uiCount coprocessors nobody has, on any of the Coprocessor Boards, each
// held in reset, for the uiCount at pacCoprocessors, none of which may
// have one: all of them or none.
//
//////////////////////////////////////////////////////////////////////////
uint16 CCoprocessor::Allocate(CCoprocessor* pacCoprocessors, uint16 uiCount)
{
	uint16	auiHandles[COPROCESSOR_BOARD_MAX_BOARDS * COPROCESSOR_BOARD_UNITS];
	uint16	uiResult;
	uint16	i;

	if (uiCount > COPROCESSOR_BOARD_MAX_BOARDS * COPROCESSOR_BOARD_UNITS)
	{
		return KERNAL_DEVICE_NOT_FOUND;
	}
	for (i = 0; i < uiCount; i++)
	{
		if (pacCoprocessors[i].mbOpen)
		{
			return KERNAL_DEVICE_IN_USE;
		}
	}
	uiResult = KernalDeviceAllocate(COPROCESSOR_BOARD_MANUFACTURER, COPROCESSOR_BOARD_NAME, 0, uiCount, auiHandles);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	for (i = 0; i < uiCount; i++)
	{
		pacCoprocessors[i].muiHandle = auiHandles[i];
		pacCoprocessors[i].mbOpen = true;
	}
	return KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Coprocessor uiCoprocessor of the uiBoard'th Coprocessor Board, held in
// reset.
//
//////////////////////////////////////////////////////////////////////////
uint16 CCoprocessor::Open(uint16 uiBoard, uint16 uiCoprocessor)
{
	uint16	uiResult;

	if (mbOpen)
	{
		return KERNAL_DEVICE_IN_USE;
	}
	uiResult = KernalDeviceOpen(COPROCESSOR_BOARD_MANUFACTURER, COPROCESSOR_BOARD_NAME, uiBoard, uiCoprocessor, &muiHandle);
	mbOpen = uiResult == KERNAL_DEVICE_SUCCESS;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The driver resets it.
//
//////////////////////////////////////////////////////////////////////////
uint16 CCoprocessor::Close(void)
{
	if (!mbOpen)
	{
		return KERNAL_DEVICE_SUCCESS;
	}
	mbOpen = false;
	muiJob = 0;
	return KernalDeviceClose(muiHandle);
}


//////////////////////////////////////////////////////////////////////////
//
// The .cop at szPath loaded (the driver resets it and the kernal reads
// it, COPROCESSOR_BOARD_LOAD), run until it says it is ready (start up
// over, at most uiTicks), stopped, and its job block checked: uiID,
// uiVersion and uiSize, as the header the host and the program share
// says.
//
//////////////////////////////////////////////////////////////////////////
uint16 CCoprocessor::Load(const char* szPath, uint32 uiID, uint16 uiVersion, uint32 uiSize, uint16 uiTicks)
{
	SCoprocessorHeader	sHeader;
	SCoprocJobHeader	sJob;
	uint16				uiResult;

	muiJob = 0;
	uiResult = KernalDeviceControl(muiHandle, COPROCESSOR_BOARD_LOAD, (uint32)szPath, &muiJob);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	uiResult = Run();
	if (uiResult == KERNAL_DEVICE_SUCCESS)
	{
		uiResult = Wait(uiTicks);
	}
	Stop();
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	uiResult = Header(&sHeader);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	if (sHeader.uiState != COPROCESSOR_PROGRAM_STARTED)
	{
		return COPROCESSOR_NOT_STARTED;
	}
	uiResult = Read(muiJob, &sJob, sizeof(SCoprocJobHeader));
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	if ((muiJob == 0) || (sJob.uiID != uiID) || (sJob.uiVersion != uiVersion) || (sJob.uiSize != uiSize))
	{
		return COPROCESSOR_WRONG_PROGRAM;
	}
	return KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Its memory at a coprocessor address, which it must be stopped for.
//
//////////////////////////////////////////////////////////////////////////
uint16 CCoprocessor::Write(uint32 uiAddress, const void* pvSource, uint32 uiLength)
{
	uint32	uiDone;

	return KernalDeviceWrite(muiHandle, uiAddress, pvSource, uiLength, &uiDone);
}


uint16 CCoprocessor::Read(uint32 uiAddress, void* pvDest, uint32 uiLength)
{
	uint32	uiDone;

	return KernalDeviceRead(muiHandle, uiAddress, pvDest, uiLength, &uiDone);
}


//////////////////////////////////////////////////////////////////////////
//
// Its job block at an offset (offsetof the shared struct's member).
//
//////////////////////////////////////////////////////////////////////////
uint16 CCoprocessor::WriteJob(uint32 uiOffset, const void* pvSource, uint32 uiLength)
{
	return Write(muiJob + uiOffset, pvSource, uiLength);
}


uint16 CCoprocessor::ReadJob(uint32 uiOffset, void* pvDest, uint32 uiLength)
{
	return Read(muiJob + uiOffset, pvDest, uiLength);
}


//////////////////////////////////////////////////////////////////////////
//
// A job, its inputs written: the command, no error and status busy, then
// it runs.
//
//////////////////////////////////////////////////////////////////////////
uint16 CCoprocessor::Start(uint16 uiCommand)
{
	uint16	auiJob[3];
	uint16	uiResult;

	auiJob[0] = uiCommand;
	auiJob[1] = COPROCESSOR_JOB_BUSY;
	auiJob[2] = 0;
	muiError = 0;
	uiResult = WriteJob(offsetof(SCoprocJobHeader, uiCommand), auiJob, sizeof(auiJob));
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	return Run();
}


//////////////////////////////////////////////////////////////////////////
//
// Waits at most uiTicks for the job, stops it and reads its status:
// KERNAL_DEVICE_SUCCESS if done, COPROCESSOR_JOB_FAILED_RESULT if it
// failed (GetError), KERNAL_DEVICE_TIMEOUT if it didn't finish (it is
// stopped, and can be Run to go on).
//
//////////////////////////////////////////////////////////////////////////
uint16 CCoprocessor::Finish(uint16 uiTicks)
{
	uint16	auiStatus[2];
	uint16	uiResult;

	uiResult = Wait(uiTicks);
	Stop();
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	uiResult = ReadJob(offsetof(SCoprocJobHeader, uiStatus), auiStatus, sizeof(auiStatus));
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	muiError = auiStatus[1];
	if (auiStatus[0] == COPROCESSOR_JOB_DONE)
	{
		return KERNAL_DEVICE_SUCCESS;
	}
	return (auiStatus[0] == COPROCESSOR_JOB_FAILED) ? COPROCESSOR_JOB_FAILED_RESULT : KERNAL_DEVICE_TIMEOUT;
}


//////////////////////////////////////////////////////////////////////////
//
// The driver's controls.
//
//////////////////////////////////////////////////////////////////////////
uint16 CCoprocessor::Run(void)
{
	return KernalDeviceControl(muiHandle, COPROCESSOR_BOARD_RUN, 0, NULL);
}


uint16 CCoprocessor::Stop(void)
{
	return KernalDeviceControl(muiHandle, COPROCESSOR_BOARD_STOP, 0, NULL);
}


//////////////////////////////////////////////////////////////////////////
//
// Its memory mapped into the program while it is stopped
// (COPROCESSOR_BOARD_MAP): *puiAddress is where its address 0 is, so
// its job block is at *puiAddress + GetJob().  Unmap before Start.
//
//////////////////////////////////////////////////////////////////////////
uint16 CCoprocessor::Map(uint32* puiAddress)
{
	return KernalDeviceControl(muiHandle, COPROCESSOR_BOARD_MAP, 0, puiAddress);
}


uint16 CCoprocessor::Unmap(void)
{
	return KernalDeviceControl(muiHandle, COPROCESSOR_BOARD_UNMAP, 0, NULL);
}


uint16 CCoprocessor::Wait(uint16 uiTicks)
{
	return KernalDeviceWait(muiHandle, 0, uiTicks);
}


uint16 CCoprocessor::State(uint16* puiState)
{
	uint32	uiState;
	uint16	uiResult;

	uiResult = KernalDeviceControl(muiHandle, COPROCESSOR_BOARD_STATE, 0, &uiState);
	*puiState = (uint16)uiState;
	return uiResult;
}


uint16 CCoprocessor::Header(SCoprocessorHeader* psHeader)
{
	return Read(COPROCESSOR_HEADER_ADDRESS, psHeader, sizeof(SCoprocessorHeader));
}


uint32 CCoprocessor::GetJob(void) { return muiJob; }
uint16 CCoprocessor::GetError(void) { return muiError; }
uint16 CCoprocessor::GetHandle(void) { return muiHandle; }
