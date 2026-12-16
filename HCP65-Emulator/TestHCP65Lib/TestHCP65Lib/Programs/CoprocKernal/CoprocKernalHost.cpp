#include "HCP65User.h"
#include "HCP65VIABoard.h"
#include "HCP65CoprocessorBoard.h"
#include "CoprocKernal.h"


//TestHCP65KernalCoprocessorKernal runs this (\coprockernal.exe) as its start up program.  The VIA Board's driver is the
//test's (CoprocKernalDriver.cpp), which uses coprocessor 1 through the kernal.  It exits 0 if all was as it should be,
//else the number of the check that failed.
#define COPROC_KERNAL_UNIT		1


//////////////////////////////////////////////////////////////////////////
//
// The driver's allocating of uiCount gives uiExpected (KERNAL_DEVICE_*).
//
//////////////////////////////////////////////////////////////////////////
static bool CoprocKernalAllocates(uint16 uiHandle, uint16 uiCount, uint16 uiExpected)
{
	uint32	uiResult;

	return (KernalDeviceControl(uiHandle, COPROC_KERNAL_ALLOCATE, uiCount, &uiResult) == KERNAL_DEVICE_SUCCESS) && (uiResult == uiExpected);
}


int main(void)
{
	CCoprocessor	cCoprocessor;
	uint16			uiHandle;
	uint32			uiResult;

	if (KernalDeviceOpen(VIA_BOARD_MANUFACTURER, VIA_BOARD_NAME, 0, 0, &uiHandle) != KERNAL_DEVICE_SUCCESS)
	{
		return 1;
	}

	//While the program has the coprocessor, the kernal can't open it.
	cCoprocessor.Init();
	if (cCoprocessor.Open(0, COPROC_KERNAL_UNIT) != KERNAL_DEVICE_SUCCESS)
	{
		return 2;
	}
	if ((KernalDeviceControl(uiHandle, COPROC_KERNAL_RUN, COPROC_KERNAL_UNIT, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != COPROC_KERNAL_OPEN_FAILED + KERNAL_DEVICE_IN_USE))
	{
		return 3;
	}
	//Nor can it be allocated it: the other one only.
	if (!CoprocKernalAllocates(uiHandle, COPROC_KERNAL_UNITS, KERNAL_DEVICE_IN_USE) || !CoprocKernalAllocates(uiHandle, COPROC_KERNAL_UNITS - 1, KERNAL_DEVICE_SUCCESS))
	{
		return 5;
	}
	cCoprocessor.Close();
	if (!CoprocKernalAllocates(uiHandle, COPROC_KERNAL_UNITS, KERNAL_DEVICE_SUCCESS) || !CoprocKernalAllocates(uiHandle, COPROC_KERNAL_UNITS + 1, KERNAL_DEVICE_NOT_FOUND))
	{
		return 6;
	}

	//Free, the driver opens it, runs a job through the kernal and closes it.
	if ((KernalDeviceControl(uiHandle, COPROC_KERNAL_RUN, COPROC_KERNAL_UNIT, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != 0))
	{
		return (int)(10 + uiResult);
	}

	//Closed by the kernal, the program can have it again.
	if (cCoprocessor.Open(0, COPROC_KERNAL_UNIT) != KERNAL_DEVICE_SUCCESS)
	{
		return 4;
	}
	cCoprocessor.Close();
	cCoprocessor.Kill();
	KernalDeviceClose(uiHandle);
	return 0;
}

