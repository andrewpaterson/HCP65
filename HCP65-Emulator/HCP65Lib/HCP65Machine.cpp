#include "HCP65.h"
#include "HCP65Machine.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Machine::Init(void)
{
	int		i;

	mcMain.Init();
	for (i = 0; i < HCP65_MAX_PROCESSORS; i++)
	{
		mapcProcessors[i] = NULL;
	}
	miProcessors = 0;
	muiBurst = HCP65_MACHINE_BURST;
	muiTime = 0;
	miStopped = -1;
}


//////////////////////////////////////////////////////////////////////////
//
// The processors go back to their own main memory: kill the machine before
// them.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Machine::Kill(void)
{
	int		i;

	for (i = 0; i < miProcessors; i++)
	{
		mapcProcessors[i]->SetMainMemory(NULL);
		mapcProcessors[i] = NULL;
	}
	miProcessors = 0;
	mcMain.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// pcHCP65 is the machine's next processor (the first is MPU0, whose
// sockets have the memory boards), and uses the machine's main memory.
// Its clock starts at the machine's time.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Machine::AddProcessor(CHCP65* pcHCP65)
{
	if ((miProcessors >= HCP65_MAX_PROCESSORS) || !mcMain.AddProcessor(pcHCP65))
	{
		return false;
	}
	mapcProcessors[miProcessors] = pcHCP65;
	miProcessors++;
	pcHCP65->SetMainMemory(&mcMain);
	if (pcHCP65->NumCycles() < muiTime)
	{
		pcHCP65->Idle(muiTime - pcHCP65->NumCycles());
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int CHCP65Machine::NumProcessors(void) const
{
	return miProcessors;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CHCP65* CHCP65Machine::GetProcessor(int iProcessor)
{
	if ((iProcessor < 0) || (iProcessor >= miProcessors))
	{
		return NULL;
	}
	return mapcProcessors[iProcessor];
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CHCP65MainMemory* CHCP65Machine::GetMainMemory(void)
{
	return &mcMain;
}


//////////////////////////////////////////////////////////////////////////
//
// Each processor's turn, in cycles; HCP65_MACHINE_INSTRUCTION is the exact
// mode.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Machine::SetBurst(uint64 uiBurst)
{
	muiBurst = (uiBurst == 0) ? HCP65_MACHINE_BURST : uiBurst;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65Machine::GetBurst(void) const
{
	return muiBurst;
}


//////////////////////////////////////////////////////////////////////////
//
// The system reset: main memory's Contention, and each processor (MPU0's
// Processor Full Device then holds the others in reset).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Machine::Reset(void)
{
	int		i;

	mcMain.Reset();
	for (i = 0; i < miProcessors; i++)
	{
		mapcProcessors[i]->Reset();
	}
	miStopped = -1;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs the processors for uiCycles of the machine's time, in turns, or
// until one ends its run early (GetStoppedProcessor).  Returns the time
// run.
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65Machine::Run(uint64 uiCycles)
{
	uint64	uiStart;
	uint64	uiEnd;
	uint64	uiBurstEnd;
	uint64	uiCycle;
	CHCP65*	pcHCP65;
	int		i;

	uiStart = muiTime;
	uiEnd = muiTime + uiCycles;
	miStopped = -1;
	while ((muiTime < uiEnd) && (miStopped < 0))
	{
		uiBurstEnd = muiTime + muiBurst;
		if (uiBurstEnd > uiEnd)
		{
			uiBurstEnd = uiEnd;
		}
		for (i = 0; i < miProcessors; i++)
		{
			pcHCP65 = mapcProcessors[i];
			uiCycle = pcHCP65->NumCycles();
			if (uiCycle >= uiBurstEnd)
			{
				continue;
			}
			if (pcHCP65->IsStopped())
			{
				pcHCP65->Idle(uiBurstEnd - uiCycle);
				continue;
			}
			pcHCP65->Run(uiBurstEnd - uiCycle);
			if (pcHCP65->IsRunEnded())
			{
				//Even by the burst's last instruction, which leaves none of the burst's cycles over.
				if (!pcHCP65->IsStopped() || pcHCP65->IsAtBreakpoint())
				{
					miStopped = i;
					break;
				}
				uiCycle = pcHCP65->NumCycles();
				if (uiCycle < uiBurstEnd)
				{
					pcHCP65->Idle(uiBurstEnd - uiCycle);
				}
			}
		}
		if (miStopped < 0)
		{
			muiTime = uiBurstEnd;
		}
	}
	return muiTime - uiStart;
}


//////////////////////////////////////////////////////////////////////////
//
// The machine's time: every processor has run to it, and some a little
// past.
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65Machine::NumCycles(void) const
{
	return muiTime;
}


//////////////////////////////////////////////////////////////////////////
//
// The processor whose run ended the last Run early (at a breakpoint, after
// a watched access or by StopRun), or -1.
//
//////////////////////////////////////////////////////////////////////////
int CHCP65Machine::GetStoppedProcessor(void) const
{
	return miStopped;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether no processor can run: each is stopped by STP or held in reset.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Machine::IsStopped(void) const
{
	int		i;

	for (i = 0; i < miProcessors; i++)
	{
		if (!mapcProcessors[i]->IsStopped() && !mapcProcessors[i]->IsHeldInReset())
		{
			return false;
		}
	}
	return true;
}
