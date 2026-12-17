#ifndef __KERNAL_SCREEN_H__
#define __KERNAL_SCREEN_H__
#include "BaseLib/PrimitiveTypes.h"
#include "KernalDriver.h"


//The screen (COP 14, UserLib/HCP65User.h's KernalScreen*): the picture, which is the kernal's.  It is the Video
//Board's, which the kernal has as the console does (KERNAL_CONSOLE_OWNER), so no program can open the board while the
//screen or the console's text is on it.  It shows the console's text until a process sets a mode: then the picture is
//that process's (the console draws nothing) until it sets text again or ends, when the console has its text back, or
//the board is turned off and let go if the console isn't on it.
//
//The Video Board's driver draws what is asked.  A blit's runs are copies in main memory (KernalMainCopy,
//KernalDriver.h), which a Blitter Board makes if there is one.
//
//The palettes (KernalScreenRequestPalette) and direct colour are the driver's to keep (HCP65VideoBoard.h): the screen
//asks it as the process with the picture (muiProcess), which alone holds any, and the driver frees them and ends direct
//colour when the picture goes back (text, or the board off).  Palette 0, the window palette, the driver loads at each
//mode.
//
//The images (KernalScreenAddImage) are gasKernalScreenImages, in MPU RAM as the driver reads them while a board has
//main memory.  A handle is an entry's index (its low six bits) and the entry's generation (the rest), which counts
//each time the entry is used again, from 1, so that a handle that has gone doesn't find the image after it.  A process
//can have images without the picture, and its handles go when it ends.
//
//The pointer (KernalScreenStartPointer) is the mouse in MPU0's PS2 Board's port 2, which the screen has for good once
//started (KERNAL_CONSOLE_OWNER, as the console has the keyboard): at boot (TakePointer) if a mouse answers there, else at
//the first KernalScreenStartPointer that finds one.  Its packets are made events by the board's driver in its
//interrupt (HCP65PS2Board.h's PS2_BOARD_MOUSE_EVENTS).  The driver keeps its place too, in the picture's bounds, which
//the screen sets at each mode.  Reading it takes no gate: kernel mode isn't preempted and the driver's calls that read
//it don't sleep (the copy to the process takes each event off first).  Starting it does sleep, for the mouse's answers:
//at boot, before any program runs, else behind the PS2 Board's gate as well as the screen's.  The pointer's calls are
//refused until a program has called KernalScreenStartPointer, as before boot started it; the first puts it in the
//middle of the picture.
//
//The Video driver draws the pointer (HCP65VideoBoard.h), where the PS2 driver keeps its place, which the screen gives
//it (PS2_BOARD_GET_MOUSE_PLACE_ADDRESS) at each mode once the pointer is started.  The process with the picture shows
//it (KernalScreenShowPointer) and gives it an image of its own; it is hidden, and the arrow again, when the picture
//changes hands or goes back to text.
#define KERNAL_SCREEN_IMAGE_BITS		6
#define KERNAL_SCREEN_IMAGE_INDEX		0x003F
#define KERNAL_SCREEN_MAX_GENERATION	0x03FF

extern "C" SKernalImage	gasKernalScreenImages[KERNAL_SCREEN_MAX_IMAGES];

class CKernalScreen
{
protected:
	CKernalDriver*	mpcVideo;		//The Video Board's driver while a process has the picture.
	uint8			muiProcess;		//That process (KernalCallerOwner), 0 if none.
	uint8			muiPalette;		//The palette set (KERNAL_SCREEN_CALL_SET_PALETTE), which an image's blit puts back.
	CKernalDriver*	mpcPointer;		//The PS2 Board's driver once the kernal has the mouse, NULL before,
	uint32			muiPointerPlace;	//and where it keeps the place (PS2_BOARD_GET_MOUSE_PLACE_ADDRESS).
	bool			mbPointerStarted;	//A program has started it (KernalScreenStartPointer), so its calls work.

public:
	void	Init(void);
	uint16	TakePointer(void);

	uint16	Call(uint32 uiAddress);
	void	ProcessEnded(uint8 uiProcess);
	uint32	Gates(void);
	uint32	CallGates(uint16 uiCall);
protected:
	uint16	GatedCall(uint32 uiAddress);
	void	GatedProcessEnded(uint8 uiProcess);
public:

protected:
	uint16	SetMode(uint16 uiMode);
	void	EndGraphics(void);
	uint16	SetColours(uint16 uiPalette, uint32 uiUserAddress);
	uint16	AddImage(uint32 uiPixels, uint32 uiSize, uint16 uiFlags, uint16 uiPalette, uint32 uiUserResult);
	uint16	RemoveImage(uint16 uiImage, uint32 uiUserResult);
	SKernalImage*	FindImage(uint32 uiImage);
	uint16	BlitImage(const SKernalBlit* psBlit);
	uint16	StartPointer(void);
	uint32	SetPointerBounds(void);
	uint16	ReadPointer(uint32 uiUserEvents, uint32 uiMax, uint32 uiUserResult);
	uint16	SetPointerImage(uint16 uiImage, uint32 uiSpot);
	void	HidePointer(CKernalDriver* pcVideo);
	void	TellPointer(bool bShown);
};


extern CKernalScreen	gcKernalScreen;


#endif // __KERNAL_SCREEN_H__

