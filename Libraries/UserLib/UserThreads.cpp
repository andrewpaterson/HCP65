#include <string.h>
#include "HCP65User.h"


//////////////////////////////////////////////////////////////////////////
//
// A thread call's block, cleared, for uiCall on uiThread.
//
//////////////////////////////////////////////////////////////////////////
static void UserThreadCall(SKernalThreadCall* psCall, uint16 uiCall, uint16 uiThread)
{
	memset(psCall, 0, sizeof(SKernalThreadCall));
	psCall->uiCall = uiCall;
	psCall->uiThread = uiThread;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalStartThread(KernalThreadEntry fEntry, void* pvArgument, uint16 uiStackSize, uint16* puiThread)
{
	SKernalThreadCall	sCall;
	uint16				uiResult;

	UserThreadCall(&sCall, KERNAL_THREAD_CALL_START, 0);
	sCall.uiStart = (uint32)&UserThreadStart;
	sCall.uiEntry = (uint32)fEntry;
	sCall.uiArgument = (uint32)pvArgument;
	sCall.uiValue = uiStackSize;
	uiResult = KernalThreadCall(&sCall);
	*puiThread = (uint16)sCall.uiResult;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalWaitForThread(uint16 uiThread, uint32 uiTicks, void** ppvResult)
{
	SKernalThreadCall	sCall;
	uint16				uiResult;

	UserThreadCall(&sCall, KERNAL_THREAD_CALL_WAIT, uiThread);
	sCall.uiValue = uiTicks;
	uiResult = KernalThreadCall(&sCall);
	*ppvResult = (void*)sCall.uiResult;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalLetGoThread(uint16 uiThread)
{
	SKernalThreadCall	sCall;

	UserThreadCall(&sCall, KERNAL_THREAD_CALL_LET_GO, uiThread);
	return KernalThreadCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalEndThread(void* pvResult)
{
	SKernalThreadCall	sCall;

	UserThreadCall(&sCall, KERNAL_THREAD_CALL_END, 0);
	sCall.uiArgument = (uint32)pvResult;
	return KernalThreadCall(&sCall);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
extern "C" uint16 KernalThreadID(void)
{
	SKernalThreadCall	sCall;

	UserThreadCall(&sCall, KERNAL_THREAD_CALL_ID, 0);
	KernalThreadCall(&sCall);
	return (uint16)sCall.uiResult;
}
