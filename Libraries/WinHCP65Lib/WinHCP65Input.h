#ifndef __WIN_HCP65_INPUT_H__
#define __WIN_HCP65_INPUT_H__
#include "BaseLib/ArrayTemplate.h"
#include "BaseLib/Int32Vec2.h"
#include "InputLib/NativeInput.h"
#include "WinHCP65Keys.h"
#if defined(__W65C816__)
#include "HCP65PS2Board.h"
#endif


//Windows raw input's mouse button flags (WinInputLib's 'WinRAW Mouse' format).
#define WIN_HCP65_MOUSE_BUTTON_1_DOWN	0x0001
#define WIN_HCP65_MOUSE_BUTTON_1_UP		0x0002
#define WIN_HCP65_MOUSE_BUTTON_2_DOWN	0x0004
#define WIN_HCP65_MOUSE_BUTTON_2_UP		0x0008
#define WIN_HCP65_MOUSE_BUTTON_3_DOWN	0x0010
#define WIN_HCP65_MOUSE_BUTTON_3_UP		0x0020
#define WIN_HCP65_MOUSE_WHEEL			0x0400
#define WIN_HCP65_WHEEL_DELTA			120
#define WIN_HCP65_KEY_BYTES				32		//Read from the keyboard's port at a time.
#define WIN_HCP65_MOUSE_EVENTS			8		//The kernal's pointer events read at a time.


//Laid out as SRawMouseEvent in WinInputLib (SX11RawMouseEvent in X11Lib).
struct SWinHCP65RawMouse
{
	uint16		usFlags;
	uint16		usPadding;
	uint16		usButtonFlags;
	int16		sButtonData;  //The wheel's movement when usButtonFlags has the wheel flag.
	uint32		ulRawButtons;
	int32		lLastX;
	int32		lLastY;
	uint32		ulExtraInformation;
};


struct SWinHCP65InputEvent
{
	bool	bKeyboard;
	int64	iTick;  //When it was read, GetDebugTickCount's milliseconds.
	int16	iPlaceX;  //The mouse's: the pointer's place on the screen when it happened.
	int16	iPlaceY;
	union
	{
		SWinHCP65RawMouse	sMouse;
		SWinHCP65RawKey		sKeyboard;
	} uEvent;
};


typedef CArrayTemplate<SWinHCP65InputEvent> CArrayWinHCP65InputEvent;


//Design page: Docs/hcp65/design/windows.md
//The HCP65's keyboard and mouse, the first PS2 Board's port 1 and the kernal's pointer (HCP65User.h), given to InputLib as
//Windows raw input gives them, so WinInputLib's standard keyboard's and mouse's descriptions (made from WinHCP65Devices'
//tables, unless the program has read WinInputLib's XML) and WindowLib's key map work unchanged, as X11Lib's input does.  Poll reads what the two have sent since the
//last: the window factory calls it as its windows execute and wait.  A port that can't be opened (no board, nothing
//plugged in, or the kernal's console has the keyboard) is a device that is never pressed.
//
//The mouse is the kernal's, which keeps the pointer's place and draws it, and is started by the factory when it has
//the screen (StartMouse): the kernal starts it only for the program with the picture, so HasMouse is false until then
//(CWinHCP65WindowFactory::StartScreen, which a window's Show does).  Its events say how far it moved, what its buttons
//did and where the pointer was when it happened.
//
//WindowLib takes a button where its window's pointer is when it dispatches it, after InputLib's update, so an update
//is given the events up to the first button that changed (or wheel turn) and those after it where the pointer stayed
//(NextUpdate), and
//the factory puts the window's pointer where the last of them was (GetUpdatePlace) before the update.  The rest wait
//for the next pass, which comes straight away (HasEvents): every click is taken where it was made, however late the
//program reads them.
class CWinHCP65Input : public CNativeInput
{
protected:
	CArrayWinHCP65InputEvent	masEvents;		//Read, not yet given to InputLib.
	CWinHCP65Keys				mcKeys;
	int							miKeyboard;		//The devices' IDs in InputLib, -1 for none.
	int							miMouse;
	bool						mbKeyboardOpen;
	bool						mbMouseOpen;
	uint16						muiKeyboard;	//The keyboard's port's handle.

public:
	void	Init(void);
	void	Kill(void) override;
	void	AddDevicesTo(CInputDevices* pcDevices) override;
	void	Update(CInputDevices* pcDevices, uint32 uiSequence) override;

	bool	Poll(void);
	bool	HasKeyboard(void) const;
	bool	OpenKeyboard(void);
	void	CloseKeyboard(void);
	bool	StartMouse(void);
	bool	HasMouse(void) const;
	bool	HasEvents(void) const;
	bool	GetUpdatePlace(SInt32Vec2* psDest);

	void	KeyboardByte(uint8 uiByte);
	void	MouseMoved(int32 iX, int32 iY, int32 iWheel, uint8 uiPressed, uint8 uiReleased, int32 iPlaceX, int32 iPlaceY);

protected:
	size	NextUpdate(SInt32Vec2* psPlace, bool* pbPlace);
};


#endif // __WIN_HCP65_INPUT_H__

