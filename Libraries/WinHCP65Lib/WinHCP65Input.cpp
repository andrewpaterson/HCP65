#include <string.h>
#include "BaseLib/Logger.h"
#include "BaseLib/Timer.h"
#include "InputLib/InputDevices.h"
#include "WinHCP65Devices.h"
#include "WinHCP65Input.h"


//A PS/2 mouse's buttons (HCP65PS2Board.h's PS2_MOUSE_PACKET_*).
#define WIN_HCP65_PS2_LEFT				0x01
#define WIN_HCP65_PS2_RIGHT				0x02
#define WIN_HCP65_PS2_MIDDLE			0x04


//////////////////////////////////////////////////////////////////////////
//
// Opens the two ports and starts the mouse.  The keyboard's can't be
// opened while the kernal's console has it: the console lends it with the
// screen, so the factory opens it again when it has taken the screen
// (OpenKeyboard).
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Input::Init(void)
{
#if defined(__W65C816__)
	uint16	uiHandle;
#endif

	masEvents.Init();
	mcKeys.Init();
	miKeyboard = -1;
	miMouse = -1;
	mbKeyboardOpen = false;
	mbMouseOpen = false;
	muiKeyboard = 0;
	miMoveX = 0;
	miMoveY = 0;

	OpenKeyboard();
#if defined(__W65C816__)
	memset(&msMouse, 0, sizeof(SPS2Mouse));
	if (KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_2, &uiHandle) == KERNAL_DEVICE_SUCCESS)
	{
		if (PS2MouseStart(&msMouse, uiHandle) == KERNAL_DEVICE_SUCCESS)
		{
			mbMouseOpen = true;
		}
		else
		{
			KernalDeviceClose(uiHandle);
		}
	}
#endif
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Input::Kill(void)
{
	CloseKeyboard();
#if defined(__W65C816__)
	if (mbMouseOpen)
	{
		KernalDeviceClose(msMouse.uiHandle);
	}
#endif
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
// What Poll read goes to InputLib's devices.  The events are taken first,
// so one read while they are processed (a modal dialog's loop runs inside
// a listener) is seen once.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Input::Update(CInputDevices* pcDevices, uint32 uiSequence)
{
	size						i;
	SWinHCP65InputEvent*		psEvent;
	CArrayWinHCP65InputEvent	asEvents;
	int							iDevice;

	asEvents.Init();
	asEvents.Copy(&masEvents);
	masEvents.ReInit();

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
// if there was anything.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Input::Poll(void)
{
	bool	bAny;

	bAny = false;
#if defined(__W65C816__)
	uint8			auiBytes[WIN_HCP65_KEY_BYTES];
	uint32			uiDone;
	uint32			i;
	SPS2MouseMove	sMove;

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
		memset(&sMove, 0, sizeof(SPS2MouseMove));
		if ((PS2MouseRead(&msMouse, &sMove) == KERNAL_DEVICE_SUCCESS) &&
			((sMove.iX != 0) || (sMove.iY != 0) || (sMove.iWheel != 0) || (sMove.uiPressed != 0) || (sMove.uiReleased != 0)))
		{
			MouseMoved(sMove.iX, sMove.iY, sMove.iWheel, sMove.uiPressed, sMove.uiReleased);
			bAny = true;
		}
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
// turns (towards the hand positive) and the buttons that went down and
// up (PS/2's bits).  One event, as raw input makes of one report.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Input::MouseMoved(int32 iX, int32 iY, int32 iWheel, uint8 uiPressed, uint8 uiReleased)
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
	miMoveX += iX;
	miMoveY += iY;
}


//////////////////////////////////////////////////////////////////////////
//
// How far the mouse has moved since the last call.  False if it hasn't.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Input::TakeMovement(int32* piX, int32* piY)
{
	*piX = miMoveX;
	*piY = miMoveY;
	miMoveX = 0;
	miMoveY = 0;
	return (*piX != 0) || (*piY != 0);
}


bool CWinHCP65Input::HasKeyboard(void) const { return mbKeyboardOpen; }
bool CWinHCP65Input::HasMouse(void) const { return mbMouseOpen; }

