#include <string.h>
#include "User/HCP65User.h"
#include "User/HCP65VideoBoard.h"
#include "User/HCP65PS2Board.h"
#include "User/HCP65SFT.h"
#include "KernalProcess.h"
#include "KernalConsole.h"
#include "KernalScheduler.h"
#include "KernalDebug.h"
#include "KernalScreen.h"


#define KERNAL_SCREEN_CALL_RESULT	16		//SKernalScreenCall's uiResult.
#define KERNAL_SCREEN_MOST_EVENTS	32		//A pointer read's, as many as the driver keeps.


//The screen's values (HCP65User.h's, for programs) are the Video Board's (HCP65VideoBoard.h's), passed to it unchanged.
static_assert(KERNAL_SCREEN_640_480 == VIDEO_MODE_640_480, "KERNAL_SCREEN_640_480");
static_assert(KERNAL_SCREEN_800_600 == VIDEO_MODE_800_600, "KERNAL_SCREEN_800_600");
static_assert(KERNAL_SCREEN_1024_768 == VIDEO_MODE_1024_768, "KERNAL_SCREEN_1024_768");
static_assert(KERNAL_SCREEN_320_240 == VIDEO_MODE_320_240, "KERNAL_SCREEN_320_240");
static_assert(KERNAL_SCREEN_NUM_MODES == VIDEO_NUM_MODES, "KERNAL_SCREEN_NUM_MODES");
static_assert(KERNAL_SCREEN_NUM_PALETTES == VIDEO_BOARD_NUM_PALETTES, "KERNAL_SCREEN_NUM_PALETTES");
static_assert(KERNAL_SCREEN_DIRECT_PALETTE == VIDEO_DIRECT_FIRST_PALETTE, "KERNAL_SCREEN_DIRECT_PALETTE");
static_assert(KERNAL_SCREEN_PIXEL(31, 0, 0) == VIDEO_DIRECT_PIXEL(31, 0, 0), "KERNAL_SCREEN_PIXEL's red");
static_assert(KERNAL_SCREEN_PIXEL(0, 31, 0) == VIDEO_DIRECT_PIXEL(0, 31, 0), "KERNAL_SCREEN_PIXEL's green");
static_assert(KERNAL_SCREEN_PIXEL(0, 0, 27) == VIDEO_DIRECT_PIXEL(0, 0, 27), "KERNAL_SCREEN_PIXEL's blue");
static_assert(KERNAL_SCREEN_RGB(255, 128, 255) == VIDEO_DIRECT_RGB(255, 128, 255), "KERNAL_SCREEN_RGB");
static_assert(KERNAL_SCREEN_RGB(7, 9, 10) == VIDEO_DIRECT_RGB(7, 9, 10), "KERNAL_SCREEN_RGB's levels below");


CKernalScreen	gcKernalScreen;
SKernalImage	gasKernalScreenImages[KERNAL_SCREEN_MAX_IMAGES];


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CKernalScreen::Init(void)
{
	mpcVideo = NULL;
	muiProcess = 0;
	muiPalette = 0;
	mpcPointer = NULL;
	muiPointerPlace = 0;
	mbPointerStarted = false;
	memset(gasKernalScreenImages, 0, sizeof(gasKernalScreenImages));
}


//////////////////////////////////////////////////////////////////////////
//
// Opens a unit of the first board of a kind, as the console.
//
//////////////////////////////////////////////////////////////////////////
static uint16 KernalOpenBoard(const char* szManufacturer, const char* szName, uint16 uiUnit, CKernalDriver** ppcDriver)
{
	*ppcDriver = KernalFindDriver(szManufacturer, szName, 0);
	if (!*ppcDriver)
	{
		return KERNAL_DEVICE_NOT_FOUND;
	}
	return (*ppcDriver)->Open(uiUnit, KERNAL_CONSOLE_OWNER);
}


//////////////////////////////////////////////////////////////////////////
//
// The running process has the picture, in uiMode: the Video Board is
// taken if it isn't already, and the console stops drawing.  Palette 0,
// which the driver has made the window palette again, is the one set.
// The pointer stays in the picture; its events go if the picture was
// another's, or the text's.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalScreen::SetMode(uint16 uiMode)
{
	CKernalDriver*	pcVideo;
	uint16			uiResult;
	uint32			uiCount;

	if (muiProcess && (muiProcess != KernalCallerOwner(KernalCallerID())))
	{
		return KERNAL_DEVICE_IN_USE;
	}
	if (uiMode >= KERNAL_SCREEN_NUM_MODES)
	{
		return KERNAL_DEVICE_BAD_ARGUMENT;
	}

	pcVideo = mpcVideo;
	if (!pcVideo)
	{
		uiResult = KernalOpenBoard(VIDEO_BOARD_MANUFACTURER, VIDEO_BOARD_NAME, VIDEO_BOARD_PIXELS, &pcVideo);
		if (uiResult != KERNAL_DRIVER_SUCCESS)
		{
			return uiResult;
		}
	}

	if (!muiProcess)
	{
		HidePointer(pcVideo);
		if (mpcPointer)
		{
			mpcPointer->Control(PS2_BOARD_PORT_2, PS2_BOARD_FLUSH, 0, &uiCount);
		}
	}
	gcKernalConsole.SetGraphics(true);
	uiResult = pcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_SET_MODE, uiMode, NULL);
	if (uiResult == KERNAL_DRIVER_SUCCESS)
	{
		uiResult = pcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_SET_PALETTE, 0, NULL);
	}
	muiPalette = 0;
	mpcVideo = pcVideo;
	muiProcess = KernalCallerOwner(KernalCallerID());
	if (uiResult != KERNAL_DRIVER_SUCCESS)
	{
		EndGraphics();
		return uiResult;
	}
	SetPointerBounds();
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// No process has the picture: the console's text is back on it, or the
// board is off if the console isn't on it (either way the driver frees
// the process's palettes and ends direct colour); and the screen lets it
// go.  The pointer is hidden and its events go.
//
//////////////////////////////////////////////////////////////////////////
void CKernalScreen::EndGraphics(void)
{
	uint32	uiCount;

	HidePointer(mpcVideo);
	if (mpcPointer)
	{
		mpcPointer->Control(PS2_BOARD_PORT_2, PS2_BOARD_FLUSH, 0, &uiCount);
	}
	if (!gcKernalConsole.IsVideo())
	{
		mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_OFF, 0, NULL);
	}
	mpcVideo->Close(VIDEO_BOARD_PIXELS, KERNAL_CONSOLE_OWNER);
	mpcVideo = NULL;
	muiProcess = 0;
	gcKernalConsole.SetGraphics(false);
}


//////////////////////////////////////////////////////////////////////////
//
// Palette uiPalette's colours from the running process's SFT palette
// record: its uiCount reds, then greens, then blues at its uiFirst on.
// The process must hold the palette.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalScreen::SetColours(uint16 uiPalette, uint32 uiUserAddress)
{
	SSFTPalette	sPalette;
	uint32		uiColours;
	uint32		uiAt;
	uint32		uiDone;
	uint32		uiHolder;
	uint16		uiResult;

	if ((uiPalette >= VIDEO_BOARD_NUM_PALETTES) || !KernalCopyFromUser((uint8*)&sPalette, uiUserAddress, sizeof(SSFTPalette)) ||
		(sPalette.uiMagic != SFT_MAGIC) || (sPalette.uiVersion != SFT_VERSION) || (sPalette.uiType != SFT_TYPE_PALETTE) || (sPalette.uiCount == 0) ||
		((uint32)sPalette.uiFirst + sPalette.uiCount > SFT_PALETTE_COLOURS))
	{
		return KERNAL_DEVICE_BAD_ARGUMENT;
	}
	mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_GET_PALETTE_HOLDER, uiPalette, &uiHolder);
	if (uiHolder != muiProcess)
	{
		return KERNAL_DEVICE_BAD_HANDLE;
	}
	uiColours = uiUserAddress + sizeof(SSFTPalette);
	uiAt = (uint32)uiPalette * 256 + sPalette.uiFirst;
	uiDone = 0;
	uiResult = mpcVideo->Write(VIDEO_BOARD_PALETTES, uiAt, uiColours, sPalette.uiCount, &uiDone);
	if (uiResult == KERNAL_DRIVER_SUCCESS)
	{
		uiResult = mpcVideo->Write(VIDEO_BOARD_PALETTES, VIDEO_BOARD_GREEN + uiAt, uiColours + sPalette.uiCount, sPalette.uiCount, &uiDone);
	}
	if (uiResult == KERNAL_DRIVER_SUCCESS)
	{
		uiResult = mpcVideo->Write(VIDEO_BOARD_PALETTES, VIDEO_BOARD_BLUE + uiAt, uiColours + 2 * (uint32)sPalette.uiCount, sPalette.uiCount, &uiDone);
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// A handle to the running process's image of uiSize's width (its low
// word) by height at uiPixels, written to the process's uiUserResult.
// The image must be in memory the process has, every bank of it.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalScreen::AddImage(uint32 uiPixels, uint32 uiSize, uint16 uiFlags, uint16 uiPalette, uint32 uiUserResult)
{
	SKernalImage*	psImage;
	uint32			uiBytes;
	uint32			uiAt;
	uint32			uiInBank;
	uint32			uiHandle;
	uint16			uiWidth;
	uint16			uiHeight;
	uint16			i;

	uiWidth = (uint16)uiSize;
	uiHeight = (uint16)(uiSize >> 16);
	if ((uiWidth == 0) || (uiHeight == 0) || (uiFlags & ~(KERNAL_IMAGE_TRANSPARENT | KERNAL_IMAGE_DIRECT)) ||
		((uiPalette >= KERNAL_SCREEN_NUM_PALETTES) && (uiPalette != KERNAL_SCREEN_NO_PALETTE)))
	{
		return KERNAL_DEVICE_BAD_ARGUMENT;
	}
	uiBytes = (uint32)uiWidth * uiHeight;
	if (uiFlags & KERNAL_IMAGE_DIRECT)
	{
		uiBytes <<= 1;		//Two planes.
	}
	for (uiAt = uiPixels; uiAt - uiPixels < uiBytes; uiAt += uiInBank)
	{
		if (!KernalUserMapped(uiAt, &uiInBank))
		{
			return KERNAL_DEVICE_BAD_ARGUMENT;
		}
	}

	for (i = 0; i < KERNAL_SCREEN_MAX_IMAGES; i++)
	{
		psImage = &gasKernalScreenImages[i];
		if (psImage->uiProcess == KERNAL_DRIVER_NO_OWNER)
		{
			psImage->uiGeneration = (uint16)((psImage->uiGeneration % KERNAL_SCREEN_MAX_GENERATION) + 1);
			psImage->uiProcess = KernalCallerOwner(KernalCallerID());
			psImage->uiPalette = (uint8)uiPalette;
			psImage->uiPixels = uiPixels;
			psImage->uiWidth = uiWidth;
			psImage->uiHeight = uiHeight;
			psImage->uiFlags = uiFlags;
			uiHandle = i | ((uint32)psImage->uiGeneration << KERNAL_SCREEN_IMAGE_BITS);
			KernalCopyToUser(uiUserResult, (uint8*)&uiHandle, sizeof(uint32));
			return KERNAL_DEVICE_SUCCESS;
		}
	}
	return KERNAL_DEVICE_NO_HANDLES;
}


//////////////////////////////////////////////////////////////////////////
//
// The running process's image whose handle is uiImage, NULL if there
// isn't one.
//
//////////////////////////////////////////////////////////////////////////
SKernalImage* CKernalScreen::FindImage(uint32 uiImage)
{
	SKernalImage*	psImage;

	if (uiImage > 0xFFFF)
	{
		return NULL;
	}
	psImage = &gasKernalScreenImages[uiImage & KERNAL_SCREEN_IMAGE_INDEX];
	if ((psImage->uiProcess == KERNAL_DRIVER_NO_OWNER) || (psImage->uiProcess != KernalCallerOwner(KernalCallerID())) ||
		(psImage->uiGeneration != (uint16)(uiImage >> KERNAL_SCREEN_IMAGE_BITS)))
	{
		return NULL;
	}
	return psImage;
}


//////////////////////////////////////////////////////////////////////////
//
// The handle uiImage goes, and where its image is is written to the
// process's uiUserResult.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalScreen::RemoveImage(uint16 uiImage, uint32 uiUserResult)
{
	SKernalImage*	psImage;

	psImage = FindImage(uiImage);
	if (!psImage)
	{
		return KERNAL_DEVICE_BAD_HANDLE;
	}
	psImage->uiProcess = KERNAL_DRIVER_NO_OWNER;
	KernalCopyToUser(uiUserResult, (uint8*)&psImage->uiPixels, sizeof(uint32));
	return KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// A blit of an image by its handle, with the image's palette if it has
// one and the palette set put back after.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalScreen::BlitImage(const SKernalBlit* psBlit)
{
	SKernalImage*	psImage;
	uint16			uiResult;
	bool			bPalette;

	psImage = FindImage(psBlit->uiImage);
	if (!psImage)
	{
		return KERNAL_DEVICE_BAD_HANDLE;
	}
	bPalette = (psImage->uiPalette != KERNAL_SCREEN_NO_PALETTE) && (psImage->uiPalette != muiPalette);
	if (bPalette)
	{
		mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_SET_PALETTE, psImage->uiPalette, NULL);
	}
	uiResult = mpcVideo->BlitImage(VIDEO_BOARD_PIXELS, psBlit, psImage);
	if (bPalette)
	{
		mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_SET_PALETTE, muiPalette, NULL);
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer started, if it isn't: MPU0's PS2 Board's port 2 taken for
// good and its mouse started for its events.  The port is let go if the
// mouse doesn't start.  The kernal calls it at boot, before any program
// runs, so that no program waits for the mouse's answers (a satellite's
// would hold up the other's calls to MPU0); the place is the driver's
// own, the middle of 640 by 480, until a mode sets the bounds.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalScreen::TakePointer(void)
{
	CKernalDriver*	pcPS2;
	uint32			uiPacketSize;
	uint16			uiResult;

	if (mpcPointer)
	{
		return KERNAL_DEVICE_SUCCESS;
	}
	uiResult = KernalOpenBoard(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, PS2_BOARD_PORT_2, &pcPS2);
	if (uiResult != KERNAL_DRIVER_SUCCESS)
	{
		return uiResult;
	}
	uiResult = pcPS2->Control(PS2_BOARD_PORT_2, PS2_BOARD_START_MOUSE, PS2_BOARD_MOUSE_EVENTS, &uiPacketSize);
	if (uiResult != KERNAL_DRIVER_SUCCESS)
	{
		pcPS2->Close(PS2_BOARD_PORT_2, KERNAL_CONSOLE_OWNER);
		return uiResult;
	}
	mpcPointer = pcPS2;
	mpcPointer->Control(PS2_BOARD_PORT_2, PS2_BOARD_GET_MOUSE_PLACE_ADDRESS, 0, &muiPointerPlace);
	TellPointer(false);
	return KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// KernalScreenStartPointer: the pointer started, if boot didn't find the
// mouse, and the first time put in the picture's bounds and its middle;
// its calls work from then on.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalScreen::StartPointer(void)
{
	uint32	uiSize;
	uint16	uiResult;

	uiResult = TakePointer();
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	if (!mbPointerStarted)
	{
		uiSize = SetPointerBounds();
		mpcPointer->Control(PS2_BOARD_PORT_2, PS2_BOARD_SET_MOUSE_PLACE, (uiSize >> 1) & 0x7FFF7FFF, NULL);
		mbPointerStarted = true;
	}
	return KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer kept in the picture, if it is started, and drawn by the
// Video driver where the PS2 driver keeps it.  Returns the picture's
// width, and its height in the high word.
//
//////////////////////////////////////////////////////////////////////////
uint32 CKernalScreen::SetPointerBounds(void)
{
	uint32	uiWidth;
	uint32	uiHeight;
	uint32	uiPlace;

	uiWidth = 0;
	uiHeight = 0;
	mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_GET_WIDTH, 0, &uiWidth);
	mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_GET_HEIGHT, 0, &uiHeight);
	if (mpcPointer)
	{
		mpcPointer->Control(PS2_BOARD_PORT_2, PS2_BOARD_SET_MOUSE_BOUNDS, uiWidth | (uiHeight << 16), NULL);
		mpcPointer->Control(PS2_BOARD_PORT_2, PS2_BOARD_GET_MOUSE_PLACE_ADDRESS, 0, &uiPlace);
		mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_SET_POINTER_PLACE, uiPlace, NULL);
		muiPointerPlace = uiPlace;
	}
	return uiWidth | (uiHeight << 16);
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer hidden, and the arrow again, as the picture changes hands
// or goes back to text.
//
//////////////////////////////////////////////////////////////////////////
void CKernalScreen::HidePointer(CKernalDriver* pcVideo)
{
	pcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_SHOW_POINTER, 0, NULL);
	pcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_SET_POINTER_IMAGE, 0, NULL);
	TellPointer(false);
}


//////////////////////////////////////////////////////////////////////////
//
// The debug port told where the started pointer's place is kept and
// whether it is shown (an emulator keeps a shown one under the host's
// pointer).  A real HCP65 hears nothing.
//
//////////////////////////////////////////////////////////////////////////
void CKernalScreen::TellPointer(bool bShown)
{
	if (mpcPointer)
	{
		KernalDebugPointer(muiPointerPlace, bShown);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer's image is the process's uiImage, its hot spot at x the
// low byte of uiSpot and y the next, or the arrow for 0 (uiSpot
// ignored).
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalScreen::SetPointerImage(uint16 uiImage, uint32 uiSpot)
{
	SKernalImage*	psImage;
	uint16			uiResult;

	if (uiImage == 0)
	{
		return mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_SET_POINTER_IMAGE, 0, NULL);
	}
	psImage = FindImage(uiImage);
	if (!psImage)
	{
		return KERNAL_DEVICE_BAD_HANDLE;
	}
	if ((uiSpot > 0xFFFF) || ((uint8)uiSpot >= psImage->uiWidth) || ((uint8)(uiSpot >> 8) >= psImage->uiHeight))
	{
		return KERNAL_DEVICE_BAD_ARGUMENT;
	}
	uiResult = mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_SET_POINTER_IMAGE, (uint32)psImage, NULL);
	if (uiResult != KERNAL_DRIVER_SUCCESS)
	{
		return uiResult;
	}
	return mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_SET_POINTER_SPOT, uiSpot, NULL);
}


//////////////////////////////////////////////////////////////////////////
//
// Up to uiMax of the pointer's events to the running process's memory at
// uiUserEvents, and how many to its uiUserResult.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalScreen::ReadPointer(uint32 uiUserEvents, uint32 uiMax, uint32 uiUserResult)
{
	uint32	uiDone;
	uint16	uiResult;

	if (uiMax > KERNAL_SCREEN_MOST_EVENTS)
	{
		uiMax = KERNAL_SCREEN_MOST_EVENTS;
	}
	uiDone = 0;
	uiResult = mpcPointer->Read(PS2_BOARD_PORT_2, 0, uiUserEvents, uiMax * sizeof(SKernalPointerEvent), &uiDone);
	uiDone /= sizeof(SKernalPointerEvent);
	KernalCopyToUser(uiUserResult, (uint8*)&uiDone, sizeof(uint32));
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The screen call whose block is at uiAddress in the running process's
// memory.  Returns a KERNAL_DEVICE_* result (a driver's are the same).
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalScreen::GatedCall(uint32 uiAddress)
{
	SKernalScreenCall	sCall;
	SKernalBlit			sBlit;
	uint32				uiWidth;
	uint32				uiHeight;
	uint32				uiDone;
	uint16				uiResult;

	if (!KernalCopyFromUser((uint8*)&sCall, uiAddress, sizeof(SKernalScreenCall)))
	{
		return KERNAL_DEVICE_BAD_ARGUMENT;
	}
	if (sCall.uiCall == KERNAL_SCREEN_CALL_SET_MODE)
	{
		return SetMode(sCall.uiValue);
	}

	//A process's images aren't the picture's.
	if (sCall.uiCall == KERNAL_SCREEN_CALL_ADD_IMAGE)
	{
		return AddImage(sCall.uiAddress, sCall.uiOffset, (uint16)sCall.uiLength, sCall.uiValue, uiAddress + KERNAL_SCREEN_CALL_RESULT);
	}
	if (sCall.uiCall == KERNAL_SCREEN_CALL_REMOVE_IMAGE)
	{
		return RemoveImage(sCall.uiValue, uiAddress + KERNAL_SCREEN_CALL_RESULT);
	}

	//The rest are the picture's, for the process that has it.
	if (!muiProcess || (muiProcess != KernalCallerOwner(KernalCallerID())))
	{
		return KERNAL_DEVICE_NOT_OPEN;
	}
	uiDone = 0;
	switch (sCall.uiCall)
	{
	case KERNAL_SCREEN_CALL_SET_TEXT:
		EndGraphics();
		return KERNAL_DEVICE_SUCCESS;

	case KERNAL_SCREEN_CALL_START_POINTER:
		return StartPointer();

	case KERNAL_SCREEN_CALL_SHOW_POINTER:
		if (!mbPointerStarted)
		{
			return KERNAL_DEVICE_NOT_OPEN;
		}
		uiResult = mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_SHOW_POINTER, sCall.uiValue, NULL);
		if (uiResult == KERNAL_DRIVER_SUCCESS)
		{
			TellPointer(sCall.uiValue != 0);
		}
		return uiResult;

	case KERNAL_SCREEN_CALL_SET_POINTER_IMAGE:
		return SetPointerImage(sCall.uiValue, sCall.uiOffset);

	case KERNAL_SCREEN_CALL_GET_POINTER:
	case KERNAL_SCREEN_CALL_READ_POINTER:
		if (!mbPointerStarted)
		{
			return KERNAL_DEVICE_NOT_OPEN;
		}
		if (sCall.uiCall == KERNAL_SCREEN_CALL_READ_POINTER)
		{
			return ReadPointer(sCall.uiAddress, sCall.uiLength, uiAddress + KERNAL_SCREEN_CALL_RESULT);
		}
		mpcPointer->Control(PS2_BOARD_PORT_2, PS2_BOARD_GET_MOUSE_PLACE, 0, &sCall.uiResult);
		KernalCopyToUser(uiAddress + KERNAL_SCREEN_CALL_RESULT, (uint8*)&sCall.uiResult, sizeof(uint32));
		return KERNAL_DEVICE_SUCCESS;

	case KERNAL_SCREEN_CALL_GET_SIZE:
		mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_GET_WIDTH, 0, &uiWidth);
		mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_GET_HEIGHT, 0, &uiHeight);
		sCall.uiResult = uiWidth | (uiHeight << 16);
		KernalCopyToUser(uiAddress + KERNAL_SCREEN_CALL_RESULT, (uint8*)&sCall.uiResult, sizeof(uint32));
		return KERNAL_DEVICE_SUCCESS;

	case KERNAL_SCREEN_CALL_BLIT:
		if (!KernalCopyFromUser((uint8*)&sBlit, sCall.uiAddress, sizeof(SKernalBlit)))
		{
			return KERNAL_DEVICE_BAD_ARGUMENT;
		}
		if (sBlit.uiFlags & KERNAL_BLIT_IMAGE)
		{
			return BlitImage(&sBlit);
		}
		if (sBlit.uiFlags & (KERNAL_BLIT_SCALED | KERNAL_BLIT_MIRROR_X | KERNAL_BLIT_MIRROR_Y))
		{
			return KERNAL_DEVICE_BAD_ARGUMENT;
		}
		return mpcVideo->Blit(VIDEO_BOARD_PIXELS, &sBlit);

	case KERNAL_SCREEN_CALL_FLIP:
		return mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_FLIP, 0, NULL);

	case KERNAL_SCREEN_CALL_WAIT_BLANK:
		return mpcVideo->Wait(VIDEO_BOARD_PIXELS, VIDEO_WAIT_VBLANK, sCall.uiValue);

	case KERNAL_SCREEN_CALL_SET_COLOURS:
		return SetColours(sCall.uiValue, sCall.uiAddress);

	case KERNAL_SCREEN_CALL_SET_PALETTE:
		uiResult = mpcVideo->Control(VIDEO_BOARD_PIXELS, VIDEO_BOARD_SET_PALETTE, sCall.uiValue, NULL);
		if (uiResult == KERNAL_DRIVER_SUCCESS)
		{
			muiPalette = (uint8)sCall.uiValue;
		}
		return uiResult;

	case KERNAL_SCREEN_CALL_WRITE:
	case KERNAL_SCREEN_CALL_WRITE_NUMBERS:
		return mpcVideo->Write((sCall.uiCall == KERNAL_SCREEN_CALL_WRITE) ? VIDEO_BOARD_PIXELS : VIDEO_BOARD_PALETTE_NUMBERS, sCall.uiOffset, sCall.uiAddress, sCall.uiLength, &uiDone);

	case KERNAL_SCREEN_CALL_READ:
	case KERNAL_SCREEN_CALL_READ_NUMBERS:
		return mpcVideo->Read((sCall.uiCall == KERNAL_SCREEN_CALL_READ) ? VIDEO_BOARD_PIXELS : VIDEO_BOARD_PALETTE_NUMBERS, sCall.uiOffset, sCall.uiAddress, sCall.uiLength, &uiDone);

	//The palettes and direct colour are the driver's to keep, for the process: its controls follow the calls' order.
	case KERNAL_SCREEN_CALL_REQUEST_PALETTE:
	case KERNAL_SCREEN_CALL_RELEASE_PALETTE:
	case KERNAL_SCREEN_CALL_SET_DIRECT:
		uiResult = mpcVideo->Control(VIDEO_BOARD_PIXELS, (uint16)(sCall.uiCall + (VIDEO_BOARD_REQUEST_PALETTE - KERNAL_SCREEN_CALL_REQUEST_PALETTE)), (uint8)sCall.uiValue | ((uint16)muiProcess << 8), &sCall.uiResult);
		KernalCopyToUser(uiAddress + KERNAL_SCREEN_CALL_RESULT, (uint8*)&sCall.uiResult, sizeof(uint32));
		return uiResult;
	}
	return KERNAL_DEVICE_BAD_ARGUMENT;
}


//////////////////////////////////////////////////////////////////////////
//
// uiProcess has ended: if the picture was its, it is the console's again;
// its images' handles go.
//
//////////////////////////////////////////////////////////////////////////
void CKernalScreen::GatedProcessEnded(uint8 uiProcess)
{
	uint16	i;

	if (muiProcess && (muiProcess == uiProcess))
	{
		EndGraphics();
	}
	for (i = 0; i < KERNAL_SCREEN_MAX_IMAGES; i++)
	{
		if (gasKernalScreenImages[i].uiProcess == uiProcess)
		{
			gasKernalScreenImages[i].uiProcess = KERNAL_DRIVER_NO_OWNER;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The screen's gate and the Video Board's (KernalScheduler.h): a screen
// call holds them, so a process that sleeps in one (waiting for the
// vertical blank) keeps the others out of the screen and the board.
//
//////////////////////////////////////////////////////////////////////////
uint32 CKernalScreen::Gates(void)
{
	CKernalDriver*	pcVideo;
	uint32			uiGates;

	uiGates = KERNAL_GATE(KERNAL_GATE_SCREEN);
	pcVideo = KernalFindDriver(VIDEO_BOARD_MANUFACTURER, VIDEO_BOARD_NAME, 0);
	if (pcVideo)
	{
		uiGates |= KERNAL_GATE(pcVideo->GetSlot());
	}
	return uiGates;
}


//////////////////////////////////////////////////////////////////////////
//
// The gates the screen call uiCall takes: the screen's, but none to read
// the pointer, and the PS2 Board's too to start it (KernalScreen.h).
//
//////////////////////////////////////////////////////////////////////////
uint32 CKernalScreen::CallGates(uint16 uiCall)
{
	CKernalDriver*	pcPS2;
	uint32			uiGates;

	if ((uiCall == KERNAL_SCREEN_CALL_GET_POINTER) || (uiCall == KERNAL_SCREEN_CALL_READ_POINTER))
	{
		return 0;
	}
	uiGates = Gates();
	if (uiCall == KERNAL_SCREEN_CALL_START_POINTER)
	{
		pcPS2 = KernalFindDriver(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0);
		if (pcPS2)
		{
			uiGates |= KERNAL_GATE(pcPS2->GetSlot());
		}
	}
	return uiGates;
}


//////////////////////////////////////////////////////////////////////////
//
// The screen call whose block is at uiAddress in the running process's
// memory (GatedCall), behind its gates (CallGates).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE uint16 CKernalScreen::Call(uint32 uiAddress)
{
	uint32	uiGates;
	uint16	uiCall;
	uint16	uiResult;

	if (!KernalCopyFromUser((uint8*)&uiCall, uiAddress, sizeof(uint16)))
	{
		return KERNAL_DEVICE_BAD_ARGUMENT;
	}
	uiGates = CallGates(uiCall);
	KernalTakeGates(uiGates);
	uiResult = GatedCall(uiAddress);
	KernalLeaveGates(uiGates);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// uiProcess has ended: the picture goes back to the text if it had it,
// and its images are freed (GatedProcessEnded), behind the screen's gates.
//
//////////////////////////////////////////////////////////////////////////
void CKernalScreen::ProcessEnded(uint8 uiProcess)
{
	uint32	uiGates;

	uiGates = Gates();
	KernalTakeGates(uiGates);
	GatedProcessEnded(uiProcess);
	KernalLeaveGates(uiGates);
}
