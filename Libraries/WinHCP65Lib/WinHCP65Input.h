#ifndef __WIN_HCP65_INPUT_H__
#define __WIN_HCP65_INPUT_H__
#include "BaseLib/ArrayTemplate.h"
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
	union
	{
		SWinHCP65RawMouse	sMouse;
		SWinHCP65RawKey		sKeyboard;
	} uEvent;
};


typedef CArrayTemplate<SWinHCP65InputEvent> CArrayWinHCP65InputEvent;


//Design page: Docs/hcp65/design/windows.md
//The HCP65's keyboard and mouse, the first PS2 Board's port 1 and port 2 (HCP65PS2Board.h), given to InputLib as
//Windows raw input gives them, so WinInputLib's standard keyboard's and mouse's descriptions (made from WinHCP65Devices'
//tables, unless the program has read WinInputLib's XML) and WindowLib's key map work unchanged, as X11Lib's input does.  Poll reads what the two have sent since the
//last: the window factory calls it as its windows execute and wait.  A port that can't be opened (no board, nothing
//plugged in, or the kernal's console has the keyboard) is a device that is never pressed.
//
//A PS/2 mouse says how far it moved, so the pointer is the factory's, which takes the movement (TakeMovement).
class CWinHCP65Input : public CNativeInput
{
protected:
	CArrayWinHCP65InputEvent	masEvents;		//Read, not yet given to InputLib.
	CWinHCP65Keys				mcKeys;
	int							miKeyboard;		//The devices' IDs in InputLib, -1 for none.
	int							miMouse;
	bool						mbKeyboardOpen;
	bool						mbMouseOpen;
	uint16						muiKeyboard;	//The keyboard's port's handle; the mouse is read through msMouse (UserLib's UserMouse).
	int32						miMoveX;		//Movement not yet taken.
	int32						miMoveY;
#if defined(__W65C816__)
	SPS2Mouse					msMouse;
#endif

public:
	void	Init(void);
	void	Kill(void) override;
	void	AddDevicesTo(CInputDevices* pcDevices) override;
	void	Update(CInputDevices* pcDevices, uint32 uiSequence) override;

	bool	Poll(void);
	bool	TakeMovement(int32* piX, int32* piY);
	bool	HasKeyboard(void) const;
	bool	OpenKeyboard(void);
	void	CloseKeyboard(void);
	bool	HasMouse(void) const;

	void	KeyboardByte(uint8 uiByte);
	void	MouseMoved(int32 iX, int32 iY, int32 iWheel, uint8 uiPressed, uint8 uiReleased);
};


#endif // __WIN_HCP65_INPUT_H__

