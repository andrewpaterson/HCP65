#ifndef __KERNAL_COPIER_H__
#define __KERNAL_COPIER_H__
#include "BaseLib/PrimitiveTypes.h"
#include "KernalProcess.h"


//The copier (LowBanksPlan.txt): how the kernal reaches a process's low banks, main memory's physical banks $01 to $1F,
//which kernel mode can't (it sees MPU RAM, ROM and devices there).  They are only ever a process's heap
//(KERNAL_BANK_LOW).  The copier is a few bytes of code in a bank of its own (KERNAL_BANK_COPIER), run in user mode with
//a remap page of its own (KERNAL_COPIER_PROCESS_ID): that bank is its bank 0, holding its code, its stack and a bounce
//buffer the kernal reaches, and the low bank is its bank 1.  It moves one span with mvn, between the bounce buffer and
//the low bank, then COPs back.  It runs inside a kernal call, never from an interrupt (no handler touches a process's
//memory).  Without low banks there is no copier and nothing costs more.
//Design page: Docs/hcp65/design/kernal.md
#define KERNAL_COPIER_PROCESS_ID	0xFB		//Below KERNAL_LAST_PROCESS_ID: no process has it.
#define KERNAL_COPIER_BOUNCE_SIZE	KERNAL_USER_BOUNCE_SIZE		//The most one run moves.


extern bool	gbKernalCopierRunning;		//KernalCopCall: a COP while it is true is the copier's, done.


void	KernalInitCopier(void);
bool	KernalHasCopier(void);
uint8*	KernalCopierBounce(void);
bool	KernalCopierMove(uint8 uiLowBank, uint16 uiOffset, uint16 uiBounceOffset, uint16 uiLength, bool bToLow);


#endif // __KERNAL_COPIER_H__
