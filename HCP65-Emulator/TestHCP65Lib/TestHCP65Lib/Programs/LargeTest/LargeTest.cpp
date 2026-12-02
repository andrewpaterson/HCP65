//TestHCP65KernalLarge's program (TestHCP65Kernal.cpp), run by the kernal from Output/LargeCard.img as \large.exe on
//the Large machine (three Memory Boards).  It is about 5MB: 80 constant blocks of 61,442 bytes, which the linker places
//from bank 1 well past bank $40, where the maths tables were before they went to $FB0000.  It checks the kernal loaded
//all of it, that its heap starts at the first bank after it, that it can't map a bank of its own code, and that it can
//allocate 4MB more.  It exits with 0, or with what went wrong.
#include <stdlib.h>
#include "HCP65User.h"


#define LARGE_NUM_BLOCKS		80
#define LARGE_BLOCK_SIZE		61442		//A byte that numbers the block, 15 * 4096 of S16's, and the terminating 0.
#define LARGE_S16				"0123456789ABCDEF"
#define LARGE_S16_SUM			930			//The sum of its characters.
#define LARGE_S256				LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16 LARGE_S16
#define LARGE_S4K				LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256 LARGE_S256
#define LARGE_BLOCK(c)			c LARGE_S4K LARGE_S4K LARGE_S4K LARGE_S4K LARGE_S4K LARGE_S4K LARGE_S4K LARGE_S4K LARGE_S4K LARGE_S4K LARGE_S4K LARGE_S4K LARGE_S4K LARGE_S4K LARGE_S4K
#define LARGE_TABLES_WERE		0x400000	//Where a process saw the maths tables before.
#define LARGE_HEAP_SIZE			0x10000		//The UserHeapSize the test links it with.
#define LARGE_SMALL_BLOCKS		32			//malloc's: each a bank of its own.
#define LARGE_SMALL_SIZE		0xF000
#define LARGE_BIG_BLOCKS		2			//malloc32's: whole banks from the top of the heap.
#define LARGE_BIG_SIZE			0x100000

//The exit codes but 0.
#define LARGE_BLOCK_WRONG		1			//Plus the block's number: its bytes don't add up.
#define LARGE_NOT_PAST_TABLES	100			//The last block isn't past where the tables were.
#define LARGE_HEAP_BLOCK		101			//The heap block doesn't say the heap starts after the program.
#define LARGE_MAPPED_CODE		102			//Mapping a bank of its own code wasn't refused.
#define LARGE_HEAP_NOT_MAPPED	103			//The heap's first bank couldn't be mapped.
#define LARGE_NO_SMALL			110			//A malloc returned NULL, or a block outside the heap.
#define LARGE_NO_BIG			120			//A malloc32 returned NULL, or a block outside the heap.
#define LARGE_FREED_WRONG		130			//A block didn't hold what was written to it.


//The linker's: the end of the program.
extern "C" char	_end;


const char gaszBlock00[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x01");
const char gaszBlock01[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x02");
const char gaszBlock02[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x03");
const char gaszBlock03[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x04");
const char gaszBlock04[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x05");
const char gaszBlock05[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x06");
const char gaszBlock06[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x07");
const char gaszBlock07[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x08");
const char gaszBlock08[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x09");
const char gaszBlock09[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x0A");
const char gaszBlock10[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x0B");
const char gaszBlock11[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x0C");
const char gaszBlock12[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x0D");
const char gaszBlock13[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x0E");
const char gaszBlock14[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x0F");
const char gaszBlock15[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x10");
const char gaszBlock16[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x11");
const char gaszBlock17[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x12");
const char gaszBlock18[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x13");
const char gaszBlock19[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x14");
const char gaszBlock20[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x15");
const char gaszBlock21[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x16");
const char gaszBlock22[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x17");
const char gaszBlock23[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x18");
const char gaszBlock24[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x19");
const char gaszBlock25[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x1A");
const char gaszBlock26[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x1B");
const char gaszBlock27[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x1C");
const char gaszBlock28[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x1D");
const char gaszBlock29[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x1E");
const char gaszBlock30[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x1F");
const char gaszBlock31[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x20");
const char gaszBlock32[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x21");
const char gaszBlock33[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x22");
const char gaszBlock34[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x23");
const char gaszBlock35[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x24");
const char gaszBlock36[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x25");
const char gaszBlock37[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x26");
const char gaszBlock38[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x27");
const char gaszBlock39[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x28");
const char gaszBlock40[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x29");
const char gaszBlock41[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x2A");
const char gaszBlock42[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x2B");
const char gaszBlock43[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x2C");
const char gaszBlock44[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x2D");
const char gaszBlock45[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x2E");
const char gaszBlock46[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x2F");
const char gaszBlock47[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x30");
const char gaszBlock48[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x31");
const char gaszBlock49[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x32");
const char gaszBlock50[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x33");
const char gaszBlock51[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x34");
const char gaszBlock52[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x35");
const char gaszBlock53[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x36");
const char gaszBlock54[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x37");
const char gaszBlock55[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x38");
const char gaszBlock56[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x39");
const char gaszBlock57[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x3A");
const char gaszBlock58[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x3B");
const char gaszBlock59[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x3C");
const char gaszBlock60[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x3D");
const char gaszBlock61[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x3E");
const char gaszBlock62[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x3F");
const char gaszBlock63[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x40");
const char gaszBlock64[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x41");
const char gaszBlock65[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x42");
const char gaszBlock66[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x43");
const char gaszBlock67[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x44");
const char gaszBlock68[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x45");
const char gaszBlock69[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x46");
const char gaszBlock70[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x47");
const char gaszBlock71[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x48");
const char gaszBlock72[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x49");
const char gaszBlock73[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x4A");
const char gaszBlock74[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x4B");
const char gaszBlock75[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x4C");
const char gaszBlock76[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x4D");
const char gaszBlock77[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x4E");
const char gaszBlock78[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x4F");
const char gaszBlock79[LARGE_BLOCK_SIZE] = LARGE_BLOCK("\x50");

static const char* const gapszBlocks[LARGE_NUM_BLOCKS] =
{
	gaszBlock00, gaszBlock01, gaszBlock02, gaszBlock03, gaszBlock04, gaszBlock05, gaszBlock06, gaszBlock07,
	gaszBlock08, gaszBlock09, gaszBlock10, gaszBlock11, gaszBlock12, gaszBlock13, gaszBlock14, gaszBlock15,
	gaszBlock16, gaszBlock17, gaszBlock18, gaszBlock19, gaszBlock20, gaszBlock21, gaszBlock22, gaszBlock23,
	gaszBlock24, gaszBlock25, gaszBlock26, gaszBlock27, gaszBlock28, gaszBlock29, gaszBlock30, gaszBlock31,
	gaszBlock32, gaszBlock33, gaszBlock34, gaszBlock35, gaszBlock36, gaszBlock37, gaszBlock38, gaszBlock39,
	gaszBlock40, gaszBlock41, gaszBlock42, gaszBlock43, gaszBlock44, gaszBlock45, gaszBlock46, gaszBlock47,
	gaszBlock48, gaszBlock49, gaszBlock50, gaszBlock51, gaszBlock52, gaszBlock53, gaszBlock54, gaszBlock55,
	gaszBlock56, gaszBlock57, gaszBlock58, gaszBlock59, gaszBlock60, gaszBlock61, gaszBlock62, gaszBlock63,
	gaszBlock64, gaszBlock65, gaszBlock66, gaszBlock67, gaszBlock68, gaszBlock69, gaszBlock70, gaszBlock71,
	gaszBlock72, gaszBlock73, gaszBlock74, gaszBlock75, gaszBlock76, gaszBlock77, gaszBlock78, gaszBlock79
};


//////////////////////////////////////////////////////////////////////////
//
// 0 if every block's bytes add up, else LARGE_BLOCK_WRONG plus the first
// that doesn't.
//
//////////////////////////////////////////////////////////////////////////
static int LargeCheckBlocks(void)
{
	const unsigned char*	puc;
	unsigned long			ulSum;
	unsigned long			ulExpected;
	unsigned int			uiBlock;
	unsigned int			ui;

	for (uiBlock = 0; uiBlock < LARGE_NUM_BLOCKS; uiBlock++)
	{
		puc = (const unsigned char*)gapszBlocks[uiBlock];
		ulSum = 0;
		for (ui = 0; ui < LARGE_BLOCK_SIZE; ui++)
		{
			ulSum += puc[ui];
		}
		ulExpected = (unsigned long)(uiBlock + 1) + 15UL * 256UL * LARGE_S16_SUM;
		if ((ulSum != ulExpected) || (puc[0] != uiBlock + 1) || (puc[LARGE_BLOCK_SIZE - 1] != 0))
		{
			return LARGE_BLOCK_WRONG + (int)uiBlock;
		}
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// 0 if the heap block says the heap starts at the first bank after the
// program, with LARGE_HEAP_SIZE of it mapped, and the kernal maps the
// heap's banks but not the program's, else which check failed.
//
//////////////////////////////////////////////////////////////////////////
static int LargeCheckHeap(void)
{
	SKernalHeapInfo*	psHeap;
	unsigned long		ulStart;

	ulStart = ((unsigned long)&_end + KERNAL_HEAP_BANK_SIZE - 1) & ~(unsigned long)(KERNAL_HEAP_BANK_SIZE - 1);
	psHeap = (SKernalHeapInfo*)KERNAL_HEAP_INFO_ADDRESS;
	if ((ulStart <= KERNAL_HEAP_LOWEST_START) || (psHeap->uiMarker != KERNAL_HEAP_MARKER) || (psHeap->uiHeapStart != ulStart) ||
		(psHeap->uiHeapEnd != KERNAL_HEAP_END) || (psHeap->uiMemorySize != ulStart + LARGE_HEAP_SIZE))
	{
		return LARGE_HEAP_BLOCK;
	}
	if ((KernalMapBanks((void*)(ulStart - KERNAL_HEAP_BANK_SIZE), 1) != KERNAL_RESULT_BAD_ADDRESS) ||
		(KernalMapBanks((void*)LARGE_TABLES_WERE, 1) != KERNAL_RESULT_BAD_ADDRESS))
	{
		return LARGE_MAPPED_CODE;
	}
	if (KernalMapBanks((void*)ulStart, 1) != KERNAL_RESULT_SUCCESS)
	{
		return LARGE_HEAP_NOT_MAPPED;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// 0 if 4MB can be allocated in the heap, each block in it, holding what
// is written to it, and freed; else which went wrong.
//
//////////////////////////////////////////////////////////////////////////
static int LargeCheckMalloc(void)
{
	unsigned char*	apucSmall[LARGE_SMALL_BLOCKS];
	unsigned char*	apucBig[LARGE_BIG_BLOCKS];
	unsigned long	ulStart;
	unsigned int	ui;
	int				iResult;

	ulStart = ((SKernalHeapInfo*)KERNAL_HEAP_INFO_ADDRESS)->uiHeapStart;
	for (ui = 0; ui < LARGE_SMALL_BLOCKS; ui++)
	{
		apucSmall[ui] = (unsigned char*)malloc(LARGE_SMALL_SIZE);
		if ((apucSmall[ui] == NULL) || ((unsigned long)apucSmall[ui] < ulStart) || ((unsigned long)apucSmall[ui] >= KERNAL_HEAP_END))
		{
			return LARGE_NO_SMALL;
		}
		apucSmall[ui][0] = (unsigned char)ui;
		apucSmall[ui][LARGE_SMALL_SIZE - 1] = (unsigned char)~ui;
	}
	for (ui = 0; ui < LARGE_BIG_BLOCKS; ui++)
	{
		apucBig[ui] = (unsigned char*)malloc32(LARGE_BIG_SIZE);
		if ((apucBig[ui] == NULL) || ((unsigned long)apucBig[ui] < ulStart) || ((unsigned long)apucBig[ui] + LARGE_BIG_SIZE > KERNAL_HEAP_END))
		{
			return LARGE_NO_BIG;
		}
		apucBig[ui][0] = (unsigned char)(0x80 + ui);
		apucBig[ui][LARGE_BIG_SIZE - 1] = (unsigned char)(0x90 + ui);
	}

	iResult = 0;
	for (ui = 0; ui < LARGE_SMALL_BLOCKS; ui++)
	{
		if ((apucSmall[ui][0] != (unsigned char)ui) || (apucSmall[ui][LARGE_SMALL_SIZE - 1] != (unsigned char)~ui))
		{
			iResult = LARGE_FREED_WRONG;
		}
		free(apucSmall[ui]);
	}
	for (ui = 0; ui < LARGE_BIG_BLOCKS; ui++)
	{
		if ((apucBig[ui][0] != (unsigned char)(0x80 + ui)) || (apucBig[ui][LARGE_BIG_SIZE - 1] != (unsigned char)(0x90 + ui)))
		{
			iResult = LARGE_FREED_WRONG;
		}
		free(apucBig[ui]);
	}
	return iResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	int	iResult;

	if ((unsigned long)gapszBlocks[LARGE_NUM_BLOCKS - 1] < LARGE_TABLES_WERE)
	{
		return LARGE_NOT_PAST_TABLES;
	}
	iResult = LargeCheckBlocks();
	if (iResult == 0)
	{
		iResult = LargeCheckHeap();
	}
	if (iResult == 0)
	{
		iResult = LargeCheckMalloc();
	}
	return iResult;
}
