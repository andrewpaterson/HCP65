#ifndef __HCP65_MACHINE_H__
#define __HCP65_MACHINE_H__
#include "HCP65MainMemory.h"


#define HCP65_MACHINE_BURST				256		//Cycles each processor runs in its turn, by default (about 10us at 25MHz).
#define HCP65_MACHINE_INSTRUCTION		1		//The burst of the exact mode: an instruction at a time.


class CHCP65;


//The processors of one machine run together, sharing its main memory (MultiprocessingPlan.txt B4).  They keep one
//clock: Run gives each in turn a burst of cycles up to the same time, the first processor first.  A processor held in
//reset or stopped by STP lets the time pass (CHCP65::Idle).  The bursts are HCP65_MACHINE_BURST cycles by default; in
//the exact mode (SetBurst(HCP65_MACHINE_INSTRUCTION)) each runs one instruction and then waits until the others have
//caught up, so the one furthest behind always goes next: exact to an instruction (the W65C816 model runs whole
//instructions), which is enough to show races between the processors' accesses to main memory, not the order of the
//cycles inside two instructions.  A processor's run that ends early at a breakpoint, a physical watch or StopRun
//ends the machine's (GetStoppedProcessor); the others are left where they got to, within a burst.
//
//A device's use of main memory (CHCP65MainMemory::SetBusy) is in its processor's cycles, which are every processor's
//to within a burst: in bursts a processor can miss another's device's use of the bus, and the exact mode sees it.
//Kill the machine before its processors.
//Design page: Docs/hcp65/design/hardware.md
class CHCP65Machine
{
protected:
	CHCP65MainMemory	mcMain;
	CHCP65*				mapcProcessors[HCP65_MAX_PROCESSORS];
	int					miProcessors;
	uint64				muiBurst;
	uint64				muiTime;
	int					miStopped;

public:
	void				Init(void);
	void				Kill(void);
	bool				AddProcessor(CHCP65* pcHCP65);
	int					NumProcessors(void) const;
	CHCP65*				GetProcessor(int iProcessor);
	CHCP65MainMemory*	GetMainMemory(void);
	void				SetBurst(uint64 uiBurst);
	uint64				GetBurst(void) const;

	void				Reset(void);
	uint64				Run(uint64 uiCycles);
	uint64				NumCycles(void) const;
	int					GetStoppedProcessor(void) const;
	bool				IsStopped(void) const;
};


#endif // __HCP65_MACHINE_H__
