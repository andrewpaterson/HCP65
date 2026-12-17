#include <string.h>
#include "BaseLib/Logger.h"
#include "BaseLib/Timer.h"
#include "InputLib/InputDevices.h"
#include "WinHCP65Devices.h"
#include "WinHCP65Input.h"


//A PS/2 mouse's buttons (HCP65PS2Board.h's PS2_MOUSE_PACKET_*, as the kernal's pointer events have them).
#define WIN_HCP65_PS2_LEFT				0x01
#define WIN_HCP65_PS2_RIGHT				0x02
#define WIN_HCP65_PS2_MIDDLE			0x04


//////////////////////////////////////////////////////////////////////////
//
// Opens the keyboard's port.  It can't be opened while the kernal's
// console has it: the console lends it with the screen, so the factory
// opens it again when it has taken the screen (OpenKeyboard), and starts
// the mouse then (StartMouse).
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Input::Init(void)
{
	masEvents.Init();
	mcKeys.Init();
	miKeyboard = -1;
	miMouse = -1;
	mbKeyboardOpen = false;
	mbMouseOpen = false;
	muiKeyboard = 0;

	OpenKeyboard();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Input::Kill(void)
{
	CloseKeyboard();
	mbMouseOpen = false;
	masEvents.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Opens the keyboard's port, if it isn't open.  False if it can't be: the
// console has it (until this program has the screen), or there is no PS2
// Board.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Input::OpenKeyboard(void)
{
#if defined(__W65C816__)
	uint32	uiResult;

	if (!mbKeyboardOpen && (KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_1, &muiKeyboard) == KERNAL_DEVICE_SUCCESS))
	{
		KernalDeviceControl(muiKeyboard, PS2_BOARD_FLUSH, 0, &uiResult);
		mbKeyboardOpen = true;
	}
#endif
	return mbKeyboardOpen;
}


//////////////////////////////////////////////////////////////////////////
//
// Closes the keyboard's port, for the console to take again.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Input::CloseKeyboard(void)
{
#if defined(__W65C816__)
	if (mbKeyboardOpen)
	{
		KernalDeviceClose(muiKeyboard);
	}
#endif
	mbKeyboardOpen = false;
}


//////////////////////////////////////////////////////////////////////////
//
// Starts the kernal's pointer, if it isn't started, for the program that
// has the picture (the factory, when it has the screen).  The kernal
// keeps the mouse once it is started, so later programs, and later
// screens, find it started.  False if there is no mouse (it takes the
// kernal up to two seconds to find out), no PS2 Board, or this program
// hasn't the picture.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Input::StartMouse(void)
{
#if defined(__W65C816__)
	if (!mbMouseOpen && (KernalScreenStartPointer() == KERNAL_DEVICE_SUCCESS))
	{
		mbMouseOpen = true;
	}
#endif
	return mbMouseOpen;
}


//////////////////////////////////////////////////////////////////////////
//
// The standard keyboard and mouse, whether or not they are there: a
// program has the devices every platform has.  They are described from
// WinHCP65Devices' tables unless the program has read WinInputLib's XML.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Input::AddDevicesTo(CInputDevices* pcDevices)
{
	CInputDeviceDesc*	pcDesc;
	CInputDevice*		pcDevice;

	WinHCP65DescribeDevices(pcDevices);
	pcDesc = pcDevices->GetDescription(WIN_HCP65_KEYBOARD_DESCRIPTION);
	if (pcDesc)
	{
		pcDevice = pcDevices->CreateDevice(pcDesc);
		pcDevice->GenerateRestState();
		miKeyboard = pcDevice->GetDeviceID();
	}
	else
	{
		gcLogger.Error2(__METHOD__, " [", WIN_HCP65_KEYBOARD_DESCRIPTION, "] could not be described.", NULL);
	}

	pcDesc = pcDevices->GetDescription(WIN_HCP65_MOUSE_DESCRIPTION);
	if (pcDesc)
	{
		pcDevice = pcDevices->CreateDevice(pcDesc);
		pcDevice->GenerateRestState();
		miMouse = pcDevice->GetDeviceID();
	}
	else
	{
		gcLogger.Error2(__METHOD__, " [", WIN_HCP65_MOUSE_DESCRIPTION, "] could not be described.", NULL);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// What Poll read goes to InputLib's devices, up to the update's end
// (NextUpdate): the rest wait for the next.  The events are taken first,
// so one read while they are processed (a modal dialog's loop runs inside
// a listener) is seen once.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Input::Update(CInputDevices* pcDevices, uint32 uiSequence)
{
	size						i;
	size						uiGiven;
	SWinHCP65InputEvent*		psEvent;
	CArrayWinHCP65InputEvent	asEvents;
	int							iDevice;
	SInt32Vec2					sPlace;
	bool						bPlace;

	uiGiven = NextUpdate(&sPlace, &bPlace);
	asEvents.Init();
	for (i = 0; i < uiGiven; i++)
	{
		*asEvents.Add() = *masEvents.Get(i);
	}
	masEvents.RemoveRange(0, uiGiven);

	for (i = 0; i < asEvents.NumElements(); i++)
	{
		psEvent = asEvents.Get(i);
		iDevice = psEvent->bKeyboard ? miKeyboard : miMouse;
		if (iDevice != -1)
		{
			pcDevices->GetDevice(iDevice)->GetInputValues()->SetTick(psEvent->iTick);
			if (psEvent->bKeyboard)
			{
				pcDevices->GetDevice(iDevice)->Process(&psEvent->uEvent.sKeyboard, uiSequence);
			}
			else
			{
				pcDevices->GetDevice(iDevice)->Process(&psEvent->uEvent.sMouse, uiSequence);
			}
			pcDevices->GetDevice(iDevice)->GetInputValues()->SetTick(-1);
		}
	}
	asEvents.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Reads what the keyboard and the mouse have sent, without waiting.  True
// if there was anything new.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Input::Poll(void)
{
	bool	bAny;

	bAny = false;
#if defined(__W65C816__)
	uint8				auiBytes[WIN_HCP65_KEY_BYTES];
	SKernalPointerEvent	asMouse[WIN_HCP65_MOUSE_EVENTS];
	uint32				uiDone;
	uint32				i;
	uint16				uiRead;

	if (mbKeyboardOpen)
	{
		do
		{
			uiDone = 0;
			if (KernalDeviceRead(muiKeyboard, 0, auiBytes, WIN_HCP65_KEY_BYTES, &uiDone) != KERNAL_DEVICE_SUCCESS)
			{
				uiDone = 0;
			}
			for (i = 0; i < uiDone; i++)
			{
				KeyboardByte(auiBytes[i]);
				bAny = true;
			}
		}
		while (uiDone == WIN_HCP65_KEY_BYTES);
	}
	if (mbMouseOpen)
	{
		//Nothing is read while this program hasn't the picture: the kernal keeps the events for the next that has it.
		do
		{
			uiRead = 0;
			if (KernalScreenReadPointer(asMouse, WIN_HCP65_MOUSE_EVENTS, &uiRead) != KERNAL_DEVICE_SUCCESS)
			{
				uiRead = 0;
			}
			for (i = 0; i < uiRead; i++)
			{
				MouseMoved(asMouse[i].iX, asMouse[i].iY, asMouse[i].iWheel, asMouse[i].uiPressed, asMouse[i].uiReleased, asMouse[i].iPlaceX, asMouse[i].iPlaceY);
				bAny = true;
			}
		}
		while (uiRead == WIN_HCP65_MOUSE_EVENTS);
	}
#endif
	return bAny;
}


//////////////////////////////////////////////////////////////////////////
//
// A byte the keyboard sent: an event if it ends a key.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Input::KeyboardByte(uint8 uiByte)
{
	SWinHCP65RawKey			sKey;
	SWinHCP65InputEvent*	psEvent;

	if (mcKeys.Byte(uiByte, &sKey))
	{
		psEvent = masEvents.Add();
		memset(psEvent, 0, sizeof(SWinHCP65InputEvent));
		psEvent->bKeyboard = true;
		psEvent->iTick = GetDebugTickCount();
		psEvent->uEvent.sKeyboard = sKey;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// What the mouse did: how far it moved (iY down the screen), its wheel's
// turns (towards the hand positive), the buttons that went down and up
// (PS/2's bits) and where the pointer was on the screen when it did.  One
// event, as raw input makes of one report.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Input::MouseMoved(int32 iX, int32 iY, int32 iWheel, uint8 uiPressed, uint8 uiReleased, int32 iPlaceX, int32 iPlaceY)
{
	SWinHCP65InputEvent*	psEvent;
	uint16					usFlags;

	usFlags = 0;
	usFlags |= (uiPressed & WIN_HCP65_PS2_LEFT) ? WIN_HCP65_MOUSE_BUTTON_1_DOWN : 0;
	usFlags |= (uiReleased & WIN_HCP65_PS2_LEFT) ? WIN_HCP65_MOUSE_BUTTON_1_UP : 0;
	usFlags |= (uiPressed & WIN_HCP65_PS2_RIGHT) ? WIN_HCP65_MOUSE_BUTTON_2_DOWN : 0;
	usFlags |= (uiReleased & WIN_HCP65_PS2_RIGHT) ? WIN_HCP65_MOUSE_BUTTON_2_UP : 0;
	usFlags |= (uiPressed & WIN_HCP65_PS2_MIDDLE) ? WIN_HCP65_MOUSE_BUTTON_3_DOWN : 0;
	usFlags |= (uiReleased & WIN_HCP65_PS2_MIDDLE) ? WIN_HCP65_MOUSE_BUTTON_3_UP : 0;
	usFlags |= (iWheel != 0) ? WIN_HCP65_MOUSE_WHEEL : 0;

	psEvent = masEvents.Add();
	memset(psEvent, 0, sizeof(SWinHCP65InputEvent));
	psEvent->bKeyboard = false;
	psEvent->iTick = GetDebugTickCount();
	psEvent->uEvent.sMouse.usButtonFlags = usFlags;
	psEvent->uEvent.sMouse.sButtonData = (int16)(-iWheel * WIN_HCP65_WHEEL_DELTA);  //Raw input's wheel is positive away from the hand.
	psEvent->uEvent.sMouse.lLastX = iX;
	psEvent->uEvent.sMouse.lLastY = iY;
	psEvent->iPlaceX = (int16)iPlaceX;
	psEvent->iPlaceY = (int16)iPlaceY;
}


//////////////////////////////////////////////////////////////////////////
//
// How many of the events the next update gives: up to the first mouse
// event that changed a button or turned the wheel, and those after it
// until the pointer is somewhere else, so the update's buttons and turns
// all happened where its last mouse event left the pointer (*psPlace;
// *pbPlace false if it has none).  All of them if none did.  Movement
// alone is given with the rest: only where it ended matters to a window.
//
//////////////////////////////////////////////////////////////////////////
size CWinHCP65Input::NextUpdate(SInt32Vec2* psPlace, bool* pbPlace)
{
	size					i;
	SWinHCP65InputEvent*	psEvent;
	bool					bButton;

	*pbPlace = false;
	bButton = false;
	for (i = 0; i < masEvents.NumElements(); i++)
	{
		psEvent = masEvents.Get(i);
		if (!psEvent->bKeyboard)
		{
			if (bButton && ((psEvent->iPlaceX != psPlace->x) || (psEvent->iPlaceY != psPlace->y)))
			{
				return i;
			}
			psPlace->Init(psEvent->iPlaceX, psEvent->iPlaceY);
			*pbPlace = true;
			bButton |= psEvent->uEvent.sMouse.usButtonFlags != 0;
		}
	}
	return i;
}


//////////////////////////////////////////////////////////////////////////
//
// Where the pointer was when the last mouse event the next update gives
// happened.  False if it gives none.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Input::GetUpdatePlace(SInt32Vec2* psDest)
{
	bool	bPlace;

	NextUpdate(psDest, &bPlace);
	return bPlace;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether events wait for an update: the window mustn't wait for more.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Input::HasEvents(void) const
{
	return masEvents.NumElements() > 0;
}


bool CWinHCP65Input::HasKeyboard(void) const { return mbKeyboardOpen; }
bool CWinHCP65Input::HasMouse(void) const { return mbMouseOpen; }

