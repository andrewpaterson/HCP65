#ifndef __WIN_HCP65_WINDOW_FACTORY_H__
#define __WIN_HCP65_WINDOW_FACTORY_H__
#include "BaseLib/Chars.h"
#include "WindowLib/NativeWindowFactory.h"
#include "WinHCP65Colours.h"
#include "WinHCP65Screen.h"
#include "WinHCP65Window.h"


#define WIN_HCP65_MAX_WINDOWS	8
#define WIN_HCP65_WAIT_TICKS	1		//How long a wait for input sleeps between looks at the ports, in the kernal's ticks.


class CWinHCP65Input;
//Design page: Docs/hcp65/design/windows.md
//WindowLib's windows on the HCP65: the native back end over the kernal's screen and the PS/2 keyboard and mouse, as
//WinRefLib, WinGdiLib and X11Lib are on theirs.  A program makes one (OMalloc, rooted), gives it its input (SetInput,
//the CWinHCP65Input it gave InputLib) and makes its windows with it.
//
//The first window made takes the screen (CWinHCP65Screen); it is given back when the factory is freed.  The windows
//are kept in order, the last on top.  When one presents, what changed of it becomes the screen's pixels: each row of
//its canvas's image is converted (CWinHCP65Colours: the theme's colours are the window palette's entries, anything
//else direct colour), then the same rows of the windows above it, and the screen is shown.  The pointer is the
//factory's: the mouse says how far it moved, the factory keeps where it is, on the screen, draws it and tells the top
//window, which is the only one that isn't under another or disabled by a dialog.  The clipboard is the program's own.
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
	SInt32Vec2			msPointer;			//On the screen.
	bool				mbPointerMoved;		//Since the screen was last shown.
	bool				mbScreenFailed;		//The screen couldn't be started: it isn't tried again.
	CChars				mszClipboardText;
	uint32				muiConverted;		//Pixels converted, for measuring.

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
	uint32				NumConverted(void) const;

	void				AddWindow(CWinHCP65Window* pcWindow);
	void				RemoveWindow(CWinHCP65Window* pcWindow);
	void				RaiseWindow(CWinHCP65Window* pcWindow);
	void				Moved(CInt32Rect* pcOld);
	void				Present(CWinHCP65Window* pcWindow, CDamageArea* pcDamage);
	void				ReadInput(void);
	void				WaitForInput(int64 iMilliseconds);

protected:
	size				FindWindow(CWinHCP65Window* pcWindow);
	void				Compose(CInt32Rect* pcArea, size uiFirstWindow);
	void				ConvertWindow(CWinHCP65Window* pcWindow, CInt32Rect* pcArea);
	void				ShowPointer(void);
};


#endif // __WIN_HCP65_WINDOW_FACTORY_H__

