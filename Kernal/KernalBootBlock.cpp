#include "KernalMemory.h"
#include "KernalProcessors.h"


//Where the boot block may be (KernalProcessors.h): the start of window 1, 2 or 3, or window 0's upper half, the order the
//memory boards are given windows (KernalMemory.cpp).
static const uint32	gauiKernalBootPlaces[] = { 0x400000, 0x800000, 0xC00000, (uint32)KERNAL_MAIN_MEMORY_BANK << 16 };


//////////////////////////////////////////////////////////////////////////
//
// Which processor this is, from its NMI state register: here, as the
// boot loader has it too.
//
//////////////////////////////////////////////////////////////////////////
__attribute__((noinline)) uint8 KernalProcessorNumber(void)
{
	return (uint8)(*(volatile uint8*)KERNAL_NMI_STATE_ADDRESS >> KERNAL_PROCESSOR_SHIFT);
}


//////////////////////////////////////////////////////////////////////////
//
// The bytes of psBlock's parts added up, a byte at a time into 16 bits.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalBootBlockSum(SKernalBootBlock* psBlock)
{
	const uint8*	puiByte;
	uint32			uiLeft;
	uint16			uiSum;
	uint16			i;

	uiSum = 0;
	for (i = 0; i < psBlock->uiNumParts; i++)
	{
		puiByte = (const uint8*)psBlock + psBlock->asParts[i].uiOffset;
		for (uiLeft = psBlock->asParts[i].uiSize; uiLeft > 0; uiLeft--)
		{
			uiSum = (uint16)(uiSum + *puiByte);
			puiByte++;
		}
	}
	return uiSum;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether psBlock's header is one MPU0's kernal wrote: the magic, two
// parts each within the block, and (bSum) their sum.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalIsBootBlock(SKernalBootBlock* psBlock, bool bSum)
{
	SKernalBootPart*	psPart;
	uint16				i;

	if ((psBlock->uiMagic != KERNAL_BOOT_BLOCK_MAGIC) || (psBlock->uiNumParts != KERNAL_BOOT_BLOCK_PARTS))
	{
		return false;
	}
	for (i = 0; i < KERNAL_BOOT_BLOCK_PARTS; i++)
	{
		psPart = &psBlock->asParts[i];
		if ((psPart->uiOffset < KERNAL_BOOT_BLOCK_HEADER) || (psPart->uiSize > ((uint32)KERNAL_BOOT_BLOCK_BANKS << 16)) ||
			(psPart->uiOffset + psPart->uiSize > ((uint32)KERNAL_BOOT_BLOCK_BANKS << 16)))
		{
			return false;
		}
	}
	return !bSum || (KernalBootBlockSum(psBlock) == psBlock->uiSum);
}


//////////////////////////////////////////////////////////////////////////
//
// The boot block MPU0 left in main memory for the satellites, NULL if
// there isn't one where it may be.  bSum checks its parts' bytes too:
// the boot loader does, before it copies them; the kernal it started
// needn't again.
//
//////////////////////////////////////////////////////////////////////////
SKernalBootBlock* KernalFindBootBlock(bool bSum)
{
	SKernalBootBlock*	psBlock;
	uint16				i;

	for (i = 0; i < sizeof(gauiKernalBootPlaces) / sizeof(gauiKernalBootPlaces[0]); i++)
	{
		psBlock = (SKernalBootBlock*)gauiKernalBootPlaces[i];
		if (KernalIsBootBlock(psBlock, bSum))
		{
			return psBlock;
		}
	}
	return NULL;
}
