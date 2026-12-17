#include <string.h>
#include "HCP65User.h"


//////////////////////////////////////////////////////////////////////////
//
// The screen call uiCall with uiValue, the program's memory at pvAddress
// and, for pixels, uiOffset and uiLength.
//
//////////////////////////////////////////////////////////////////////////
static uint16 UserScreenCall(uint16 uiCall, uint16 uiValue, const void* pvAddress, uint32 uiOffset, uint32 uiLength, uint32* puiResult)
{
	SKernalScreenCall	sCall;
	uint16				uiResult;

	sCall.uiCall = uiCall;
	sCall.uiValue = uiValue;
	sCall.uiOffset = uiOffset;
	sCall.uiAddress = (uint32)pvAddress;
	sCall.uiLength = uiLength;
	sCall.uiResult = 0;
	uiResult = KernalScreenCall(&sCall);
	if (puiResult)
	{
		*puiResult = sCall.uiResult;
	}
	return uiResult;
}


extern "C" uint16 KernalScreenSetMode(uint16 uiMode)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_SET_MODE, uiMode, NULL, 0, 0, NULL);
}


extern "C" uint16 KernalScreenSetText(void)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_SET_TEXT, 0, NULL, 0, 0, NULL);
}


extern "C" uint16 KernalScreenAddImage(const void* pvPixels, uint16 uiWidth, uint16 uiHeight, uint16 uiFlags, uint16 uiPalette, uint16* puiImage)
{
	uint32	uiImage;
	uint16	uiResult;

	uiImage = 0;
	uiResult = UserScreenCall(KERNAL_SCREEN_CALL_ADD_IMAGE, uiPalette, pvPixels, (uint32)uiWidth | ((uint32)uiHeight << 16), uiFlags, &uiImage);
	*puiImage = (uint16)uiImage;
	return uiResult;
}


extern "C" uint16 KernalScreenRemoveImage(uint16 uiImage, void** ppvPixels)
{
	uint32	uiPixels;
	uint16	uiResult;

	uiPixels = 0;
	uiResult = UserScreenCall(KERNAL_SCREEN_CALL_REMOVE_IMAGE, uiImage, NULL, 0, 0, &uiPixels);
	if (ppvPixels)
	{
		*ppvPixels = (uiResult == KERNAL_DEVICE_SUCCESS) ? (void*)uiPixels : NULL;
	}
	return uiResult;
}


extern "C" uint16 KernalScreenGetSize(uint16* puiWidth, uint16* puiHeight)
{
	uint32	uiSize;
	uint16	uiResult;

	uiResult = UserScreenCall(KERNAL_SCREEN_CALL_GET_SIZE, 0, NULL, 0, 0, &uiSize);
	*puiWidth = (uint16)uiSize;
	*puiHeight = (uint16)(uiSize >> 16);
	return uiResult;
}


extern "C" uint16 KernalScreenBlit(const SKernalBlit* psBlit)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_BLIT, 0, psBlit, 0, 0, NULL);
}


extern "C" uint16 KernalScreenFlip(void)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_FLIP, 0, NULL, 0, 0, NULL);
}


extern "C" uint16 KernalScreenWaitBlank(uint16 uiTicks)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_WAIT_BLANK, uiTicks, NULL, 0, 0, NULL);
}


extern "C" uint16 KernalScreenSetColours(uint16 uiPalette, const void* pvPalette)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_SET_COLOURS, uiPalette, pvPalette, 0, 0, NULL);
}


extern "C" uint16 KernalScreenSetPalette(uint16 uiPalette)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_SET_PALETTE, uiPalette, NULL, 0, 0, NULL);
}


extern "C" uint16 KernalScreenWrite(uint32 uiOffset, const void* pvSource, uint32 uiLength)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_WRITE, 0, pvSource, uiOffset, uiLength, NULL);
}


extern "C" uint16 KernalScreenRead(uint32 uiOffset, void* pvDest, uint32 uiLength)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_READ, 0, pvDest, uiOffset, uiLength, NULL);
}


extern "C" uint16 KernalScreenRequestPalette(uint16* puiPalette)
{
	uint32	uiPalette;
	uint16	uiResult;

	uiPalette = 0;
	uiResult = UserScreenCall(KERNAL_SCREEN_CALL_REQUEST_PALETTE, 0, NULL, 0, 0, &uiPalette);
	*puiPalette = (uint16)uiPalette;
	return uiResult;
}


extern "C" uint16 KernalScreenReleasePalette(uint16 uiPalette)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_RELEASE_PALETTE, uiPalette, NULL, 0, 0, NULL);
}


extern "C" uint16 KernalScreenStartDirect(void)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_SET_DIRECT, 1, NULL, 0, 0, NULL);
}


extern "C" uint16 KernalScreenStopDirect(void)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_SET_DIRECT, 0, NULL, 0, 0, NULL);
}


extern "C" uint16 KernalScreenWriteNumbers(uint32 uiOffset, const void* pvSource, uint32 uiLength)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_WRITE_NUMBERS, 0, pvSource, uiOffset, uiLength, NULL);
}


extern "C" uint16 KernalScreenReadNumbers(uint32 uiOffset, void* pvDest, uint32 uiLength)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_READ_NUMBERS, 0, pvDest, uiOffset, uiLength, NULL);
}


extern "C" uint16 KernalScreenFill(int16 iX, int16 iY, uint16 uiWidth, uint16 uiHeight, uint16 uiPixel, bool bDirect)
{
	SKernalBlit	sBlit;

	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = uiPixel;
	sBlit.iX = iX;
	sBlit.iY = iY;
	sBlit.uiWidth = uiWidth;
	sBlit.uiHeight = uiHeight;
	sBlit.uiFlags = bDirect ? (KERNAL_BLIT_FILL | KERNAL_BLIT_DIRECT) : KERNAL_BLIT_FILL;
	return KernalScreenBlit(&sBlit);
}


extern "C" uint16 KernalScreenCopyMemory(void* pvDest, const void* pvSource, uint32 uiLength)
{
	SKernalBlit	sBlit;

	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = (uint32)pvSource;
	sBlit.uiSpans = (uint32)pvDest;
	sBlit.uiSize = uiLength;
	sBlit.uiFlags = KERNAL_BLIT_MEMORY;
	return KernalScreenBlit(&sBlit);
}


extern "C" uint16 KernalScreenFillMemory(void* pvDest, uint8 uiValue, uint32 uiLength)
{
	SKernalBlit	sBlit;

	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = uiValue;
	sBlit.uiSpans = (uint32)pvDest;
	sBlit.uiSize = uiLength;
	sBlit.uiFlags = KERNAL_BLIT_MEMORY | KERNAL_BLIT_FILL;
	return KernalScreenBlit(&sBlit);
}


extern "C" uint16 KernalScreenStartPointer(void)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_START_POINTER, 0, NULL, 0, 0, NULL);
}


extern "C" uint16 KernalScreenGetPointer(int16* piX, int16* piY)
{
	uint32	uiPlace;
	uint16	uiResult;

	uiPlace = 0;
	uiResult = UserScreenCall(KERNAL_SCREEN_CALL_GET_POINTER, 0, NULL, 0, 0, &uiPlace);
	*piX = (int16)uiPlace;
	*piY = (int16)(uiPlace >> 16);
	return uiResult;
}


extern "C" uint16 KernalScreenReadPointer(SKernalPointerEvent* psEvents, uint16 uiMax, uint16* puiRead)
{
	uint32	uiRead;
	uint16	uiResult;

	uiRead = 0;
	uiResult = UserScreenCall(KERNAL_SCREEN_CALL_READ_POINTER, 0, psEvents, 0, uiMax, &uiRead);
	*puiRead = (uint16)uiRead;
	return uiResult;
}


extern "C" uint16 KernalScreenShowPointer(bool bShow)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_SHOW_POINTER, bShow ? 1 : 0, NULL, 0, 0, NULL);
}


extern "C" uint16 KernalScreenSetPointerImage(uint16 uiImage, uint8 uiSpotX, uint8 uiSpotY)
{
	return UserScreenCall(KERNAL_SCREEN_CALL_SET_POINTER_IMAGE, uiImage, NULL, (uint32)uiSpotX | ((uint32)uiSpotY << 8), 0, NULL);
}
