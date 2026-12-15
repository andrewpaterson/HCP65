#ifndef __HCP65_DEBUG_TARGET_H__
#define __HCP65_DEBUG_TARGET_H__
#include "EmulatorDebugLib/DebugTarget.h"
#include "EmulatorDebugLib/DebugProtocol.h"
#include "EmulatorDebugLib/W65C816DebugRegisters.h"
#include "AsmW65C816DebugDecoder.h"
#include "HCP65.h"
#include "HCP65Coprocessor.h"
#include "HCP65Machine.h"


//After the W65C816's registers: the process the MMU maps user mode for, read only (changing it would move the running
//process's memory from under it).
#define HCP65_DEBUG_REGISTER_PROCESS	DW65C816R_NumRegisters
#define HCP65_DEBUG_NUM_REGISTERS		(DW65C816R_NumRegisters + 1)
#define HCP65_DEBUG_COPIER_STEPS		0x20000		//The most a step runs of the kernal's copier: more than an mvn of 32KB, a
														//byte an instruction, takes.
#define HCP65_DEBUG_COPROCESSOR_STEPS	0x10000		//The most CPU instructions a step of a coprocessor runs waiting for it to run
														//one of its own (one stopped, or held, takes none).
#define HCP65_DEBUG_MACHINE_STEPS		0x100000	//The most cycles a step of one of Mainboard Full's processors runs the
														//machine waiting for it to run an instruction (one waiting for an interrupt).
#define HCP65_DEBUG_PROCESSOR_SHIFT		8			//Mainboard Full: MPUn's process IDs have n above this, as the kernal's
														//program IDs do (Kernal/MultiprocessingPlan.txt C15).


//The HCP65 as a CDebugServer sees it: its W65C816 and the memory map it sees now.  Run's budget is CPU cycles,
//as CHCP65::Run's.  Memory is read and written without touching devices: device addresses read as $FF and a
//write stops at the first one.  Breakpoints are the processor's addresses, in whichever process is running.  Its
//instructions are decoded by what the W65C816's assembler knows (CAsmW65C816DebugDecoder).  The kernal's processes
//and the drivers it loads (its modules) are what it tells the debug port.  A data breakpoint on a process's memory, or
//on kernel mode's main memory, is watched in physical memory too (GetPhysicalSpace), so the kernal, its
//copier, a device's DMA and other processes writing it stop there too.
//
//Each fitted coprocessor of each Coprocessor Board (in socket order) is a processor after the main one
//(CoprocessorPlan.txt D2), "Coprocessor n" ("Coprocessor b.n" with two boards), with a breakpoint space of its own
//after Kernel and User: its own addresses, its breakpoints its CFastW65C816's, its memory its 1MB (whoever has it), the
//mirrors not folded.  The physical watch space comes after them.  A run stops at any coprocessor's breakpoint
//(CHCP65CoprocessorBoard::IsHit); stepping a coprocessor runs the computer a CPU instruction at a time until it has run
//one of its own (CHCP65CoprocessorBoard::SetStepping), or HCP65_DEBUG_COPROCESSOR_STEPS of them if it doesn't run.
//A coprocessor's space watches with its CFastW65C816's watches, and an address there is watched in physical memory
//too, where the board's window puts it on the main bus (GetWatchAlias), so the host writing the coprocessor's memory
//stops there too (Kernal/CoprocessorDebugPlan.txt D1).  A run stops after a coprocessor's watched access as at its
//breakpoint.  A coprocessor's program is counted in its space (SetProfilers, CoprocessorDebugPlan.txt P2), the main
//processor's in kernel or user mode.  What each runs is what COPROC.DRV told the debug port
//(CHCP65DebugPort::TakeCoprocessorEvent).
//
//On Mainboard Full (SetMachine), MPU1 and MPU2 are processors 1 and 2, before the coprocessors (Kernal/
//MultiprocessingPlan.txt D1): "MPU0", "MPU1" and "MPU2".  Each MPU has a Kernel and a User space ("MPU1 Kernel",
//"MPU1 User"), MPU0's first ("Kernel", "User"), so the coprocessors' and the physical one follow them.  An MPU's
//processor space is DEBUG_SPACE_ANY, as the main processor's is: a breakpoint in every space is in each MPU's.  MPUn's processes are its kernal's (its own debug port's), their IDs
//with n above HCP65_DEBUG_PROCESSOR_SHIFT, and a breakpoint of one of them is that MPU's whichever User space it is
//given in.  A run runs the whole machine, and stops at any MPU's breakpoint; stepping one runs the machine until it
//has run an instruction.  Physical memory's watches are MPU0's accesses' (and DMA's); the satellites' drivers are not
//modules.
class CHCP65DebugTarget : public CDebugTarget
{
protected:
	CHCP65*					mpcHCP65;
	CHCP65Machine*			mpcMachine;		//Mainboard Full's, NULL for the Small Mainboard (mpcHCP65 alone).
	CHCP65*					mapcMPUs[HCP65_MAX_PROCESSORS];	//Its processors (mpcHCP65 first),
	size					muiMPUs;		//how many.
	CAsmW65C816DebugDecoder	mcDecoder;
	size					muiChosen;		//The processor chosen: an MPU (0 the main one), otherwise a coprocessor.
	char					mszTitle[DEBUG_PROCESSOR_NAME_SIZE];
	char					mszSpaceName[DEBUG_SPACE_NAME_SIZE];
	int						maiBoardWindows[HCP65_NUM_DEVICE_SLOTS];	//Each coprocessor board's window when the aliases were last given, -1 for none.

public:
	void			Init(CHCP65* pcHCP65);
	void			Kill(void);
	void			SetMachine(CHCP65Machine* pcMachine);
	size			NumMPUs(void) const;
	CHCP65*			GetMPUComputer(size uiMPU) const;

	const char*		GetProcessorName(void) const override;
	size			NumAddressBits(void) const override;
	EDebugAddressFormat	GetAddressFormat(void) const override;
	size			NumRegisters(void) const override;
	void			GetRegister(size uiRegister, SDebugRegister* psDest) override;
	uint64			GetRegisterValue(size uiRegister) override;
	bool			SetRegisterValue(size uiRegister, uint64 uiValue) override;

	uint32			GetProgramAddress(void) override;
	void			SetProgramAddress(uint32 uiAddress) override;
	uint32			GetStackPointer(void) const override;

	CBreakpoints*	GetBreakpoints(void) override;
	size			NumBreakpointSpaces(void) const override;
	const char*		GetBreakpointSpaceName(size uiSpace) override;
	CBreakpoints*	GetSpaceBreakpoints(size uiSpace) override;
	CBreakpoints*	GetProcessBreakpoints(size uiSpace, uint32 uiProcess) override;
	void			ClearBreakpoints(void) override;
	void			EnableAllBreakpoints(bool bEnabled) override;

	CDataWatches*			GetSpaceWatches(size uiSpace) override;
	void					WatchesChanged(void) override;
	const SDataWatchHit*	GetWatchHit(void) const override;
	bool					GetWatchAlias(size uiSpace, uint32 uiProcess, uint32 uiAddress, size* puiAliasSpace, uint32* puiAlias) override;
	size					NumWatchSpaces(void) const override;
	const SDataWatchHit*	GetOtherWatchHit(size* puiSpace) const override;
	bool					TakeWatchAliasesChanged(void) override;

	bool			HasProcesses(void) const override;
	size			NumProcesses(void) const override;
	bool			GetProcess(size uiIndex, SDebugProcess* psDest) override;
	void			WatchEvents(bool bWatch) override;
	bool			TakeProcessEvent(EDebugProcessEvent* peEvent, SDebugProcess* psDest) override;
	bool			TakeBreak(SDebugProcess* psProcess, uint32* puiAddress) override;
	bool			HasModules(void) const override;
	size			NumModules(void) const override;
	bool			GetModule(size uiIndex, SDebugModule* psDest) override;
	bool			TakeModuleEvent(EDebugModuleEvent* peEvent, SDebugModule* psDest) override;
	uint32			GetCurrentSpace(void) const override;
	uint32			GetCurrentProcess(void) const override;
	uint32			GetUserProcess(void) const override;
	bool			HasThreads(void) const override;
	uint32			GetCurrentThread(void) const override;
	size			NumThreads(uint32 uiProcess) override;
	bool			GetThread(uint32 uiProcess, size uiIndex, SDebugThread* psDest) override;
	bool			CanProfile(void) const override;
	void			SetProfilers(CDebugProfilers* pcProfilers) override;
	bool			IsAtBreakpoint(void) const override;
	bool			IsStopped(void) const override;

	void			Run(uint64 uiBudget) override;
	bool			Step(void) override;
	void			Reset(void) override;

	size			NumProcessors(void) const override;
	const char*		GetProcessorTitle(size uiProcessor) override;
	uint32			GetProcessorSpace(size uiProcessor) override;
	bool			SelectProcessor(size uiProcessor) override;
	size			GetSelectedProcessor(void) const override;
	size			GetStoppedProcessor(void) const override;
	bool			GetProgram(size uiProcessor, SDebugProcessorProgram* psDest) override;
	bool			TakeProgramEvent(SDebugProcessorProgram* psDest) override;
	bool			FindSlotProcessor(uint8 uiSlot, uint8 uiUnit, size* puiProcessor) const;
	size			NumCoprocessors(void) const;
	bool			FindCoprocessor(size uiProcessor, CHCP65CoprocessorBoard** ppcBoard, int* piUnit, int* piSlot = NULL) const;
	bool			FindCoprocessorWindow(size uiProcessor, uint32* puiBase) const;
	size			GetPhysicalSpace(void) const;

	size			PeekMemory(uint32 uiAddress, void* pvDest, size uiSize) override;
	size			PokeMemory(uint32 uiAddress, void* pvSource, size uiSize) override;
	size			PeekSpaceMemory(size uiSpace, uint32 uiAddress, void* pvDest, size uiSize) override;
	size			PokeSpaceMemory(size uiSpace, uint32 uiAddress, void* pvSource, size uiSize) override;

protected:
	CFastW65C816*	GetChosenMPU(void) const;
	CHCP65*			GetChosenComputer(void) const;
	bool			IsMPUSpace(size uiSpace, size* puiMPU, bool* pbKernel) const;
	bool			SplitProcess(uint32 uiProcess, size* puiMPU, uint8* puiID) const;
	uint32			JoinProcess(size uiMPU, uint32 uiID) const;
	bool			FindThread(uint32 uiProcess, size uiIndex, size* puiMPU, uint8* puiEntry) const;
	uint8			PeekKernalByte(CHCP65* pcHCP65, uint32 uiAddress) const;
	uint16			PeekKernalWord(CHCP65* pcHCP65, uint32 uiAddress) const;
	void			GetSavedThreadRegisters(CHCP65* pcHCP65, const SHCP65DebugSlotTable* psSlots, uint32 uiEntry, uint8 uiProgram, uint64* puiDest) const;
	bool			StepMPU(size uiMPU);
	bool			IsAnyMPUAtBreakpoint(size* puiMPU) const;
	void			ClearHits(void);
	bool			FindHit(size* puiProcessor) const;
	int				FindBoardWindow(int iSlot) const;
	bool			TakeWindowsChanged(void);
	void			MakeTitle(size uiProcessor, char* szDest, size uiSize) const;
	size			PeekCoprocessor(size uiProcessor, uint32 uiAddress, void* pvDest, size uiSize);
	size			PokeCoprocessor(size uiProcessor, uint32 uiAddress, void* pvSource, size uiSize);
	size			Peek(CHCP65* pcHCP65, uint32 uiAddress, void* pvDest, size uiSize, bool bKernel);
	size			Poke(CHCP65* pcHCP65, uint32 uiAddress, void* pvSource, size uiSize, bool bKernel);
	CDebugDecoder*	GetDecoder(void) override;
};


#endif // __HCP65_DEBUG_TARGET_H__
