#include <string.h>
#include <time.h>		//Libc65's: the timer's ticks, __TimeKernalTicks.
#include "HCP65User.h"


//Libc65's time.cpp: the clock's registers, through the program call, as times.
extern "C" uint16	__TimeKernalGet(time_t* ptTime) noexcept;
extern "C" uint16	__TimeKernalSet(time_t tTime) noexcept;


//////////////////////////////////////////////////////////////////////////
//
// A program call's block, cleared, for uiCall on uiProgram.
//
//////////////////////////////////////////////////////////////////////////
static void UserProgramCall(SKernalProgramCall* psCall, uint16 uiCall, uint16 uiProgram)
{
	memset(psCall, 0, sizeof(SKernalProgramCall));
	psCall->uiCall = uiCall;
	psCall->uiProgram = uiProgram;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalStartProgram(const char* szPath, const char* szArguments, uint16 uiFlags, uint16* puiProgram)
{
	SKernalProgramCall	sCall;
	uint16				uiResult;

	UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_START, 0);
	sCall.uiPath = (uint32)szPath;
	sCall.uiValue = (uint32)uiFlags << 16;
	sCall.uiAddress = (uint32)szArguments;
	uiResult = KernalProgramCall(&sCall);
	*puiProgram = (uint16)sCall.uiResult;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalWaitForProgram(uint16 uiProgram, uint32 uiTicks, uint16* puiExitCode)
{
	SKernalProgramCall	sCall;
	uint16				uiResult;

	UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_WAIT, uiProgram);
	sCall.uiValue = uiTicks;
	uiResult = KernalProgramCall(&sCall);
	*puiExitCode = (uint16)sCall.uiResult;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalEndProgram(uint16 uiProgram)
{
	SKernalProgramCall	sCall;

	UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_END, uiProgram);
	return KernalProgramCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalNextProgram(uint16 uiAfter, SKernalProgramInfo* psInfo)
{
	SKernalProgramCall	sCall;
	uint16				uiResult;

	//Each processor lists its own programs: once one's are done, the next processor's first.
	for (;;)
	{
		UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_NEXT, uiAfter);
		sCall.uiAddress = (uint32)psInfo;
		uiResult = KernalProgramCall(&sCall);
		if ((uiResult != KERNAL_RESULT_END) || ((uiAfter >> KERNAL_PROGRAM_PROCESSOR_SHIFT) + 1 >= KERNAL_MAX_PROGRAM_PROCESSORS))
		{
			return uiResult;
		}
		uiAfter = (uint16)(((uiAfter >> KERNAL_PROGRAM_PROCESSOR_SHIFT) + 1) << KERNAL_PROGRAM_PROCESSOR_SHIFT);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalSleep(uint32 uiTicks)
{
	SKernalProgramCall	sCall;

	UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_SLEEP, 0);
	sCall.uiValue = uiTicks;
	return KernalProgramCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalGiveConsole(uint16 uiProgram)
{
	SKernalProgramCall	sCall;

	UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_GIVE_CONSOLE, uiProgram);
	return KernalProgramCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalProgramID(void)
{
	SKernalProgramCall	sCall;

	UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_ID, 0);
	KernalProgramCall(&sCall);
	return (uint16)sCall.uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalGetTime(time_t* ptTime)
{
	return __TimeKernalGet(ptTime);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalSetTime(time_t tTime)
{
	return __TimeKernalSet(tTime);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint32 KernalGetTicks(void)
{
	return __TimeKernalTicks();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint32 KernalGetClockRate(void)
{
	SKernalProgramCall	sCall;

	UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_CLOCK_RATE, 0);
	KernalProgramCall(&sCall);
	return sCall.uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalGetZone(int16* piMinutes)
{
	SKernalProgramCall	sCall;
	uint16				uiResult;

	UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_GET_ZONE, 0);
	uiResult = KernalProgramCall(&sCall);
	*piMinutes = (int16)sCall.uiResult;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalSetZone(int16 iMinutes)
{
	SKernalProgramCall	sCall;

	UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_SET_ZONE, 0);
	sCall.uiValue = (uint32)(int32)iMinutes;
	return KernalProgramCall(&sCall);
}

