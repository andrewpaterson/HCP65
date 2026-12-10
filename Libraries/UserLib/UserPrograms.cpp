#include <string.h>
#include "HCP65User.h"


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
extern "C" uint16 KernalStartProgram(const char* szPath, uint16 uiArgument, uint16 uiFlags, uint16* puiProgram)
{
	SKernalProgramCall	sCall;
	uint16				uiResult;

	UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_START, 0);
	sCall.uiPath = (uint32)szPath;
	sCall.uiValue = (uint32)uiArgument | ((uint32)uiFlags << 16);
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
extern "C" uint16 KernalNextProgram(uint8 uiAfter, SKernalProgramInfo* psInfo)
{
	SKernalProgramCall	sCall;

	UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_NEXT, uiAfter);
	sCall.uiAddress = (uint32)psInfo;
	return KernalProgramCall(&sCall);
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
extern "C" uint8 KernalProgramID(void)
{
	SKernalProgramCall	sCall;

	UserProgramCall(&sCall, KERNAL_PROGRAM_CALL_ID, 0);
	KernalProgramCall(&sCall);
	return (uint8)sCall.uiResult;
}

