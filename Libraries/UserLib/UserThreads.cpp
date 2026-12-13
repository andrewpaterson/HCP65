#include <string.h>
#include "HCP65User.h"


//The linker's: the program's thread_local data, a thread's block (tdata), and the table of the routines that make its
//objects (tinit), which main runs in the init table (Kernal/ThreadsPlan.txt T6).
extern "C" char		_tdata_start;
extern "C" char		_tdata_end;
extern "C" char		_tinit_start;
extern "C" char		_tinit_end;
typedef void (*FUserThreadInit)(void);

//The start up's word: the running thread's distance from the linked thread_local data, 0 for main (UserStart.asm).
extern "C" volatile int32	_ThreadDelta;

//The thread's exit list (Libc65's SExitNode): its thread_local objects' destructors, last made first.
struct SUserExitNode
{
	SUserExitNode*	psNext;
	void			(*pfFunction)(void);
};
extern "C" thread_local SUserExitNode*	_ThreadExitList;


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
	sCall.uiBlockStart = (uint32)&_tdata_start;
	sCall.uiBlockSize = (uint32)(&_tdata_end - &_tdata_start);
	uiResult = KernalThreadCall(&sCall);
	*puiThread = (uint16)sCall.uiResult;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// A new thread's thread_local objects, made before its entry runs (UserThreadStart): its copy of the data is cleared
// by the kernal, and the tinit table's routines make them as the init table's did main's.
//
//////////////////////////////////////////////////////////////////////////
extern "C" void UserThreadBegin(void)
{
	FUserThreadInit*	pfInit;

	for (pfInit = (FUserThreadInit*)&_tinit_start; pfInit != (FUserThreadInit*)&_tinit_end; pfInit++)
	{
		(*pfInit)();
	}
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
	SUserExitNode*		psNode;

	//A thread's thread_local objects are destroyed, last made first ([basic.start.term] 1); main isn't a thread (its
	//word is 0: its data is the linked copy), and the call refuses it.
	while ((_ThreadDelta != 0) && _ThreadExitList)
	{
		psNode = _ThreadExitList;
		_ThreadExitList = psNode->psNext;
		psNode->pfFunction();
	}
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
