#ifndef __HCP65_H__
#define __HCP65_H__
#include "BaseLib/PrimitiveTypes.h"
#include "MicroprocessorLib/FastW65C816.h"
#include "HCP65Device.h"
#include "HCP65Registers.h"
#include "HCP65MemoryBoard.h"
#include "HCP65DebugPort.h"
#include "HCP65MainMemory.h"
#include "EmulatorDebugLib/DebugProfiler.h"


#define HCP65_MPU_RAM_SIZE			0x80000		//512KB.
#define HCP65_MPU_ROM_SIZE			0x80000		//512KB.
#define HCP65_MAIN_MEMORY_SIZE		0x1000000	//16MB.
#define HCP65_REMAP_TABLE			0x70000		//In MPU RAM: a 256 byte page of physical banks per process.
#define HCP65_NUM_DEVICE_SLOTS		20			//0 to 19; 8 to 15 do not exist.
#define HCP65_CRYSTAL_RATE			32768		//The timer and sound crystal, in Hz.
#define HCP65_DEFAULT_CLOCK_RATE	20000000	//CPU cycles per second: the board's MPU clock (20MHz).
#define HCP65_DEBUG_FILL_BYTE		0xCC		//What memory nothing has written holds in fill mode.


//The HCP65 computer's processor: a CFastW65C816, the processor board's memory and registers, and the devices in its
//sockets.  See the HCP65 Computer pages of the documentation for the memory map.  Main memory (CHCP65MainMemory) is
//the machine's: a processor alone (the Small Mainboard) has one of its own, and the Full Mainboard's three processors
//share one (SetMainMemory).  Its memory boards are in the first processor's sockets.
//
//Kernel mode is a non-zero interrupt depth (counted up on each vector pull and down on each RTI), or the
//processor not yet having been in native mode.  In kernel mode the bottom 2MB is MPU RAM, MPU ROM and the
//devices, and main memory starts at $200000.  In user mode every address is main memory with its bank
//replaced from the remap table.  Until the processor first goes native, MPU RAM and ROM are swapped so
//that it boots from ROM.
//
//When the processor is in kernel mode and has been native, MPU RAM is the CFastW65C816's flat block and
//costs nothing extra.  Everything else goes through the callbacks.
//
//Main memory is the memory boards' chips (CHCP65MemoryBoard), each socket's 4MB in the window the main memory
//channel (device 1, CHCP65MemoryChannel, which the HCP65 has itself) gives it: a 64KB bank no chip answers reads
//$FF and isn't written.  Two sockets in one window: the first in the channel's order answers.
//The MPU ROM is flash on the real board; writes to it are ignored.
//
//Breakpoints are kept for each mode (GetModeBreakpoints): kernel mode and user mode see different memory at the same
//address, so the MPU stops only at those of the mode it is in.  User mode's can be for one process too
//(GetProcessBreakpoints): the MPU stops at those only while that process is running in user mode.  Data watches are
//kept for each mode the same way (GetModeDataWatches): user mode's at the addresses the process sees, kernel mode's at
//the processor's.  Physical watches (GetPhysicalDataWatches) are at main memory's physical addresses (a process's
//address is one by its remap page, ProcessUserAddress) and see every access to main memory whoever makes it: a
//process, the kernal, the kernal's copier and a device's DMA, but only kernel mode's, the copier's and DMA's reads
//(a process's own are its fetches too, which aren't watched).  A physical watch's access ends Run after the
//instruction (GetPhysicalWatchHit); one made while the copier is the process (CHCP65DebugPort::IsCopier) is held
//until the kernal sets another process again, so the debugger never stops in the copier.  The kernal giving a bank
//or starting or ending a process changes where a process's addresses are (TakeRemapChanged).
//
//StopRun (from a device, during an instruction) makes Run return after the instruction.
//
//SetHeldInReset holds the processor in reset (Mainboard Full's MPU1 and MPU2, by MPU0's Processor Full Device): Run
//only lets the time pass (Idle) until it is released, which resets it.  Idle is the time passing while the processor
//runs nothing, so that a machine's processors keep one clock (CHCP65Machine).
//
//In kernel mode, WDM #HCP65_DEBUG_WDM_SIGNATURE gives the debug port (GetDebugPort) the message at the address in X:A
//(Kernal/HCP65DebugMessage.h).  It costs what any WDM costs and makes no bus cycles of its own.  In user mode, or with
//another signature, WDM is the no-op it is on a real W65C816.
//
//Main memory contention: there is no arbiter on the main memory bus.  A device using it (the SD Card Board's DMA)
//says until when (SetMainMemoryBusy); an access to main memory before then by the processor whose socket it is in
//(the others have their own slots) latches Contention, as the
//mainboard's Main Memory Abort and Small Enable boards do: main memory is shut off (reads float to $FF, writes are
//lost) and NMI is held low until reset.  The device's own reads and writes of main memory are ReadMainAsMaster and
//WriteMainAsMaster.
//
//Fill mode (a debugging aid; SetMemoryFill): main memory and MPU RAM are filled with HCP65_DEBUG_FILL_BYTE at reset,
//and each bank the kernal gives a process (it tells the emulator's debug port) is filled again, by the emulator, not by
//the processor, so a program that reads memory it never wrote sees $CC rather than a lucky zero.
//Design page: Docs/hcp65/design/hardware.md
class CHCP65
{
protected:
	CFastW65C816			mcMPU;
	uint8*				mpuiRAM;
	uint8*				mpuiROM;
	CHCP65MainMemory	mcOwnMain;			//Main memory while the processor is alone.
	CHCP65MainMemory*	mpcMain;			//The main memory it uses: mcOwnMain, or the machine's.
	CHCP65Registers		mcRegisters;
	CHCP65MemoryChannel	mcChannel;
	CHCP65DebugPort		mcDebugPort;
	CHCP65Device*		mapcDevices[HCP65_NUM_DEVICE_SLOTS];
	CBreakpoints		mcKernelBreakpoints;
	CBreakpoints		mcUserBreakpoints;
	CBreakpoints*		mapcProcessBreakpoints[HCP65_NUM_PROCESSES];	//User mode's for a process, NULL until it has any.
	CDataWatches		mcKernelDataWatches;
	CDataWatches		mcUserDataWatches;
	SDataWatchHit		msPhysicalHit;		//The first physical watch's access since Run began (or since one held was shown).
	bool				mbPhysicalHitHeld;	//msPhysicalHit was made in the copier: it is shown once another process is set.
	bool				mbRemapChanged;
	bool				mbStopRun;
	bool				mbRunEnded;			//Something ended the last Run, not its cycles (IsRunEnded).
	bool				mbHeldInReset;		//The processor's ~Reset is held low.
	bool				mbContentionSeen;	//Main memory's ~Contention fell and latched Break 1; cleared when contention is.

	uint64				muiClockRate;
	bool				mbNativeLatch;
	bool				mbBank0Claimed;		//Register 4: kernel mode's data accesses to bank 0 are the kernel's; clear, the process's.
	bool				mbKernel;
	uint8				muiInterruptDepth;
	uint8				muiProcessID;
	uint32				muiDeviceEnables;	//Bit n is device n; 0 holds it in reset.
	uint32				muiInstructions;
	uint32				muiInstructionsCleared;
	uint64				muiChunkEnd;		//Where Run's current chunk stops; 0 to stop after this instruction.
	CDebugProfilers*	mpcProfilers;		//While a program is counted in kernel or user mode (CHCP65DebugTarget::SetProfilers),
	uint32				muiDebugSpace;		//in this kernel mode's space (its index plus one; user mode's is the next),
	uint32				muiDebugProcesses;	//and its processes' IDs with this above (Mainboard Full's MPUn: n << 8).

public:
	void				Init(uint64 uiClockRate = HCP65_DEFAULT_CLOCK_RATE);
	void				Kill(void);

	void				SetMainMemory(CHCP65MainMemory* pcMain);
	CHCP65MainMemory*	GetMainMemory(void);
	bool				SetDevice(int iSlot, CHCP65Device* pcDevice);
	CHCP65Device*		GetDevice(int iSlot);
	bool				LoadROM(uint8* puiData, size uiSize);

	void				Reset(void);
	void				SetHeldInReset(bool bHeld);
	bool				IsHeldInReset(void) const;
	uint64				Run(uint64 uiCycles);
	void				Idle(uint64 uiCycles);
	void				SetProfilers(CDebugProfilers* pcProfilers);
	void				SetDebugSpaces(uint32 uiKernelSpace, uint32 uiProcesses);
	bool				IsStopped(void) const;
	bool				IsAtBreakpoint(void) const;
	CBreakpoints*		GetModeBreakpoints(bool bKernel);
	CBreakpoints*		GetProcessBreakpoints(uint8 uiProcess);
	void				ClearProcessBreakpoints(uint8 uiProcess);
	void				ClearBreakpoints(void);
	void				EnableAllBreakpoints(bool bEnabled);
	CDataWatches*		GetModeDataWatches(bool bKernel);
	CDataWatches*		GetPhysicalDataWatches(void);
	const SDataWatchHit*	GetPhysicalWatchHit(void) const;
	void				RemapChanged(void);
	bool				TakeRemapChanged(void);
	uint32				ProcessUserAddress(uint8 uiProcess, uint32 uiAddress);
	void				StopRun(void);
	bool				IsRunEnded(void) const;
	void				SetBreak(int iBreak);

	CFastW65C816*		GetMPU(void);
	CHCP65Registers*	GetRegisters(void);
	CHCP65DebugPort*	GetDebugPort(void);
	uint8*				GetMPURAM(void) const;
	CHCP65MemoryChannel*	GetMemoryChannel(void);
	void				SetMemoryChannel(bool bHas);
	uint8*				GetMPUROM(void) const;
	uint8*				MainMemoryAt(uint32 uiPhysical);
	void				MapMainMemory(void);
	uint64				NumCycles(void) const;
	uint64				GetClockRate(void) const;
	void				SetClockRate(uint64 uiClockRate);
	uint64				DeviceTick(uint64 uiCycle, uint64 uiRate);
	uint64				CycleOfDeviceTick(uint64 uiTick, uint64 uiRate);
	uint64				CrystalTick(uint64 uiCycle);
	uint64				CycleOfCrystalTick(uint64 uiTick);

	bool				IsKernelMode(void) const;
	bool				IsNativeLatched(void) const;
	uint8				GetInterruptDepth(void) const;
	void				SetInterruptDepth(uint8 uiDepth);
	bool				IsBank0Claimed(void) const;
	void				SetBank0Claimed(bool bClaimed);
	uint8				GetProcessID(void) const;
	void				SetProcessID(uint8 uiProcessID);
	uint32				GetDeviceEnables(void) const;
	void				SetDeviceEnables(uint32 uiEnables);
	bool				IsDeviceInterrupting(int iSlot);
	uint32				GetInstructionCount(void) const;
	void				ClearInstructionCount(void);
	void				UpdateInterrupts(void);
	void				UpdateNMI(void);

	void				SetMemoryFill(bool bFill, uint8 uiFillByte = HCP65_DEBUG_FILL_BYTE);
	void				FillMainMemoryBank(uint8 uiBank);
	void				SetMainMemoryBusy(uint64 uiUntil);
	uint8				ReadMainAsMaster(uint32 uiPhysical);
	void				WriteMainAsMaster(uint32 uiPhysical, uint8 uiValue);
	bool				IsContention(void) const;

	uint8				Read(uint32 uiAddress);
	void				Write(uint32 uiAddress, uint8 uiValue);
	uint8*				MemoryAt(uint32 uiAddress);
	uint8*				MemoryAt(uint32 uiAddress, bool bKernel);

protected:
	bool				ProfiledStep(void);
	void				UpdateMode(void);
	void				EnterInterrupt(void);
	void				LeaveInterrupt(void);
	void				UseModeBreakpoints(void);
	void				EndChunk(void);
	bool				MainMemoryAccess(void);
	uint8				ReadMain(uint32 uiPhysical);
	void				WriteMain(uint32 uiPhysical, uint8 uiValue);
	void				WatchPhysical(uint32 uiPhysical, bool bWrite);
	void				FillMemoryChips(void);
	uint32				UserAddress(uint32 uiAddress);
	uint32				CheckUserWrite(uint32 uiPhysical);
	bool				IsProcessBank0(uint32 uiAddress, bool bFetch) const;
	CHCP65Device*		DecodeDevice(uint32 uiAddress, uint32* puiOffset);
	void				CatchUpDevices(uint64 uiCycle);
	uint64				NextDeviceEvent(void);

	static uint8		ReadByte(void* pvContext, uint32 uiAddress);
	static void			WriteByte(void* pvContext, uint32 uiAddress, uint8 uiValue);
	void				HearWDM(void);
	static void			Signal(void* pvContext, uint8 uiSignal);
};


#endif // __HCP65_H__
