#ifndef __WIN_HCP65_WINDOW_H__
#define __WIN_HCP65_WINDOW_H__
#include "SupportLib/Int32Rect.h"
#include "WindowLib/NativeWindow.h"
#include "WindowLib/DamageArea.h"


class CWinHCP65WindowFactory;
//Design page: Docs/hcp65/design/windows.md
//A window on the HCP65's screen.  One program has the screen, so a main window is all of it; a window with an owner
//(a dialog or a tool window) is the size it asks for, in the middle, over its owner.  The factory keeps the windows in
//order, makes the screen's pixels from their canvases when they present, and gives them the pointer
//(CWinHCP65WindowFactory).
class CWinHCP65Window : public CNativeWindow
{
CONSTRUCTABLE(CWinHCP65Window);
protected:
	bool			mbCreated;
	CInt32Rect		mcBounds;		//The client area, at 0, 0.
	CDamageArea		mcPresenting;	//What the next present shows, in the window.

public:
	void			Init(CWindow* pcWindow, CNativeWindowFactory* pcWindowFactory);
	void			Kill(void);

	bool			CreateNativeWindow(void) override;
	void			DestroyNativeWindow(void) override;
	bool			ExecuteNativeWindow(void) override;
	bool			CanWaitForEvents(void) override;
	void			WaitForEvents(int64 iMilliseconds) override;
	void			Present(CNativeCanvas* pcNativeCanvas, int32 iWidth, int32 iHeight) override;
	void			SignalPresent(void) override;
	void			SignalPresentArea(CInt32Rect* pcArea) override;
	void			SignalPresentDamage(CDamageArea* pcDamage) override;
	void			GetRectangle(CInt32Rect* pcDest) override;
	void			SetScreenRectangle(CInt32Rect* pcRectangle) override;
	bool			GetPointerScreenPosition(SInt32Vec2* psDest) override;
	bool			GetScreenArea(CInt32Rect* pcDest) override;
	bool			IsCreated(void) const override;
	void			Raise(void) override;
	bool			SetFullscreen(bool bFullscreen) override;

	CWindow*		GetWindow(void) const;
	void			GetScreenBounds(CInt32Rect* pcDest);

protected:
	CWinHCP65WindowFactory*	GetFactory(void) const;
};


#endif // __WIN_HCP65_WINDOW_H__

