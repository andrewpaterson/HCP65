#ifndef __KERNAL_H__
#define __KERNAL_H__
#include "BaseLib/PrimitiveTypes.h"


//The HCP65 starts in two stages (Boot/Docs/hcp65/boot.md).  The boot loader in the ROM (HCP65/Boot) brings up the
//devices and the SD card, loads \OS\OS.SYS into MPU RAM and jumps to it.  OS.SYS (this kernal) starts the devices again,
//loads its late code, \OS\OS2.SYS, loads each board's driver and runs the program \OS\STARTUP.TXT names.  The late
//code is what only KernalLate, KernalCopCall and KernalLoadSeldom lead to (HCP65Kernal.vcxproj's LateEntries,
//CAsm65Linker::SetLate), linked to run in MPU RAM's bank 7 below the remap table's pages: OS.SYS can't be bigger, as
//the ROM's boot loader runs from banks 4 and 5.  Then it loads its seldom code, \OS\OS3.SYS, into main memory (KernalLoadSeldom): what only the
//seldom entries lead to (HCP65Kernal.vcxproj's SeldomEntries, CAsm65Linker::SetSeldom, Kernal/SeldomCodePlan.txt),
//a module the rest calls through trampolines the loader fills (KernalFixSeldom).
//Design page: Docs/hcp65/design/kernal.md
//Never inlined: the kernal's one way of saying it, on any declaration of the function (the compiler takes it from any,
//as GCC does).  BaseLib's NO_INLINE is nothing under the 65 compilers (Define.h's __LIBC65__); the kernal needs it
//where a function's locals, inlined, would sit on every process's kernal stack (KernalScheduler.h), where a static
//helper with several callers would be copied into each (the kernal's room, MultiprocessingPlan.txt Q18), and on the
//late and seldom entries, which the linker must find called, not inlined into what is loaded first.
#define KERNAL_NO_INLINE				__attribute__((noinline))

#define KERNAL_OS_FILE					"\\OS\\OS.SYS"
#define KERNAL_OS_ADDRESS				0x00FF00	//OS.SYS is the bytes from here: bank 0's stubs and vectors, then banks 1 to 3.
#define KERNAL_OS_MAX_SIZE				0x30100		//To the end of bank 3.
#define KERNAL_LATE_FILE				"\\OS\\OS2.SYS"	//The late code, from __late_start (KERNAL_LATE_START) to __late_end.
#define KERNAL_LATE_START				0x070000	//HCP65Kernal.vcxproj's LateRegion: up to the remap table's pages for
#define KERNAL_LATE_END					0x07F000	//process IDs $F0 to $FF (KernalScheduler.h).
#define KERNAL_SELDOM_FILE				"\\OS\\OS3.SYS"	//The seldom code: a module, placed at the start of a main memory bank.
#define KERNAL_STARTUP_FILE				"\\OS\\STARTUP.TXT"	//Its first line: the program's path, then its argument (decimal), if any.
#define KERNAL_DEFAULT_STARTUP			"\\OS\\INIT.EXE"	//Without STARTUP.TXT.
#define KERNAL_STARTUP_LENGTH			128			//The longest first line STARTUP.TXT may have.
#define KERNAL_STARTUP_READ				256			//STARTUP.TXT's bytes read: the first line and the settings after it.
#define KERNAL_STARTUP_CONSOLE_UART		"console uart"	//A setting: the console's text goes to the UART as well.

#define KERNAL_STATE_STARTING			0x0001
#define KERNAL_STATE_DEVICES_SCANNED	0x0002
#define KERNAL_STATE_NO_SD_CARD_BOARD	0x0003
#define KERNAL_STATE_SD_CARD_FAILED		0x0004
#define KERNAL_STATE_MOUNT_FAILED		0x0005
#define KERNAL_STATE_MOUNTED			0x0006
#define KERNAL_STATE_BOOT_FAILED		0x0007		//The start up program couldn't be run.
#define KERNAL_STATE_BOOT_EXITED		0x0008		//The start up program ran and exited.
#define KERNAL_STATE_NO_MAIN_MEMORY		0x0009		//No memory board gave enough for the tables and the heap.
#define KERNAL_STATE_NO_OS				0x000A		//The boot loader: OS.SYS isn't on the card, or isn't an OS (uiBootResult says which).
#define KERNAL_STATE_OS_STARTED			0x000B		//The boot loader jumped to OS.SYS, which hasn't started yet.
#define KERNAL_STATE_NO_LATE			0x000C		//The kernal: OS2.SYS isn't on the card or isn't OS.SYS's (uiBootResult says which).
#define KERNAL_STATE_KERNAL_STACK		0x000D		//A kernal stack grew past its room (KernalScheduler.h): uiBootResult is whose.
#define KERNAL_STATE_FILE_STACK_SLEEP	0x000E		//A call slept on the file stack (KernalOnFileStack): uiBootResult is whose.
#define KERNAL_STATE_SATELLITE			0x000F		//MPU1's or MPU2's kernal is up (KernalProcessors.h) and waiting for work.
#define KERNAL_STATE_NO_SELDOM			0x0010		//The kernal: OS3.SYS isn't on the card, isn't the kernal's module, has no room in main
													//memory, imports a name the kernal doesn't export or has a field it can't write
													//(uiBootResult is the KERNAL_LOAD_* that says which).

//uiBootResult in KERNAL_STATE_NO_OS and KERNAL_STATE_NO_LATE.
#define KERNAL_OS_SUCCESS				0
#define KERNAL_OS_NOT_FOUND				1
#define KERNAL_OS_BAD_SIZE				2
#define KERNAL_OS_READ_FAILED			3
#define KERNAL_OS_BAD_ENTRY				4			//Its first byte isn't a jml (KERNAL_OS_ADDRESS is its entry).
#define KERNAL_OS_NO_BOOT_BLOCK			5			//A satellite's boot loader found no boot block in main memory (KernalProcessors.h).


//What the boot loader and then the kernal found starting up, for tests and debuggers to read.  It is at
//KERNAL_STATUS_ADDRESS (bank 0, between the stack and the stubs), the same in both, so that a reader needn't know which
//is running: each clears it as it starts.
struct SKernalStatus
{
	uint16	uiState;		//KERNAL_STATE_*.
	uint16	uiSDError;		//KERNAL_SD_* when the card failed.
	uint16	uiFatCode;		//The EFatCode Mount returned.
	uint16	uiFileSystem;	//EFatFileSystemType.
	uint32	uiNumSectors;
	uint32	uiNumClusters;
	uint32	uiFreeClusters;
	uint16	uiBootResult;	//KERNAL_PROCESS_* for the start up program; KERNAL_OS_* in KERNAL_STATE_NO_OS and _NO_LATE;
							//KERNAL_LOAD_* in KERNAL_STATE_NO_SELDOM.
	uint16	uiExitCode;		//The start up program's exit code.
	uint16	uiUserValue;	//The last value a process gave the kernal (COP 1).
	uint16	uiBootArguments;	//The length of the start up program's arguments (SKernalCommandLine), from STARTUP.TXT.
	uint16	uiSDCards;		//Bit n set: the card in socket n came up.
	uint16	uiSDSocket;		//The socket whose card's volume is mounted.
	uint32	uiStrayInterrupts;	//Bit n set: device n interrupted with no handler, and was reset (KernalInterrupts.asm).
	uint32	uiDevices;			//Bit n set: socket n holds a device whose ROM describes it (KERNAL_DEVICE_PRESENT).
	uint32	uiBadDevices;		//Bit n set: socket n holds a board whose ROM isn't usable or that is in the wrong socket.
	uint32	uiLoadedDrivers;	//Bit n set: socket n's board's driver was loaded from the SD card (KernalDriverLoader.h).
	uint16	uiDriverError;		//Why the last driver that didn't load didn't (KERNAL_LOAD_*), 0 if they all did.
	uint32	uiHeapPeak;			//The most of the kernal's heap (MPU RAM) used, once the start up program has exited.
	uint32	uiMainHeapPeak;		//The most of its main memory heap used, then.
	uint16	uiMainBanks;		//The banks of main memory the memory boards gave (KernalMemory.h).
	uint16	uiProcessors;		//MPU0's: bit n set, MPUn is up (KernalProcessors.h); 1 on the Small Mainboard.
	uint16	uiMessages;			//MPU0's: what its check of the messages and calls found (KERNAL_MESSAGES_*).
	uint16	uiSatelliteDrivers;	//MPU0's: the satellites' boards whose drivers it had loaded, bit (n - 1) x 2 + socket - 16 for MPUn.
	uint16	uiTables;			//MPU0's: bit n set, MPUn maps the maths tables' banks and had MPU0 load them (C13).
	uint16	uiClock;			//The real time clock: KERNAL_CLOCK_* (KernalClock.h), MPU0's only.
	uint32	uiClockRate;		//The processor's clock in Hz, as KernalInitInterrupts measured it (guiKernalClockRate).
};

#define KERNAL_STATUS_ADDRESS			0x00C000	//KernalInterrupts.asm uses it too.
#define gsKernalStatus					(*(SKernalStatus*)KERNAL_STATUS_ADDRESS)


//The start up's rest, once main has loaded the late code: a late entry, so never inlined into main (the linker would
//find it reached before the late code is loaded).
extern "C" KERNAL_NO_INLINE void	KernalLate(void);

//The seldom code's place in main memory, 0 until it is loaded, and its trampolines given it (on each processor).
extern uint32	guiKernalSeldom;
void			KernalFixSeldom(uint32 uiBase);


#endif // __KERNAL_H__

