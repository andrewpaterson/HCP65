#include "GraphicsBoard.h"


//////////////////////////////////////////////////////////////////////////
//
// The board enabled, its count's start and stop 0, its first offsets the
// plain copy's and the fill's (KernalDriver.h), and its registers the
// kernal's to give copies to: scaled ones, and with no Blitter Board the
// plain ones too.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalGraphicsBoard::Init(SKernalDevice* psDevice, uint16 uiSlot)
{
	volatile uint8*	puiLow;
	volatile uint8*	puiHigh;
	uint16			uiResult;
	uint16			i;

	uiResult = CKernalDriver::Init(psDevice, uiSlot);
	puiLow = mpuiRegisters + KERNAL_GRAPHICS_OFFSETS_LOW;
	puiHigh = mpuiRegisters + KERNAL_GRAPHICS_OFFSETS_HIGH;
	for (i = 0; i < KERNAL_MAIN_COPY_MOST; i++)
	{
		puiLow[i] = (uint8)i;
		puiHigh[i] = (uint8)(i >> 8);
	}
	for (i = KERNAL_GRAPHICS_ZERO_START; i < KERNAL_GRAPHICS_FREE_START; i++)
	{
		puiLow[i] = 0;
		puiHigh[i] = 0;
	}
	mpuiRegisters[GRAPHICS_FLAGS] = GRAPHICS_FLAG_ENABLE;
	mpuiRegisters[GRAPHICS_COUNT_START] = 0;
	mpuiRegisters[GRAPHICS_COUNT_START + 1] = 0;
	mpuiRegisters[GRAPHICS_COUNT_STOP] = 0;
	mpuiRegisters[GRAPHICS_COUNT_STOP + 1] = 0;
	gpuiKernalGraphics = mpuiRegisters;
	if (!gpuiKernalBlitter)
	{
		gpuiKernalBlitter = mpuiRegisters;
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CKernalGraphicsBoard::Kill(void)
{
	if (gpuiKernalBlitter == mpuiRegisters)
	{
		gpuiKernalBlitter = NULL;
	}
	gpuiKernalGraphics = NULL;
	mpuiRegisters[GRAPHICS_FLAGS] = 0;
	CKernalDriver::Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A process can't have the board.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalGraphicsBoard::OpenUnit(uint16 uiUnit)
{
	return KERNAL_DRIVER_NOT_SUPPORTED;
}


//The driver of the Graphics Board.
static CKernalGraphicsBoard	gacGraphicsBoards[GRAPHICS_BOARD_MAX_BOARDS];


//////////////////////////////////////////////////////////////////////////
//
// The kernal's loader calls it, once the driver is in place and its
// globals are constructed, for each board it drives: the driver of the
// uiIndex'th, NULL if there are too many.
//
//////////////////////////////////////////////////////////////////////////
extern "C" CKernalDriver* KernalCreateDriver(uint16 uiIndex)
{
	return (uiIndex < GRAPHICS_BOARD_MAX_BOARDS) ? &gacGraphicsBoards[uiIndex] : NULL;
}
