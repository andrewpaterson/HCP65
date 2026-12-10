#ifndef __HCP65_COPROCESSOR_H__
#define __HCP65_COPROCESSOR_H__
#include "MicroprocessorLib/FastW65C816.h"
#include "HCP65Device.h"


#define HCP65_COPROCESSOR_BOARD_NAME		"Coprocessor Board"
#define HCP65_COPROCESSOR_DRIVER			"COPROC.DRV"
#define HCP65_COPROCESSOR_REGISTERS			0x400		//$400 to $7FF: ~Device Registers.
#define HCP65_COPROCESSOR_REGISTERS_END		0x800
#define HCP65_COPROCESSOR_DECODE			0x1F		//A0-A2 decoded while A3 and A4 are low; A5-A9 aren't decoded.

//Registers, from $400.  They repeat every 32 bytes; $408-$41F decode nothing.
#define HCP65_COPROCESSOR_CLEAR_INTERRUPT	0x00	//W.
#define HCP65_COPROCESSOR_FLAGS				0x02	//R/W: Flags & Interrupt.  F0-F3 are C~Reset0-3.
#define HCP65_COPROCESSOR_REGISTER			0x03	//R/W: D0-D3 CAccess0-3, D4-D7 CRun0-3.
#define HCP65_COPROCESSOR_STATE_LOW			0x04	//R: D0-D3 INT0-3.
#define HCP65_COPROCESSOR_STATE_HIGH		0x05	//R: D0-D3 Q0-Q3, the coprocessors fitted.
#define HCP65_COPROCESSOR_CLEAR_0			0x04	//W: Clear n is $404 + n.

#define HCP65_COPROCESSOR_FLAG_RESETS		0x0F	//C~Reset0-3: 0 holds the coprocessor in reset.
#define HCP65_COPROCESSOR_FLAG_ENABLE		0x40
#define HCP65_COPROCESSOR_FLAG_INTERRUPT	0x80	//W: interrupt enable.  R: interrupting.
#define HCP65_COPROCESSOR_ACCESS			0x0F	//Register's CAccess0-3: 1 puts the coprocessor's memory on the main bus.
#define HCP65_COPROCESSOR_RUN				0xF0	//Register's CRun0-3: 1 stops the coprocessor's clock.
#define HCP65_COPROCESSOR_RUN_SHIFT			4

#define HCP65_COPROCESSOR_MAX				4
#define HCP65_COPROCESSOR_MEMORY_SIZE		0x100000	//Each coprocessor's: two 512KB SRAMs, CA19 choosing.
#define HCP65_COPROCESSOR_MEMORY_BANKS		16
#define HCP65_COPROCESSOR_INTERRUPT_ADDRESS	0xFFFFF		//$xF:FFFF: touching it sets INT n.
#define HCP65_COPROCESSOR_CLOCK_RATE		40000000	//The board's oscillator, undivided.
#define HCP65_COPROCESSOR_QUANTUM			1000		//CPU cycles between catch ups while a coprocessor may interrupt.


class CHCP65CoprocessorBoard;
class CDebugProfiler;


//One coprocessor: a W65C816 Minimal and its Memory 1MB.
struct SHCP65Coprocessor
{
	CFastW65C816				cMPU;
	uint8*						puiMemory;
	CHCP65CoprocessorBoard*		pcBoard;
	int							iIndex;
	int64						iOwed;			//Cycles of its clock it is behind the CPU.
	bool						bInterrupt;		//INT n, set by touching $xF:FFFF.
	bool						bInReset;		//C~Reset n was low when last looked at.
	bool						bHit;			//It stopped at one of its breakpoints, or after a watched access, since ClearHits.
	CDebugProfiler*				pcProfiler;		//While its space's program is counted (SetProfiler).
};


//The HCP65 Coprocessor Board (Coprocessor Board - Main and - Additional, Coprocessor Support, Coprocessor Clock,
//Coprocessor Memory Select and Coprocessor Transceiver), as it is meant to work, with its faults fixed: see their Faults
//files.  A 32KB device: the device ROM below $400 and the registers from $400 (Kernal/CoprocessorPlan.txt H5).  Up to
//four W65C816s (Coprocessors="n" in the machine file fits 0 to n - 1; State High's Q0-Q3 say which), each with its own
//1MB, which it sees again every 16 banks.  Its clock is the board's oscillator, ClockRate= (40MHz by default).
//
//Register's CAccess n = 1 puts coprocessor n's 1MB on the main bus, in the board's window (A then B, 4MB) at n x 1MB;
//0 gives it back to the coprocessor, and that 1MB of the window reads as an empty bus.  CRun n = 1 stops its clock.
//Flags' F n is C~Reset n: 0 holds it in reset, and it starts from its reset vector when it goes to 1.  A coprocessor
//runs only while its clock runs, it isn't held in reset and it has its memory: on the board one clocked without its
//memory reads an empty bus, which software never lets happen (H8).
//
//A coprocessor touching $xF:FFFF (a read or a write) sets its INT n, read in State Low and cleared by writing Clear n.
//The board interrupts while Enable and the interrupt enable are on and any INT n is set (the Flags & Interrupt's
//latch is set on every Main CLK while ~INT is low, so Clear Interrupt alone doesn't quieten it).
//
//The coprocessors run in step with the CPU, their clock's share of its cycles, in CatchUp: before every access to
//the board and at the end of every run chunk.  While one runs and the board may interrupt, NextEvent ends a chunk
//every HCP65_COPROCESSOR_QUANTUM cycles so that an INT is seen within that many.
//
//The system reset, and the board held in reset, stop every coprocessor and hold it in reset with CAccess 1 (Register
//$FF, Flags 0), as the fixed board's ~Reset does; the real board's are random at power up (Main Faults 6), and the
//driver sets them all when it starts.  The memory is kept.
//
//For a debugger: each coprocessor's CFastW65C816 has its own breakpoints and data watches (GetMPU), at its own
//addresses.  One that reaches an enabled breakpoint, or reads or writes a watched address, stops there (IsHit) and
//stops the CPU's run after its instruction (CHCP65::StopRun), so the whole computer stops; it owes the cycles it didn't
//run, so it stays in step when the run goes on.  While a running one has a breakpoint enabled or a watch the board
//catches up every HCP65_COPROCESSOR_QUANTUM CPU cycles, so the CPU stops within that many of it.  While one is stepped (SetStepping) it runs one instruction at a time, a catch up each, the
//run stopping after each (TakeStepped); the others run as ever.  While its space's program is counted (SetProfiler,
//Kernal/CoprocessorDebugPlan.txt P2) it runs an instruction at a time, each described to the profiler
//(StepW65C816Profiled); one not counted runs as fast as ever.
//Design page: Docs/hcp65/design/hardware.md
class CHCP65CoprocessorBoard : public CHCP65Device
{
protected:
	CDeviceROM			mcROM;
	SHCP65Coprocessor	masCoprocessors[HCP65_COPROCESSOR_MAX];
	int					miFitted;
	uint64				muiClockRate;
	uint8				muiFlags;		//F0-F5 and the interrupt enable as written.
	bool				mbEnable;
	uint8				muiRegister;
	uint64				muiCycle;		//Caught up to.
	uint64				muiTick;		//The coprocessors' clock at muiCycle.
	int					miStepping;		//The coprocessor run an instruction at a time, -1 for none.
	bool				mbStepped;		//It ran one since TakeStepped.

public:
	void			Init(int iFitted = HCP65_COPROCESSOR_MAX, uint64 uiClockRate = HCP65_COPROCESSOR_CLOCK_RATE);
	void			Kill(void) override;

	bool			LoadXML(CMarkupTag* pcTag, const char* szDirectory, CChars* pszError) override;
	void			SaveXML(CXMLWriter* pcWriter) override;

	uint8			Read(uint32 uiOffset) override;
	void			Write(uint32 uiOffset, uint8 uiValue) override;
	void			Reset(void) override;
	void			SetHeldInReset(bool bHeld) override;
	void			CatchUp(uint64 uiCycle) override;
	uint64			NextEvent(void) override;
	bool			IsInterrupting(void) override;
	uint8*			GetMemoryChipBank(int iChip, int iBank) override;

	int				NumFitted(void) const;
	void			SetFitted(int iFitted);
	uint64			GetClockRate(void) const;
	void			SetClockRate(uint64 uiClockRate);
	CFastW65C816*	GetMPU(int iCoprocessor);
	uint8*			GetMemory(int iCoprocessor);
	bool			IsRunning(int iCoprocessor);
	bool			HasAccess(int iCoprocessor);
	bool			IsInterruptSet(int iCoprocessor);

	CHCP65CoprocessorBoard*	AsCoprocessorBoard(void) override;
	bool			IsHit(int iCoprocessor);
	void			ClearHits(void);
	void			SetStepping(int iCoprocessor);
	bool			TakeStepped(void);
	void			SetProfiler(int iCoprocessor, CDebugProfiler* pcProfiler);

protected:
	uint8			ReadRegister(uint32 uiRegister);
	void			WriteRegister(uint32 uiRegister, uint8 uiValue);
	void			ResetControl(void);
	void			ControlChanged(uint8 uiOldRegister);
	void			UpdateResets(void);
	void			RunCoprocessor(SHCP65Coprocessor* psCoprocessor);
	void			StepCoprocessor(SHCP65Coprocessor* psCoprocessor);
	void			RunProfiled(SHCP65Coprocessor* psCoprocessor);
	bool			StepOne(SHCP65Coprocessor* psCoprocessor);
	void			Hit(SHCP65Coprocessor* psCoprocessor);
	bool			AnyRunning(void);
	bool			AnyRunningDebugged(void);
	void			Touched(SHCP65Coprocessor* psCoprocessor);

	static uint8	ReadByte(void* pvContext, uint32 uiAddress);
	static void		WriteByte(void* pvContext, uint32 uiAddress, uint8 uiValue);
};


#endif // __HCP65_COPROCESSOR_H__
