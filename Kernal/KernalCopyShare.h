#ifndef __KERNAL_COPY_SHARE_H__
#define __KERNAL_COPY_SHARE_H__
#include "BaseLib/PrimitiveTypes.h"
#include "KernalDriver.h"


//Mainboard Full's Blitter and Graphics Boards as one pool (BlitterSharingPlan.txt part A).  Each processor's boards copy
//in its own slot of the main memory clock, so three can copy at once.  MPU0 makes the copies there are (a satellite's
//programs' calls for them come to it): it splits a large one into jobs, gives them to the satellites that have a board,
//makes some itself and waits for all of them before it answers.  A satellite makes a job in its NMI handler
//(KernalNmiCopies.asm), whatever it was running.
//
//Jobs go through a ring in main memory for each direction between each pair of processors, only MPU0's to each satellite
//used.  Every member has one writer: the processor that asks writes uiWrite and uiTaken, the one that copies uiBegun and
//uiDone.  uiWrite and uiDone count every job.
//
//A satellite whose ring hasn't moved for KERNAL_COPY_TICKS has stopped, or its board has.  MPU0 takes its jobs back,
//makes them itself and gives it no more.  One it had begun can't be taken back, so the satellite is held in reset first,
//and its programs end (KernalLoseSatellites).
//
//The rule this rests on: only that handler ever starts a satellite's board.  Nothing can be half way through the board's
//registers when a job comes, and the handler's own reads of main memory never meet a copy.  A copy started anywhere
//else on a satellite must have NMIs masked round it.
//Design page: Docs/hcp65/design/kernal.md
#define KERNAL_COPY_JOBS				4			//A ring's, a power of 2.
#define KERNAL_COPY_JOBS_GIVEN			2			//As many as a satellite is given at a time: one to make and the next.
#define KERNAL_COPY_JOB_SIZE			32
#define KERNAL_COPY_ROW_BYTES			80			//A row's own cost, as the bytes a board copies in the time.
#define KERNAL_COPY_JOB_COUNT			2048		//The most bytes in a job: as long as its processor's boards can wait.
#define KERNAL_COPY_JOB_BYTES			(KERNAL_COPY_JOB_COUNT + KERNAL_COPY_ROW_BYTES)		//One row of them.
#define KERNAL_COPY_JOB_MOST_ROWS		(KERNAL_COPY_JOB_BYTES / (KERNAL_COPY_ROW_BYTES + 1))	//Of one byte.
#define KERNAL_COPY_JOB_MOST_COUNT		(65535 / KERNAL_COPY_JOB_MOST_ROWS - KERNAL_COPY_ROW_BYTES)	//So many rows of it are 16 bits.
#define KERNAL_COPY_SHARE_LEAST			512			//A shorter copy is made by MPU0: giving it away takes as long.
#define KERNAL_COPY_OFFSETS				240			//The most offsets in a job, an even number: they take no longer than a copy.
#define KERNAL_COPY_LOOKS				256			//A ring looked at this often and not moved: the satellite is signalled again.
#define KERNAL_COPY_TICKS				26			//A tenth of a second: many times what its jobs take.
#define KERNAL_COPY_BEGUN_TICKS			2			//At least one whole tick, in which a job that was begun is done.

//The NMI handler's direct page for its copies, after the NMIs' own (KernalProcessors.h's KERNAL_NMI_PAGE): one is enough,
//as NMIs are masked while it makes a job.
#define KERNAL_NMI_COPIES_PAGE			0xC140
#define KERNAL_NMI_COPIES_QUEUE			8			//+8: the ring from MPU0 to this processor.
#define KERNAL_NMI_COPIES_BLITTER		12			//+12: gpuiKernalBlitter,
#define KERNAL_NMI_COPIES_GRAPHICS		16			//+16: and gpuiKernalGraphics.

//SKernalShared's auiCopies: what a processor's boards can copy, 0 if it has none.
#define KERNAL_COPIES_PLAIN				0x01
#define KERNAL_COPIES_SCALED			0x02		//It has a Graphics Board.


//At most KERNAL_COPY_JOB_COUNT bytes, the rows' own cost counted as bytes (KERNAL_COPY_ROW_BYTES), as a satellite takes no
//interrupt while it makes it: 0.17ms of the 0.69ms its UART Board can wait at 115,200 baud.  The rest is for the kernal's
//own calls, with interrupts off for up to 0.44ms: a job twice as long lost bytes.  A longer row is a job by itself (the
//drivers have none).  The rows are all in the source's bank.
//
//Plain rows' members from uiSourceStep on aren't written, as every job has to be copied twice.
//
//With uiRows 0 the job is offsets for the Graphics Board: uiCount of them (an even number) from count uiStart, their low
//bytes at puiSource and their high bytes uiSourceStride after them.
struct SKernalCopyJob
{
	SKernalCopyRows		sRows;
	uint8				auiUnused[KERNAL_COPY_JOB_SIZE - sizeof(SKernalCopyRows)];
};


//The members' offsets are KernalNmiCopies.asm's too.
struct SKernalCopyQueue
{
	volatile uint8	uiWrite;		//+0
	volatile uint8	uiTaken;		//+1: not 0: the jobs not begun are taken back, and no more will come.
	volatile uint8	uiBegun;		//+2: uiDone, or one more while a job is being made.
	volatile uint8	uiDone;			//+3
	uint8			auiUnused[4];
	SKernalCopyJob	asJobs[KERNAL_COPY_JOBS];	//+8
};


extern "C" uint8	gbKernalCopies;			//A satellite: it has a board, and its handler looks at its ring.
extern uint8		guiKernalCopiers;		//MPU0: bit n is set if MPUn has a board to give plain jobs to,
extern uint8		guiKernalScalers;		//and if it has a Graphics Board.

void	KernalSetCopies(void);				//A satellite, once a driver is loaded: what its boards can copy.
void	KernalFindCopiers(void);			//MPU0, once a satellite's driver is loaded.


#endif // __KERNAL_COPY_SHARE_H__
