#include <string.h>
#include "KernalDebug.h"
#include "KernalDevices.h"
#include "KernalMemory.h"
#include "KernalProcess.h"
#include "KernalCopier.h"


//The copier's bank, as its bank 0 (its own addresses, and where the kernal writes them in the physical bank).
#define KERNAL_COPIER_PARAMETERS	0x0200		//Words: the count less one, the source, the destination, and 1 to the low
#define KERNAL_COPIER_COUNT			0x0200		//bank (KernalCopier.asm reads them).
#define KERNAL_COPIER_SOURCE		0x0202
#define KERNAL_COPIER_DEST			0x0204
#define KERNAL_COPIER_TO_LOW		0x0206
#define KERNAL_COPIER_STACK_TOP		0x03FF
#define KERNAL_COPIER_CODE			0x0400
#define KERNAL_COPIER_CODE_SIZE		0x0C00		//Up to KERNAL_COPIER_BOUNCE.
#define KERNAL_COPIER_BOUNCE		0x1000
#define KERNAL_COPIER_LOW_BANK		1			//The copier's bank the low bank is.
#define KERNAL_COPIER_STATUS		0x30		//It starts with 8 bit registers (as a process does) and interrupts on.


extern "C" uint8	gauiKernalCopierCode;			//KernalCopier.asm: its first byte, and the byte after its last.
extern "C" uint8	gauiKernalCopierCodeEnd;


bool			gbKernalCopierRunning = false;


//////////////////////////////////////////////////////////////////////////
//
// The physical bank's address in kernel mode.
//
//////////////////////////////////////////////////////////////////////////
static uint8* KernalCopierAddress(uint16 uiOffset)
{
	return (uint8*)(((uint32)guiKernalCopierBank << 16) | uiOffset);
}


//////////////////////////////////////////////////////////////////////////
//
// Sets up the copier in the bank KernalInitMainMemory took for it
// (guiKernalCopierBank, 0: there are no low banks, so no copier): its
// code, the kernal's vectors (an interrupt's vector pull reads its first
// byte from user mode's bank 0, as in a process), and its remap page,
// which maps the bank as its bank 0.  A debugger is told its process ID
// (KernalDebugCopier), as it isn't a process.
//
//////////////////////////////////////////////////////////////////////////
void KernalInitCopier(void)
{
	uint8*	puiPage;
	uint8*	puiCode;
	uint8*	puiCodeEnd;

	gbKernalCopierRunning = false;
	puiPage = (uint8*)(KERNAL_REMAP_TABLE + ((uint32)KERNAL_COPIER_PROCESS_ID << 8));
	memset(puiPage, 0, 256);
	if (guiKernalCopierBank == 0)
	{
		return;
	}
	puiCode = &gauiKernalCopierCode;
	puiCodeEnd = &gauiKernalCopierCodeEnd;
	memcpy(KernalCopierAddress(KERNAL_COPIER_CODE), puiCode, (size_t)(puiCodeEnd - puiCode));
	memcpy(KernalCopierAddress(KERNAL_VECTORS & 0xFFFF), (const uint8*)KERNAL_VECTORS, KERNAL_VECTORS_SIZE);
	puiPage[0] = guiKernalCopierBank;
	KernalDebugCopier(KERNAL_COPIER_PROCESS_ID);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool KernalHasCopier(void)
{
	return guiKernalCopierBank != 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The bounce buffer, KERNAL_COPIER_BOUNCE_SIZE bytes of main memory the
// kernal reaches (and the SD Card Board's DMA).  NULL without a copier.
//
//////////////////////////////////////////////////////////////////////////
uint8* KernalCopierBounce(void)
{
	if (guiKernalCopierBank == 0)
	{
		return NULL;
	}
	return KernalCopierAddress(KERNAL_COPIER_BOUNCE);
}


//////////////////////////////////////////////////////////////////////////
//
// Moves uiLength bytes (1 to KERNAL_COPIER_BOUNCE_SIZE, all in the bank)
// between the bounce buffer at uiBounceOffset and the physical low bank
// uiLowBank at uiOffset: to it if bToLow, else from it.  Runs the copier in user
// mode until it COPs back.  The call it runs inside keeps its registers
// (gsKernalCall), and the running process its remap page.
//
//////////////////////////////////////////////////////////////////////////
bool KernalCopierMove(uint8 uiLowBank, uint16 uiOffset, uint16 uiBounceOffset, uint16 uiLength, bool bToLow)
{
	SKernalCall	sCall;
	uint8*		puiPage;
	uint8*		puiStack;
	uint16*		puiParameters;

	if ((guiKernalCopierBank == 0) || (uiLength == 0) || ((uint32)uiBounceOffset + uiLength > KERNAL_COPIER_BOUNCE_SIZE) ||
		((uint32)uiOffset + uiLength > 0x10000) || (gauiKernalBanks[uiLowBank] != KERNAL_BANK_LOW))
	{
		return false;
	}
	puiPage = (uint8*)(KERNAL_REMAP_TABLE + ((uint32)KERNAL_COPIER_PROCESS_ID << 8));
	puiPage[KERNAL_COPIER_LOW_BANK] = uiLowBank;

	puiParameters = (uint16*)KernalCopierAddress(KERNAL_COPIER_PARAMETERS);
	puiParameters[0] = (uint16)(uiLength - 1);
	puiParameters[1] = bToLow ? (uint16)(KERNAL_COPIER_BOUNCE + uiBounceOffset) : uiOffset;
	puiParameters[2] = bToLow ? uiOffset : (uint16)(KERNAL_COPIER_BOUNCE + uiBounceOffset);
	puiParameters[3] = bToLow ? 1 : 0;

	//The interrupt frame RTI pulls from its stack: P, the code's PC and bank 0.
	puiStack = KernalCopierAddress(KERNAL_COPIER_STACK_TOP - 3);
	puiStack[0] = KERNAL_COPIER_STATUS;
	puiStack[1] = (uint8)KERNAL_COPIER_CODE;
	puiStack[2] = (uint8)(KERNAL_COPIER_CODE >> 8);
	puiStack[3] = 0;

	//As a process run during a call is entered (KernalRunExecutable): the call's registers are kept, and an interrupt
	//while the copier runs is dispatched below where the call is now on the kernal's stack (KernalEnterUser keeps S).
	memcpy(&sCall, &gsKernalCall, sizeof(SKernalCall));
	memset(&gsKernalCall, 0, sizeof(gsKernalCall));
	gsKernalCall.uiUserS = KERNAL_COPIER_STACK_TOP - 4;
	gbKernalCopierRunning = true;
	KernalWriteRegister(8, KERNAL_COPIER_PROCESS_ID);
	KernalEnterUser();
	KernalWriteRegister(8, KernalCurrentProcess());
	gbKernalCopierRunning = false;
	memcpy(&gsKernalCall, &sCall, sizeof(SKernalCall));
	return true;
}
