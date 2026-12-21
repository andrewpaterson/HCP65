#ifndef __WIN_HCP65_WINDOW_FACTORY_H__
#define __WIN_HCP65_WINDOW_FACTORY_H__
#include "BaseLib/Chars.h"
#include "WindowLib/NativeWindowFactory.h"
#include "SupportLib/ImageCelBlitterCache.h"
#include "SupportLib/ImageBlitterDestination.h"
#include "WinHCP65Colours.h"
#include "WinHCP65Screen.h"
#include "WinHCP65TextBlitter.h"
#include "WinHCP65Window.h"


#define WIN_HCP65_MAX_WINDOWS	8
#define WIN_HCP65_MAX_VIEWS		4
#define WIN_HCP65_MAX_AREAS		16		//The parts of a window's area around its views, at most.
#define WIN_HCP65_BAND_WIDTH	320		//The scratch image and the text viewport, a band of the screen: its width,
#define WIN_HCP65_BAND_HEIGHT	32		//and a few rows of text.
#define WIN_HCP65_WAIT_TICKS	1		//How long a wait for input sleeps between looks at the ports, in the kernal's ticks.


class CWinHCP65Input;
class CWinHCP65View;
//Design page: Docs/hcp65/design/windows.md
//WindowLib's windows on the HCP65: the native back end over the kernal's screen and the PS/2 keyboard and mouse, as
//WinRefLib, WinGdiLib and X11Lib are on theirs.  A program makes one (OTMalloc, rooted), gives it its input (SetInput,
//the CWinHCP65Input it gave InputLib) and makes its windows with it.
//
//The first window made takes the screen (CWinHCP65Screen); it is given back when the factory is freed.  The windows
//are kept in order, the last on top.  A canvas is a byte a pixel, an entry of the window palette (CWinHCP65Canvas,
//CWinHCP65Colours), so when a window presents, what changed of the screen is drawn again from the windows' canvases
//as they are, lowest first, by the boards (Show); where a window has a view (CWinHCP65View) the view's frame is
//drawn first and the canvas over it with entry 0 not drawn.  The pointer is the kernal's, which draws it as the mouse
//moves, at every frame, whatever the windows are doing: the factory starts it with the screen, asks the kernal where it
//is as it reads the input, and tells the top window, which is the only one that isn't under another or disabled by a
//dialog.  The clipboard is the program's own.
class CWinHCP65WindowFactory : public CNativeWindowFactory
{
CONSTRUCTABLE(CWinHCP65WindowFactory);
DESTRUCTABLE(CWinHCP65WindowFactory);
protected:
	CWinHCP65Screen		mcScreen;
	CWinHCP65Colours	mcColours;
	CWinHCP65Input*		mpcInput;
	CWinHCP65Window*	mapcWindows[WIN_HCP65_MAX_WINDOWS];		//Bottom first.
	size				muiNumWindows;
	CWinHCP65View*		mapcViews[WIN_HCP65_MAX_VIEWS];			//The views (3D views, pictures) of all the windows.
	size				muiNumViews;
	SInt32Vec2			msPointer;			//On the screen, where the kernal said it was when the input was last read.
	bool				mbScreenFailed;		//The screen couldn't be started: it isn't tried again.
	CChars				mszClipboardText;
	Ptr<CImage>			mpScratch;			//Maps whose cels the text blitter can't draw are drawn in colours here, a band at a time.
	Ptr<CImage>			mpTextViewport;		//The maps' viewport (only its size: a band of a canvas) when they draw into a canvas,
	Ptr<CImageCelBlitterCache>	mpTextCache;	//the blitters they draw it with, each cel's made once for every canvas,
	CImageBlitterDestination	mcTextDestination;	//the canvas's pixels they draw into,
	CWinHCP65TextBlitter		mcTextBlitter;		//and what puts each pixel there (DrawMaps).

public:
	void				Init(CMallocator* pcMallocator);
	void				Class(void) override;
	void				Free(void) override;

	void				SetInput(CWinHCP65Input* pcInput);

	CNativeWindow*		CreateNativeWindow(CWindow* pcWindow) override;
	CNativeCanvas*		CreateNativeCanvas(CCanvas* pcCanvas) override;
	CNativeClipboard*	CreateNativeClipboard(CClipboard* pcClipboard) override;

	bool				StartScreen(void);
	bool				GetScreenArea(CInt32Rect* pcDest);
	CWinHCP65Screen*	GetScreen(void);
	CWinHCP65Colours*	GetColours(void);
	CChars*				GetClipboardText(void);
	void				GetPointer(SInt32Vec2* psDest);
	void				SetPointer(int32 x, int32 y);
	Ptr<CImage>			GetScratch(CCanvas* pcCanvas);
	Ptr<CImageCelBlitterCache>	GetTextCache(void);
	Ptr<CImage>			GetTextViewport(void);
	CImageBlitterDestination*	GetTextDestination(CWinHCP65Canvas* pcCanvas);

	bool				AddWindow(CWinHCP65Window* pcWindow);
	void				RemoveWindow(CWinHCP65Window* pcWindow);
	void				RaiseWindow(CWinHCP65Window* pcWindow);
	void				Moved(CInt32Rect* pcOld);
	void				Present(CWinHCP65Window* pcWindow, CDamageArea* pcDamage);
	bool				AddView(CWinHCP65View* pcView);
	void				RemoveView(CWinHCP65View* pcView);
	void				ShowView(CWinHCP65View* pcView, CInt32Rect* pcChanged);
	void				ReadInput(void);
	void				WaitForInput(int64 iMilliseconds);

protected:
	size				FindWindow(CWinHCP65Window* pcWindow);
	void				Show(CInt32Rect* pcArea);
	void				ShowWindow(CWinHCP65Window* pcWindow, CInt32Rect* pcDraw);
	void				StartMouse(void);
};


#endif // __WIN_HCP65_WINDOW_FACTORY_H__

