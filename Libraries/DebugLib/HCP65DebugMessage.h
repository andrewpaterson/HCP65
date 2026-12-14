#ifndef __HCP65_DEBUG_MESSAGE_H__
#define __HCP65_DEBUG_MESSAGE_H__
#include "BaseLib/PrimitiveTypes.h"


//How the kernal tells the emulator, for a debugger, what it does (Kernal/KernalDebug.h, HCP65Lib/HCP65DebugPort.h).  The
//kernal fills an SHCP65DebugMessage and executes WDM #HCP65_DEBUG_WDM_SIGNATURE with the message's address in A (bits 0
//to 15) and X (its bank).  A real W65C816 runs WDM as a two byte no-op, so a real HCP65 hears nothing; the emulator reads
//the message from memory, and writes back what it answers (HCP65_DEBUG_BREAK's).  The fields are little endian at the same offsets on the W65C816 and the host: each is at a
//multiple of its size, so neither compiler pads the struct.
#define HCP65_DEBUG_WDM_SIGNATURE	0xD6

#define HCP65_DEBUG_STARTED			1		//Process uiValue started running szName.
#define HCP65_DEBUG_ENDED			2		//Process uiValue ended with uiExitCode.
#define HCP65_DEBUG_BANK			3		//Main memory bank uiValue was given to a process.
#define HCP65_DEBUG_DRIVER			4		//The driver szName was put at uiAddress (uiSize bytes, relocated, not run yet)
											//for the board in slot uiValue.
#define HCP65_DEBUG_BREAK			5		//Process uiValue failed a check: its break call is at uiAddress (its own
											//address).  The emulator answers in the message's uiExitCode:
											//HCP65_DEBUG_WATCHED if a debugger watches (it stops there), else it is
											//left as the kernal set it, 0, as a real HCP65 leaves it.
#define HCP65_DEBUG_COPIER			6		//The kernal's copier (Kernal/KernalCopier.h) runs in user mode as process
											//uiValue, inside kernal calls: it isn't a process, and a debugger neither
											//stops in it nor steps through it an instruction at a time.

#define HCP65_DEBUG_COPROCESSOR		7		//Coprocessor uiAddress of the Coprocessor Board in slot uiValue was given the
											//program szName (its file), loaded and not run yet; szName empty: it was
											//reset or closed and runs nothing.
#define HCP65_DEBUG_SELDOM			8		//The kernal's seldom code, szName (\OS\OS3.SYS), was put at uiAddress in main
											//memory (uiSize bytes, relocated, not run yet), shared by every processor.
#define HCP65_DEBUG_STACK			9		//Process uiValue's running stack (its running thread's, or main's) has its
											//canary at uiAddress in its bank 0 (the kernal's 8 bytes): the stack is
											//above it.  Told as each is switched to and as main's moves.  The emulator
											//stops at a user mode write below it, an overflow, as the kernal can only
											//find one at the program's next call.
#define HCP65_DEBUG_WATCHED			1		//HCP65_DEBUG_BREAK's answer: a debugger watches.

#define HCP65_DEBUG_NAME_SIZE		64		//szName's bytes with its zero.


struct SHCP65DebugMessage
{
	uint8	uiCommand;					//HCP65_DEBUG_STARTED ... HCP65_DEBUG_STACK.
	uint8	uiValue;					//The process, the bank or the board's slot.
	uint16	uiExitCode;
	uint32	uiAddress;
	uint32	uiSize;
	char	szName[HCP65_DEBUG_NAME_SIZE];	//Zero terminated, cut short if it doesn't fit.
};


#endif // __HCP65_DEBUG_MESSAGE_H__
