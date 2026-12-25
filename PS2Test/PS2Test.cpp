#include <string.h>
#include "BaseLib/StringHelper.h"
#include "HCP65User.h"
#include "HCP65PS2Board.h"


//TestHCP65KernalPS2 runs this (\ps2test.exe) as its start up program with a PS2 Board that has a keyboard (HCP65Lib's CHCP65PS2Keyboard) in
//port 1 and nothing in port 2.  Once the keyboard is scanning with its Num Lock LED on (after PS2TestCommands) it
//presses and lets go of A, then Cursor Up.
#define PS2_TEST_PATH			"\\ps2test.exe"
#define PS2_TEST_CHILD			0xC41D		//The argument it runs itself with as the child.
#define PS2_TEST_MOUSE			0x4D05		//TestHCP65KernalMouse's argument: PS2TestMouse.
#define PS2_TEST_MOUSE_WAITS		40			//Of a tenth of a second each.
#define PS2_TEST_PLUG			0x5050		//What PS2TestMouse and PS2TestPointer put for the test to plug the mouse in:
#define PS2_TEST_PLUG_TRIES		40			//its start tried again, about 30ms each with nothing to clock (PS2_BOARD_SEND_TICKS).
#define PS2_TEST_EVENTS_READY	0x4D01		//What PS2TestMouseEvents puts (KernalPutValue) for the test to move the mouse,
#define PS2_TEST_FULL_READY		0x4D02		//and to fill its events.
#define PS2_TEST_FULL_PACKETS	36			//The packets that fill them, each a button's change.
#define PS2_TEST_MAX_EVENTS		40
#define PS2_TEST_POINTER		0x5054		//TestHCP65KernalPointer's argument: PS2TestPointer.
#define PS2_TEST_POINTER_MOVE	0x5001		//What PS2TestPointer puts for the test to move the mouse,
#define PS2_TEST_POINTER_AGAIN	0x5002		//and to move it again.
#define PS2_TEST_POINTER_FRAMES	240			//Four seconds.
#define PS2_TEST_DRAWN			0x4450		//TestHCP65KernalPointerDrawn's argument: PS2TestDrawn.
#define PS2_TEST_DRAWN_SHOWN	0x4401		//What PS2TestDrawn puts for the test to look at the frame shown: the arrow,
#define PS2_TEST_DRAWN_IMAGE	0x4402		//the program's image,
#define PS2_TEST_DRAWN_FLIPPED	0x4403		//the image after a flip, and at the edges,
#define PS2_TEST_DRAWN_HIDDEN	0x4404		//none,
#define PS2_TEST_DRAWN_AGAIN	0x4405		//none after text and a mode again,
#define PS2_TEST_DRAWN_ARROW	0x4406		//and the arrow again.
#define PS2_TEST_FULL			0x4655		//TestHCP65KernalPointerFull's argument: PS2TestFull, on MPU0, which runs
#define PS2_TEST_FULL_SATELLITE	0x4653		//itself with this on MPU1: PS2TestFullSatellite.
#define PS2_TEST_FULL_SHOWN		0x4601		//What MPU1's puts for the test to look at the arrow and click,
#define PS2_TEST_FULL_LEAVE		0x4602		//and to move it once more, an event it leaves unread;
#define PS2_TEST_FULL_HIDDEN	0x4603		//what MPU0's puts once it has the picture again: none, and the button let go,
#define PS2_TEST_FULL_AGAIN		0x4604		//and the arrow shown again.
#define PS2_TEST_FOLLOW			0x464C		//TestHCP65KernalPointerFollow's argument: PS2TestFollow.
#define PS2_TEST_FOLLOW_SHOWN	0x4C01		//What PS2TestFollow puts for the test to point, its pointer shown,
#define PS2_TEST_FOLLOW_HIDDEN	0x4C02		//to move the mouse to the top left, its pointer hidden,
#define PS2_TEST_FOLLOW_EDGE	0x4C03		//to look at it shown again and point a pixel on,
#define PS2_TEST_FOLLOW_AGAIN	0x4C04		//to move the mouse and point, a mode set again and its pointer hidden,
#define PS2_TEST_FOLLOW_SHOWN_AGAIN	0x4C05	//and to look at it shown and point a pixel on.
#define PS2_TEST_BACKGROUND		5			//The index PS2TestDrawn, PS2TestFull and PS2TestFollow fill the frames with.
#define PS2_TEST_IMAGE_WIDTH	4
#define PS2_TEST_IMAGE_HEIGHT	3
#define PS2_TEST_MAX_BOARDS		20
#define PS2_TEST_WAIT_TICKS		KERNAL_DEVICE_TICKS_PER_SECOND
#define PS2_TEST_KEYS			8			//A down and up, Cursor Up down and up.


uint8				gauiPS2TestBuffer[16];
uint8				gauiPS2TestRow[40];
uint8				gauiPS2TestWide[16 * 16];	//Transparent, nothing drawn: 16 by 16, 10 by 10 and 17 by 1.
SKernalPointerEvent	gasPS2TestEvents[PS2_TEST_MAX_EVENTS];

//PS2TestDrawn's pointer image, 9 where it is drawn: TestHCP65KernalPS2.cpp has it too.
static const uint8	gauiPS2TestImage[PS2_TEST_IMAGE_WIDTH * PS2_TEST_IMAGE_HEIGHT] = { 9, 9, 0, 0, 9, 9, 9, 9, 0, 9, 9, 0 };

static const uint8	gauiPS2TestKeys[PS2_TEST_KEYS] = { 0x1C, PS2_KEYBOARD_BREAK, 0x1C, PS2_KEYBOARD_EXTENDED, 0x75, PS2_KEYBOARD_EXTENDED, PS2_KEYBOARD_BREAK, 0x75 };


static uint16	guiArgument;	//The program's argument, a number (KernalArgumentNumber).
static char		gszArguments[KERNAL_NUMBER_ARGUMENTS];	//A number as the arguments of a program it runs (KernalNumberArguments).


//////////////////////////////////////////////////////////////////////////
//
// The child, while the parent has port 1 open: port 1 is in use, port 2
// isn't.  It exits without closing port 2.
//
//////////////////////////////////////////////////////////////////////////
uint16 PS2TestChild(void)
{
	uint16	uiHandle;

	if (KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_1, &uiHandle) != KERNAL_DEVICE_IN_USE)
	{
		return 1;
	}
	if (KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_2, &uiHandle) != KERNAL_DEVICE_SUCCESS)
	{
		return 2;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// uiCommand sent to the keyboard, then uiLength bytes waited for, which
// must be puiExpected.
//
//////////////////////////////////////////////////////////////////////////
uint16 PS2TestCommand(uint16 uiHandle, uint8 uiCommand, const uint8* puiExpected, uint16 uiLength)
{
	uint32	uiDone;

	uiDone = 0;
	if ((KernalDeviceWrite(uiHandle, 0, &uiCommand, 1, &uiDone) != KERNAL_DEVICE_SUCCESS) || (uiDone != 1))
	{
		return 1;
	}
	if (KernalDeviceWait(uiHandle, uiLength, PS2_TEST_WAIT_TICKS) != KERNAL_DEVICE_SUCCESS)
	{
		return 2;
	}
	uiDone = 0;
	if ((KernalDeviceRead(uiHandle, 0, gauiPS2TestBuffer, sizeof(gauiPS2TestBuffer), &uiDone) != KERNAL_DEVICE_SUCCESS) || (uiDone != uiLength))
	{
		return 3;
	}
	if (memcmp(gauiPS2TestBuffer, puiExpected, uiLength) != 0)
	{
		return 4;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The board is there with its two units; the handles and arguments the
// driver refuses.
//
//////////////////////////////////////////////////////////////////////////
uint16 PS2TestOpen(uint16* puiPort1, uint16* puiPort2)
{
	SKernalDeviceInfo	sInfo;
	uint16				uiIndex;
	uint16				uiHandle;
	uint32				uiResult;

	for (uiIndex = 0; uiIndex < PS2_TEST_MAX_BOARDS; uiIndex++)
	{
		if (KernalDeviceInfo(uiIndex, &sInfo) != KERNAL_DEVICE_SUCCESS)
		{
			return 1;
		}
		if ((StringCompare(sInfo.szManufacturer, PS2_BOARD_MANUFACTURER) == 0) && (StringCompare(sInfo.szName, PS2_BOARD_NAME) == 0))
		{
			break;
		}
	}
	if ((sInfo.uiNumUnits != 2) || sInfo.uiOpen)
	{
		return 2;
	}
	if (KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, 2, &uiHandle) != KERNAL_DEVICE_BAD_UNIT)
	{
		return 3;
	}
	if ((KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_1, puiPort1) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_2, puiPort2) != KERNAL_DEVICE_SUCCESS))
	{
		return 4;
	}
	if (!KernalDeviceIsOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0))
	{
		return 5;
	}
	if ((KernalDeviceControl(*puiPort1, 99, 0, &uiResult) != KERNAL_DEVICE_NOT_SUPPORTED) ||
		(KernalDeviceWait(*puiPort1, 0, 1) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalDeviceWait(*puiPort1, PS2_BOARD_BUFFER_SIZE + 1, 1) != KERNAL_DEVICE_BAD_ARGUMENT))
	{
		return 6;
	}
	uiResult = 1;
	if ((KernalDeviceControl(*puiPort1, PS2_BOARD_GET_RX_COUNT, 0, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != 0))
	{
		return 7;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Nothing is in port 2: a byte sent to it fails.
//
//////////////////////////////////////////////////////////////////////////
uint16 PS2TestNothing(uint16 uiPort2)
{
	uint32	uiDone;
	uint8	uiReset;

	uiReset = PS2_KEYBOARD_RESET;
	uiDone = 1;
	if ((KernalDeviceWrite(uiPort2, 0, &uiReset, 1, &uiDone) != KERNAL_DEVICE_FAILED) || (uiDone != 0))
	{
		return 1;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The keyboard reset, scanning disabled, Num Lock's LED on, identified
// and scanning enabled again.  None of the clocks the sends make reaches
// the reads.
//
//////////////////////////////////////////////////////////////////////////
//noinspection DuplicatedCode: the test's steps, each with a failure of its own.
uint16 PS2TestCommands(uint16 uiPort1)
{
	static const uint8	auiReset[] = { PS2_KEYBOARD_ACK, PS2_KEYBOARD_BAT_OK };
	static const uint8	auiAck[] = { PS2_KEYBOARD_ACK };
	static const uint8	auiIdentity[] = { PS2_KEYBOARD_ACK, 0xAB, 0x83 };
	uint16	uiResult;

	uiResult = PS2TestCommand(uiPort1, PS2_KEYBOARD_RESET, auiReset, sizeof(auiReset));
	if (uiResult != 0)
	{
		return 10 + uiResult;
	}
	uiResult = PS2TestCommand(uiPort1, PS2_KEYBOARD_DISABLE, auiAck, sizeof(auiAck));
	if (uiResult != 0)
	{
		return 20 + uiResult;
	}
	uiResult = PS2TestCommand(uiPort1, PS2_KEYBOARD_SET_LEDS, auiAck, sizeof(auiAck));
	if (uiResult != 0)
	{
		return 30 + uiResult;
	}
	uiResult = PS2TestCommand(uiPort1, PS2_KEYBOARD_LED_NUM, auiAck, sizeof(auiAck));
	if (uiResult != 0)
	{
		return 40 + uiResult;
	}
	uiResult = PS2TestCommand(uiPort1, PS2_KEYBOARD_IDENTIFY, auiIdentity, sizeof(auiIdentity));
	if (uiResult != 0)
	{
		return 50 + uiResult;
	}
	uiResult = PS2TestCommand(uiPort1, PS2_KEYBOARD_ENABLE, auiAck, sizeof(auiAck));
	if (uiResult != 0)
	{
		return 60 + uiResult;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The keys the test presses arrive as their scan codes.
//
//////////////////////////////////////////////////////////////////////////
uint16 PS2TestKeys(uint16 uiPort1)
{
	uint32	uiDone;
	uint32	uiOverruns;

	if (KernalDeviceWait(uiPort1, PS2_TEST_KEYS, 2 * PS2_TEST_WAIT_TICKS) != KERNAL_DEVICE_SUCCESS)
	{
		return 1;
	}
	uiDone = 0;
	if ((KernalDeviceRead(uiPort1, 0, gauiPS2TestBuffer, sizeof(gauiPS2TestBuffer), &uiDone) != KERNAL_DEVICE_SUCCESS) || (uiDone != PS2_TEST_KEYS))
	{
		return 2;
	}
	if (memcmp(gauiPS2TestBuffer, gauiPS2TestKeys, PS2_TEST_KEYS) != 0)
	{
		return 3;
	}
	uiOverruns = 1;
	if ((KernalDeviceControl(uiPort1, PS2_BOARD_GET_OVERRUNS, 0, &uiOverruns) != KERNAL_DEVICE_SUCCESS) || (uiOverruns != 0))
	{
		return 4;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// With port 2 closed the child runs: it can have port 2 but not port 1.
//
//////////////////////////////////////////////////////////////////////////
uint16 PS2TestChildOwnership(uint16 uiPort2)
{
	uint16	uiExitCode;

	if (KernalDeviceClose(uiPort2) != KERNAL_DEVICE_SUCCESS)
	{
		return 1;
	}
	uiExitCode = 0xFFFF;
	if (KernalExecute(PS2_TEST_PATH, KernalNumberArguments(PS2_TEST_CHILD, gszArguments), &uiExitCode) != KERNAL_RESULT_EXITED)
	{
		return 2;
	}
	if (uiExitCode != 0)
	{
		return 10 + uiExitCode;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// TestHCP65KernalMouse's run: a keyboard in port 1 and a mouse (HCP65Lib's
// CHCP65PS2Mouse) in port 2, plugged in once the program says so (the
// kernal would have taken a mouse there at boot for its pointer).  The
// keyboard isn't a mouse.  The mouse starts, with its wheel.  The test then moves it 700 across and 300 up
// with the left button down and the wheel turned 3 away, then sends a
// packet that says it overflowed (which PS2MouseRead drops, so its 100
// each way never arrives), and after that lets the left button go,
// presses the right, moves it 40 back and 25 down and turns the wheel 1
// towards: all the rest arrives, added up.
//
//////////////////////////////////////////////////////////////////////////
uint16 PS2TestMouse(void)
{
	SPS2Mouse		sMouse;
	SPS2MouseMove	sMove;
	uint16			uiPort1;
	uint16			uiPort2;
	int16			iX;
	int16			iY;
	int16			iWheel;
	uint16			i;
	uint8			uiPressed;
	uint8			uiReleased;

	if ((KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_1, &uiPort1) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_2, &uiPort2) != KERNAL_DEVICE_SUCCESS))
	{
		return 1;
	}
	if (PS2MouseStart(&sMouse, uiPort1) != KERNAL_DEVICE_FAILED)
	{
		return 2;
	}
	KernalPutValue(PS2_TEST_PLUG);
	for (i = 0; i < PS2_TEST_PLUG_TRIES; i++)
	{
		if (PS2MouseStart(&sMouse, uiPort2) == KERNAL_DEVICE_SUCCESS)
		{
			break;
		}
	}
	if ((i == PS2_TEST_PLUG_TRIES) || (sMouse.uiPacketSize != 4) || (sMouse.uiHandle != uiPort2))
	{
		return 3;
	}

	iX = 0;
	iY = 0;
	iWheel = 0;
	uiPressed = 0;
	uiReleased = 0;
	for (i = 0; i < PS2_TEST_MOUSE_WAITS; i++)
	{
		KernalDeviceWait(uiPort2, sMouse.uiPacketSize, KERNAL_DEVICE_TICKS_PER_SECOND / 10);
		if (PS2MouseRead(&sMouse, &sMove) != KERNAL_DEVICE_SUCCESS)
		{
			return 4;
		}
		iX += sMove.iX;
		iY += sMove.iY;
		iWheel += sMove.iWheel;
		uiPressed |= sMove.uiPressed;
		uiReleased |= sMove.uiReleased;
		if ((iX == 660) && (iY == -275) && (iWheel == -2) && (sMove.uiButtons == PS2_MOUSE_PACKET_RIGHT))
		{
			break;
		}
	}
	if (i == PS2_TEST_MOUSE_WAITS)
	{
		return 5;
	}
	if ((uiPressed != (PS2_MOUSE_PACKET_LEFT | PS2_MOUSE_PACKET_RIGHT)) || (uiReleased != PS2_MOUSE_PACKET_LEFT))
	{
		return 6;
	}
	if ((KernalDeviceClose(uiPort2) != KERNAL_DEVICE_SUCCESS) || (KernalDeviceClose(uiPort1) != KERNAL_DEVICE_SUCCESS))
	{
		return 7;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether psEvent is what it should be.
//
//////////////////////////////////////////////////////////////////////////
static bool PS2TestIsEvent(const SKernalPointerEvent* psEvent, int16 iX, int16 iY, int8 iWheel, uint8 uiButtons, uint8 uiPressed, uint8 uiReleased, int16 iPlaceX, int16 iPlaceY)
{
	return (psEvent->iX == iX) && (psEvent->iY == iY) && (psEvent->iWheel == iWheel) && (psEvent->uiButtons == uiButtons) &&
		(psEvent->uiPressed == uiPressed) && (psEvent->uiReleased == uiReleased) && (psEvent->iPlaceX == iPlaceX) && (psEvent->iPlaceY == iPlaceY);
}


//////////////////////////////////////////////////////////////////////////
//
// Waits, a tenth of a second at a time, until the mouse's place's y is iY.
// False if it never is.
//
//////////////////////////////////////////////////////////////////////////
static bool PS2TestWaitForY(uint16 uiPort, int16 iY)
{
	uint32	uiPlace;
	uint16	i;

	for (i = 0; i < PS2_TEST_MOUSE_WAITS; i++)
	{
		KernalDeviceWait(uiPort, PS2_BOARD_BUFFER_SIZE, KERNAL_DEVICE_TICKS_PER_SECOND / 10);
		if ((KernalDeviceControl(uiPort, PS2_BOARD_GET_MOUSE_PLACE, 0, &uiPlace) == KERNAL_DEVICE_SUCCESS) && ((int16)(uiPlace >> 16) == iY))
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// TestHCP65KernalMouse's second part: the mouse started again by the
// driver for its events (PS2_BOARD_MOUSE_EVENTS), in bounds of 100 by 50
// and at 90, 10.  The test presses the left button moving it 30 across,
// moves it 4 and 4, then 2 and 2, lets the button go moving it 100 up,
// and turns the wheel 2 towards the hand, each a packet: four events, as
// the second move is added to the first, and the place kept in the
// bounds, each event's place where its packet left it.  Then it sends
// PS2_TEST_FULL_PACKETS packets, each a step down and the right button
// pressed or let go, while none is read: 16 events, the last of the
// packets that came when they were all waiting, which has both its
// changes and the last's place.
//
//////////////////////////////////////////////////////////////////////////
static uint16 PS2TestMouseEvents(void)
{
	uint16	uiPort;
	uint32	uiResult;
	uint32	uiDone;
	int16	iY;
	uint16	i;

	if (KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_2, &uiPort) != KERNAL_DEVICE_SUCCESS)
	{
		return 1;
	}
	uiResult = 0;
	if ((KernalDeviceControl(uiPort, PS2_BOARD_START_MOUSE, PS2_BOARD_MOUSE_EVENTS, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != 4))
	{
		return 2;
	}
	if ((KernalDeviceControl(uiPort, PS2_BOARD_SET_MOUSE_BOUNDS, 0, &uiResult) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalDeviceControl(uiPort, PS2_BOARD_SET_MOUSE_BOUNDS, 100 | ((uint32)50 << 16), &uiResult) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceControl(uiPort, PS2_BOARD_SET_MOUSE_PLACE, 90 | ((uint32)10 << 16), &uiResult) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceControl(uiPort, PS2_BOARD_GET_MOUSE_PLACE, 0, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != (90 | ((uint32)10 << 16))))
	{
		return 3;
	}
	KernalPutValue(PS2_TEST_EVENTS_READY);

	//The four events, the second move added to the first.
	for (i = 0; i < PS2_TEST_MOUSE_WAITS; i++)
	{
		KernalDeviceWait(uiPort, 4, KERNAL_DEVICE_TICKS_PER_SECOND / 10);
		if ((KernalDeviceControl(uiPort, PS2_BOARD_GET_RX_COUNT, 0, &uiResult) == KERNAL_DEVICE_SUCCESS) && (uiResult >= 4))
		{
			break;
		}
	}
	if (i == PS2_TEST_MOUSE_WAITS)
	{
		return 4;
	}
	uiDone = 0;
	if ((KernalDeviceRead(uiPort, 0, gasPS2TestEvents, sizeof(gasPS2TestEvents), &uiDone) != KERNAL_DEVICE_SUCCESS) || (uiDone != 4 * sizeof(SKernalPointerEvent)))
	{
		return 5;
	}
	if (!PS2TestIsEvent(&gasPS2TestEvents[0], 30, 0, 0, PS2_MOUSE_PACKET_LEFT, PS2_MOUSE_PACKET_LEFT, 0, 99, 10))
	{
		return 60;
	}
	if (!PS2TestIsEvent(&gasPS2TestEvents[1], 6, 6, 0, PS2_MOUSE_PACKET_LEFT, 0, 0, 99, 16))
	{
		return 61;
	}
	if (!PS2TestIsEvent(&gasPS2TestEvents[2], 0, -100, 0, 0, 0, PS2_MOUSE_PACKET_LEFT, 99, 0))
	{
		return 62;
	}
	if (!PS2TestIsEvent(&gasPS2TestEvents[3], 0, 0, 2, 0, 0, 0, 99, 0))
	{
		return 63;
	}
	if ((KernalDeviceControl(uiPort, PS2_BOARD_GET_MOUSE_PLACE, 0, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != 99))
	{
		return 7;
	}

	//Filled: the packets after the 15th are the last event.
	KernalPutValue(PS2_TEST_FULL_READY);
	if (!PS2TestWaitForY(uiPort, PS2_TEST_FULL_PACKETS))
	{
		return 8;
	}
	uiDone = 0;
	if ((KernalDeviceRead(uiPort, 0, gasPS2TestEvents, sizeof(gasPS2TestEvents), &uiDone) != KERNAL_DEVICE_SUCCESS) || (uiDone != 16 * sizeof(SKernalPointerEvent)))
	{
		return 9;
	}
	for (i = 0; i < 15; i++)
	{
		if (!PS2TestIsEvent(&gasPS2TestEvents[i], 0, 1, 0, (i & 1) ? 0 : PS2_MOUSE_PACKET_RIGHT, (i & 1) ? 0 : PS2_MOUSE_PACKET_RIGHT, (i & 1) ? PS2_MOUSE_PACKET_RIGHT : 0, 99, (int16)(i + 1)))
		{
			return 10;
		}
	}
	iY = PS2_TEST_FULL_PACKETS - 15;
	if (!PS2TestIsEvent(&gasPS2TestEvents[15], 0, iY, 0, 0, PS2_MOUSE_PACKET_RIGHT, PS2_MOUSE_PACKET_RIGHT, 99, PS2_TEST_FULL_PACKETS))
	{
		return 11;
	}
	if (KernalDeviceClose(uiPort) != KERNAL_DEVICE_SUCCESS)
	{
		return 12;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Waits, a frame at a time, until the pointer is at iX, iY.  False if it
// never is.
//
//////////////////////////////////////////////////////////////////////////
static bool PS2TestWaitForPointer(int16 iX, int16 iY)
{
	int16	iAtX;
	int16	iAtY;
	uint16	i;

	for (i = 0; i < PS2_TEST_POINTER_FRAMES; i++)
	{
		if ((KernalScreenGetPointer(&iAtX, &iAtY) == KERNAL_DEVICE_SUCCESS) && (iAtX == iX) && (iAtY == iY))
		{
			return true;
		}
		KernalScreenWaitBlank(KERNAL_DEVICE_TICKS_PER_SECOND / 10);
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's pointer (TestHCP65KernalPointer), with the Video Board and
// a mouse plugged into port 2 once the program says so:
//  - Its calls are the picture's.  With nothing in port 2 at boot the
//    kernal didn't take it: the program can open it, and the pointer
//    can't start while it has it.  Once started, after the mouse is
//    plugged in, the port is the kernal's.
//  - It starts in the middle of 640 by 480.  The test presses the left
//    button moving it 30 across and 20 up, then moves it 1000 across, a
//    packet of 255 at most, then 1 down: two events, read one at a time,
//    the second the moves added up, each with the place its packet left;
//    and the pointer at the right edge.
//  - A smaller mode keeps it in the picture, a larger one where it is.
//  - The test lets the button go moving it 5 and 5.  Text set, then a
//    mode again: the event went, and the pointer is where it was.
//
//////////////////////////////////////////////////////////////////////////
static uint16 PS2TestPointer(void)
{
	SKernalPointerEvent	sEvent;
	uint16				uiPort;
	uint16				uiRead;
	uint16				i;
	int16				iX;
	int16				iY;

	if ((KernalScreenStartPointer() != KERNAL_DEVICE_NOT_OPEN) || (KernalScreenGetPointer(&iX, &iY) != KERNAL_DEVICE_NOT_OPEN))
	{
		return 1;
	}
	if ((KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_2, &uiPort) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetMode(KERNAL_SCREEN_640_480) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenStartPointer() != KERNAL_DEVICE_IN_USE) || (KernalScreenGetPointer(&iX, &iY) != KERNAL_DEVICE_NOT_OPEN) ||
		(KernalScreenReadPointer(&sEvent, 1, &uiRead) != KERNAL_DEVICE_NOT_OPEN) || (KernalDeviceClose(uiPort) != KERNAL_DEVICE_SUCCESS))
	{
		return 2;
	}
	KernalPutValue(PS2_TEST_PLUG);
	for (i = 0; i < PS2_TEST_PLUG_TRIES; i++)
	{
		if (KernalScreenStartPointer() == KERNAL_DEVICE_SUCCESS)
		{
			break;
		}
	}
	if ((i == PS2_TEST_PLUG_TRIES) || (KernalScreenStartPointer() != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_2, &uiPort) != KERNAL_DEVICE_IN_USE))
	{
		return 3;
	}
	if ((KernalScreenGetPointer(&iX, &iY) != KERNAL_DEVICE_SUCCESS) || (iX != 320) || (iY != 240) ||
		(KernalScreenReadPointer(&sEvent, 1, &uiRead) != KERNAL_DEVICE_SUCCESS) || (uiRead != 0))
	{
		return 4;
	}

	//Two events, the second's packets added up.
	KernalPutValue(PS2_TEST_POINTER_MOVE);
	if (!PS2TestWaitForPointer(639, 221))
	{
		return 5;
	}
	if ((KernalScreenReadPointer(&sEvent, 1, &uiRead) != KERNAL_DEVICE_SUCCESS) || (uiRead != 1) ||
		!PS2TestIsEvent(&sEvent, 30, -20, 0, PS2_MOUSE_PACKET_LEFT, PS2_MOUSE_PACKET_LEFT, 0, 350, 220))
	{
		return 6;
	}
	if ((KernalScreenReadPointer(gasPS2TestEvents, PS2_TEST_MAX_EVENTS, &uiRead) != KERNAL_DEVICE_SUCCESS) || (uiRead != 1) ||
		!PS2TestIsEvent(&gasPS2TestEvents[0], 1000, 1, 0, PS2_MOUSE_PACKET_LEFT, 0, 0, 639, 221))
	{
		return 7;
	}

	//Kept in the picture.
	if ((KernalScreenSetMode(KERNAL_SCREEN_320_240) != KERNAL_DEVICE_SUCCESS) || (KernalScreenGetPointer(&iX, &iY) != KERNAL_DEVICE_SUCCESS) ||
		(iX != 319) || (iY != 221))
	{
		return 8;
	}
	if ((KernalScreenSetMode(KERNAL_SCREEN_640_480) != KERNAL_DEVICE_SUCCESS) || (KernalScreenGetPointer(&iX, &iY) != KERNAL_DEVICE_SUCCESS) ||
		(iX != 319) || (iY != 221))
	{
		return 9;
	}

	//The events go with the picture; the place stays.
	KernalPutValue(PS2_TEST_POINTER_AGAIN);
	if (!PS2TestWaitForPointer(324, 226))
	{
		return 10;
	}
	if ((KernalScreenSetText() != KERNAL_DEVICE_SUCCESS) || (KernalScreenGetPointer(&iX, &iY) != KERNAL_DEVICE_NOT_OPEN))
	{
		return 11;
	}
	if ((KernalScreenSetMode(KERNAL_SCREEN_640_480) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenReadPointer(gasPS2TestEvents, PS2_TEST_MAX_EVENTS, &uiRead) != KERNAL_DEVICE_SUCCESS) || (uiRead != 0) ||
		(KernalScreenGetPointer(&iX, &iY) != KERNAL_DEVICE_SUCCESS) || (iX != 324) || (iY != 226))
	{
		return 12;
	}
	KernalScreenSetText();
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Both frames filled with PS2_TEST_BACKGROUND in palette uiPalette.
//
//////////////////////////////////////////////////////////////////////////
static bool PS2TestFillFrames(uint16 uiPalette)
{
	return (KernalScreenSetPalette(uiPalette) == KERNAL_DEVICE_SUCCESS) &&
		(KernalScreenFill(0, 0, 640, 480, PS2_TEST_BACKGROUND, false) == KERNAL_DEVICE_SUCCESS) &&
		(KernalScreenFlip() == KERNAL_DEVICE_SUCCESS) && (KernalScreenWaitBlank(KERNAL_DEVICE_TICKS_PER_SECOND) == KERNAL_DEVICE_SUCCESS) &&
		(KernalScreenFill(0, 0, 640, 480, PS2_TEST_BACKGROUND, false) == KERNAL_DEVICE_SUCCESS);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the frame being drawn is PS2_TEST_BACKGROUND in palette
// uiPalette in the uiWidth by uiHeight pixels from (iX, iY): the pointer
// is never found there.
//
//////////////////////////////////////////////////////////////////////////
static bool PS2TestIsBackground(int16 iX, int16 iY, uint16 uiWidth, uint16 uiHeight, uint16 uiPalette)
{
	uint32	uiOffset;
	uint16	x;
	uint16	y;

	for (y = 0; y < uiHeight; y++)
	{
		uiOffset = (uint32)(iY + y) * 640 + iX;
		if ((KernalScreenRead(uiOffset, gauiPS2TestRow, uiWidth) != KERNAL_DEVICE_SUCCESS) ||
			(KernalScreenReadNumbers(uiOffset, &gauiPS2TestRow[20], uiWidth) != KERNAL_DEVICE_SUCCESS))
		{
			return false;
		}
		for (x = 0; x < uiWidth; x++)
		{
			if ((gauiPS2TestRow[x] != PS2_TEST_BACKGROUND) || (gauiPS2TestRow[20 + x] != uiPalette))
			{
				return false;
			}
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal drawing its pointer (TestHCP65KernalPointerDrawn), which
// looks at the frame shown each time the program puts a value, and moves
// the mouse when it has seen what it should:
//  - Showing it is the picture's, once it is started.  The frames are
//    filled with a palette of the program's, the pointer's arrow drawn
//    with palette 0.
//  - Shown, the arrow is in the middle; the test moves it 40 and 30, and
//    sees it there, without the program flipping; then 1 across.  The
//    program's frame never has it.
//  - The images a mode's blank can move: 16 by 16 in 640 by 480, not in
//    800 by 600, which takes 10 by 10 at 20MHz.
//  - An image of the program's, transparent, its hot spot at (1, 1).  The
//    images and hot spots it can't be.
//  - A flip: the image is in the frame shown, and taken out of the one the
//    program has after.  The test sees it at the edges, cut.
//  - Hidden: no pointer.  Text, then a mode: none until it is shown, and
//    then the arrow again.
//
//////////////////////////////////////////////////////////////////////////
//noinspection DuplicatedCode: the test's steps, each with a failure of its own.
static uint16 PS2TestDrawn(void)
{
	uint16	uiPalette;
	uint16	uiImage;
	uint16	uiOther;

	if (KernalScreenShowPointer(true) != KERNAL_DEVICE_NOT_OPEN)
	{
		return 1;
	}
	if ((KernalScreenSetMode(KERNAL_SCREEN_640_480) != KERNAL_DEVICE_SUCCESS) || (KernalScreenShowPointer(true) != KERNAL_DEVICE_NOT_OPEN) ||
		(KernalScreenSetPointerImage(0, 0, 0) != KERNAL_DEVICE_SUCCESS))
	{
		return 2;
	}
	//The images a mode's blank can move: 16 by 16 in 640 by 480 but not in 800 by 600, which takes 10 by 10 at 20MHz.
	if ((KernalScreenAddImage(gauiPS2TestWide, 16, 16, KERNAL_IMAGE_TRANSPARENT, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenAddImage(gauiPS2TestWide, 10, 10, KERNAL_IMAGE_TRANSPARENT, KERNAL_SCREEN_NO_PALETTE, &uiOther) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetPointerImage(uiImage, 15, 15) != KERNAL_DEVICE_SUCCESS) || (KernalScreenSetMode(KERNAL_SCREEN_800_600) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetPointerImage(uiImage, 0, 0) != KERNAL_DEVICE_BAD_ARGUMENT) || (KernalScreenSetPointerImage(uiOther, 9, 9) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetMode(KERNAL_SCREEN_640_480) != KERNAL_DEVICE_SUCCESS) || (KernalScreenSetPointerImage(0, 0, 0) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenRemoveImage(uiImage, NULL) != KERNAL_DEVICE_SUCCESS) || (KernalScreenRemoveImage(uiOther, NULL) != KERNAL_DEVICE_SUCCESS))
	{
		return 21;
	}
	if ((KernalScreenRequestPalette(&uiPalette) != KERNAL_DEVICE_SUCCESS) || !PS2TestFillFrames(uiPalette))
	{
		return 3;
	}
	if ((KernalScreenStartPointer() != KERNAL_DEVICE_SUCCESS) || (KernalScreenShowPointer(true) != KERNAL_DEVICE_SUCCESS))
	{
		return 4;
	}

	//The arrow, moved without a flip.
	KernalPutValue(PS2_TEST_DRAWN_SHOWN);
	if (!PS2TestWaitForPointer(361, 270))
	{
		return 5;
	}
	if (!PS2TestIsBackground(361, 270, 8, 12, uiPalette) || !PS2TestIsBackground(320, 240, 8, 12, uiPalette))
	{
		return 6;
	}

	//An image of the program's.
	if ((KernalScreenAddImage(gauiPS2TestImage, PS2_TEST_IMAGE_WIDTH, PS2_TEST_IMAGE_HEIGHT, KERNAL_IMAGE_TRANSPARENT, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_SUCCESS))
	{
		return 7;
	}
	if ((KernalScreenSetPointerImage(uiImage, PS2_TEST_IMAGE_WIDTH, 0) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenSetPointerImage(uiImage, 0, PS2_TEST_IMAGE_HEIGHT) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenSetPointerImage((uint16)(uiImage + 1), 0, 0) != KERNAL_DEVICE_BAD_HANDLE))
	{
		return 8;
	}
	if ((KernalScreenAddImage(gauiPS2TestImage, PS2_TEST_IMAGE_WIDTH, PS2_TEST_IMAGE_HEIGHT, 0, KERNAL_SCREEN_NO_PALETTE, &uiOther) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetPointerImage(uiOther, 0, 0) != KERNAL_DEVICE_BAD_ARGUMENT) || (KernalScreenRemoveImage(uiOther, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenAddImage(gauiPS2TestWide, 17, 1, KERNAL_IMAGE_TRANSPARENT, KERNAL_SCREEN_NO_PALETTE, &uiOther) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetPointerImage(uiOther, 0, 0) != KERNAL_DEVICE_BAD_ARGUMENT) || (KernalScreenRemoveImage(uiOther, NULL) != KERNAL_DEVICE_SUCCESS))
	{
		return 9;
	}
	if (KernalScreenSetPointerImage(uiImage, 1, 1) != KERNAL_DEVICE_SUCCESS)
	{
		return 10;
	}
	KernalPutValue(PS2_TEST_DRAWN_IMAGE);
	if (!PS2TestWaitForPointer(361, 271))
	{
		return 11;
	}

	//A flip shows it, and the program's frame hasn't it after.
	if ((KernalScreenFlip() != KERNAL_DEVICE_SUCCESS) || (KernalScreenWaitBlank(KERNAL_DEVICE_TICKS_PER_SECOND) != KERNAL_DEVICE_SUCCESS))
	{
		return 12;
	}
	if (!PS2TestIsBackground(360, 270, PS2_TEST_IMAGE_WIDTH, PS2_TEST_IMAGE_HEIGHT, uiPalette))
	{
		return 13;
	}
	KernalPutValue(PS2_TEST_DRAWN_FLIPPED);
	if (!PS2TestWaitForPointer(300, 250))
	{
		return 14;
	}

	//Hidden.
	if (KernalScreenShowPointer(false) != KERNAL_DEVICE_SUCCESS)
	{
		return 15;
	}
	KernalPutValue(PS2_TEST_DRAWN_HIDDEN);
	if (!PS2TestWaitForPointer(300, 251))
	{
		return 16;
	}

	//Text and a mode again: hidden, and the arrow once shown.
	if ((KernalScreenShowPointer(true) != KERNAL_DEVICE_SUCCESS) || (KernalScreenSetText() != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetMode(KERNAL_SCREEN_640_480) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenRequestPalette(&uiPalette) != KERNAL_DEVICE_SUCCESS) || !PS2TestFillFrames(uiPalette))
	{
		return 17;
	}
	KernalPutValue(PS2_TEST_DRAWN_AGAIN);
	if (!PS2TestWaitForPointer(300, 252))
	{
		return 18;
	}
	if (KernalScreenShowPointer(true) != KERNAL_DEVICE_SUCCESS)
	{
		return 19;
	}
	KernalPutValue(PS2_TEST_DRAWN_ARROW);
	if (!PS2TestWaitForPointer(300, 253))
	{
		return 20;
	}
	KernalScreenSetText();
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The PS2 Board driver's test (TestHCP65KernalPS2 runs it).
// Exits 0 if everything did what it should, otherwise 100 times the step
// that failed plus which check in it.  Run with PS2_TEST_CHILD it is the
// child (PS2TestChild), and with PS2_TEST_MOUSE the mouse's tests
// (PS2TestMouse, then PS2TestMouseEvents), which exit 700 and 800 and the
// check; with PS2_TEST_POINTER the kernal's pointer's (PS2TestPointer),
// which exits 900 and the check, and with PS2_TEST_DRAWN its drawing
// (PS2TestDrawn), 1000 and the check.
//
//////////////////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////
//
// TestHCP65KernalPointerFull's program on MPU1, whose screen calls run on
// MPU0, which has the Video Board and the PS2 Board: the picture, the
// pointer started and shown, in the middle; then the test presses the
// left button moving it 10 across and 5 down, an event where it went;
// and moves it 2 across, which it doesn't read.  It ends with the button
// down and an event waiting, and its picture goes back to the text.
//
//////////////////////////////////////////////////////////////////////////
static uint16 PS2TestFullSatellite(void)
{
	uint16	uiPalette;
	uint16	uiRead;
	int16	iX;
	int16	iY;

	if ((KernalProgramID() >> KERNAL_PROGRAM_PROCESSOR_SHIFT) != 1)
	{
		return 1;
	}
	if ((KernalScreenSetMode(KERNAL_SCREEN_640_480) != KERNAL_DEVICE_SUCCESS) || (KernalScreenRequestPalette(&uiPalette) != KERNAL_DEVICE_SUCCESS) ||
		!PS2TestFillFrames(uiPalette))
	{
		return 2;
	}
	if ((KernalScreenStartPointer() != KERNAL_DEVICE_SUCCESS) || (KernalScreenShowPointer(true) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenGetPointer(&iX, &iY) != KERNAL_DEVICE_SUCCESS) || (iX != 320) || (iY != 240))
	{
		return 3;
	}
	KernalPutValue(PS2_TEST_FULL_SHOWN);
	if (!PS2TestWaitForPointer(330, 245))
	{
		return 4;
	}
	if ((KernalScreenReadPointer(gasPS2TestEvents, PS2_TEST_MAX_EVENTS, &uiRead) != KERNAL_DEVICE_SUCCESS) || (uiRead != 1) ||
		!PS2TestIsEvent(&gasPS2TestEvents[0], 10, 5, 0, PS2_MOUSE_PACKET_LEFT, PS2_MOUSE_PACKET_LEFT, 0, 330, 245))
	{
		return 5;
	}
	KernalPutValue(PS2_TEST_FULL_LEAVE);
	if (!PS2TestWaitForPointer(332, 245))
	{
		return 6;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's pointer on Mainboard Full and passed between programs
// (TestHCP65KernalPointerFull): the kernal took the mouse in port 2 at
// boot, so no program can open the port and MPU1's first pointer call
// doesn't wait for the mouse.  This, on MPU0, runs PS2TestFullSatellite
// on MPU1 and waits for it.  Then it has the picture: the pointer is
// where MPU1's program left it, hidden, and its event left unread is gone;
// the test lets the button go moving it 5 and 5, an event where it went;
// shown again, the arrow is there, and the test moves it once more.
//
//////////////////////////////////////////////////////////////////////////
static uint16 PS2TestFull(void)
{
	uint16	uiPort;
	uint16	uiProgram;
	uint16	uiExitCode;
	uint16	uiPalette;
	uint16	uiRead;
	int16	iX;
	int16	iY;

	if (KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_2, &uiPort) != KERNAL_DEVICE_IN_USE)
	{
		return 1;
	}
	if (KernalStartProgram(PS2_TEST_PATH, KernalNumberArguments(PS2_TEST_FULL_SATELLITE, gszArguments), KERNAL_START_ON(1), &uiProgram) != KERNAL_RESULT_SUCCESS)
	{
		return 2;
	}
	if (KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) != KERNAL_RESULT_EXITED)
	{
		return 3;
	}
	if (uiExitCode != 0)
	{
		return 100 + uiExitCode;
	}

	if ((KernalScreenSetMode(KERNAL_SCREEN_640_480) != KERNAL_DEVICE_SUCCESS) || (KernalScreenRequestPalette(&uiPalette) != KERNAL_DEVICE_SUCCESS) ||
		!PS2TestFillFrames(uiPalette))
	{
		return 4;
	}
	if ((KernalScreenGetPointer(&iX, &iY) != KERNAL_DEVICE_SUCCESS) || (iX != 332) || (iY != 245) ||
		(KernalScreenReadPointer(gasPS2TestEvents, PS2_TEST_MAX_EVENTS, &uiRead) != KERNAL_DEVICE_SUCCESS) || (uiRead != 0))
	{
		return 5;
	}
	KernalPutValue(PS2_TEST_FULL_HIDDEN);
	if (!PS2TestWaitForPointer(337, 250))
	{
		return 6;
	}
	if ((KernalScreenReadPointer(gasPS2TestEvents, PS2_TEST_MAX_EVENTS, &uiRead) != KERNAL_DEVICE_SUCCESS) || (uiRead != 1) ||
		!PS2TestIsEvent(&gasPS2TestEvents[0], 5, 5, 0, 0, 0, PS2_MOUSE_PACKET_LEFT, 337, 250))
	{
		return 7;
	}
	if (KernalScreenShowPointer(true) != KERNAL_DEVICE_SUCCESS)
	{
		return 8;
	}
	KernalPutValue(PS2_TEST_FULL_AGAIN);
	if (!PS2TestWaitForPointer(338, 250))
	{
		return 9;
	}
	KernalScreenSetText();
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The emulator keeping the kernal's pointer under the host's
// (TestHCP65KernalPointerFollow): the test only points, at (100, 80),
// (110, 85) and (130, 90), and the pointer goes there from the middle.
// Hidden, the mouse moves it to the top left; shown, it comes back to the
// point, and once the test has seen it drawn there it points a pixel on.
// After text and a mode, hidden, the mouse moves 50 across and the point
// 70 and 60 (251, 150); shown, it comes to the point (201, 150), and a
// pixel on again.
//
//////////////////////////////////////////////////////////////////////////
//noinspection DuplicatedCode: the test's steps, each with a failure of its own.
static uint16 PS2TestFollow(void)
{
	uint16	uiPalette;

	if ((KernalScreenSetMode(KERNAL_SCREEN_640_480) != KERNAL_DEVICE_SUCCESS) || (KernalScreenRequestPalette(&uiPalette) != KERNAL_DEVICE_SUCCESS) ||
		!PS2TestFillFrames(uiPalette))
	{
		return 1;
	}
	if ((KernalScreenStartPointer() != KERNAL_DEVICE_SUCCESS) || (KernalScreenShowPointer(true) != KERNAL_DEVICE_SUCCESS))
	{
		return 2;
	}
	KernalPutValue(PS2_TEST_FOLLOW_SHOWN);
	if (!PS2TestWaitForPointer(130, 90))
	{
		return 3;
	}

	//From an edge.
	if (KernalScreenShowPointer(false) != KERNAL_DEVICE_SUCCESS)
	{
		return 4;
	}
	KernalPutValue(PS2_TEST_FOLLOW_HIDDEN);
	if (!PS2TestWaitForPointer(0, 0))
	{
		return 5;
	}
	if (KernalScreenShowPointer(true) != KERNAL_DEVICE_SUCCESS)
	{
		return 6;
	}
	KernalPutValue(PS2_TEST_FOLLOW_EDGE);
	if (!PS2TestWaitForPointer(131, 90))
	{
		return 7;
	}

	//After the screen is started again.
	KernalScreenSetText();
	if ((KernalScreenSetMode(KERNAL_SCREEN_640_480) != KERNAL_DEVICE_SUCCESS) || (KernalScreenRequestPalette(&uiPalette) != KERNAL_DEVICE_SUCCESS) ||
		!PS2TestFillFrames(uiPalette))
	{
		return 8;
	}
	KernalPutValue(PS2_TEST_FOLLOW_AGAIN);
	if (!PS2TestWaitForPointer(251, 150))
	{
		return 9;
	}
	if (KernalScreenShowPointer(true) != KERNAL_DEVICE_SUCCESS)
	{
		return 10;
	}
	KernalPutValue(PS2_TEST_FOLLOW_SHOWN_AGAIN);
	if (!PS2TestWaitForPointer(202, 150))
	{
		return 11;
	}
	KernalScreenSetText();
	return 0;
}


int main(int argc, char** argv)
{
	uint16	uiPort1;
	uint16	uiPort2;
	uint16	uiResult;

	guiArgument = KernalArgumentNumber(argc, argv);
	if (guiArgument == PS2_TEST_CHILD)
	{
		return PS2TestChild();
	}
	if (guiArgument == PS2_TEST_MOUSE)
	{
		uiResult = PS2TestMouse();
		if (uiResult != 0)
		{
			return 700 + uiResult;
		}
		uiResult = PS2TestMouseEvents();
		return (uiResult != 0) ? 800 + uiResult : 0;
	}
	if (guiArgument == PS2_TEST_POINTER)
	{
		uiResult = PS2TestPointer();
		return (uiResult != 0) ? 900 + uiResult : 0;
	}
	if (guiArgument == PS2_TEST_FULL_SATELLITE)
	{
		return PS2TestFullSatellite();
	}
	if (guiArgument == PS2_TEST_FULL)
	{
		uiResult = PS2TestFull();
		return (uiResult != 0) ? 1100 + uiResult : 0;
	}
	if (guiArgument == PS2_TEST_FOLLOW)
	{
		uiResult = PS2TestFollow();
		return (uiResult != 0) ? 1200 + uiResult : 0;
	}
	if (guiArgument == PS2_TEST_DRAWN)
	{
		uiResult = PS2TestDrawn();
		return (uiResult != 0) ? 1000 + uiResult : 0;
	}

	uiResult = PS2TestOpen(&uiPort1, &uiPort2);
	if (uiResult != 0)
	{
		return 100 + uiResult;
	}
	uiResult = PS2TestNothing(uiPort2);
	if (uiResult != 0)
	{
		return 200 + uiResult;
	}
	uiResult = PS2TestCommands(uiPort1);
	if (uiResult != 0)
	{
		return 300 + uiResult;
	}
	uiResult = PS2TestKeys(uiPort1);
	if (uiResult != 0)
	{
		return 400 + uiResult;
	}
	uiResult = PS2TestChildOwnership(uiPort2);
	if (uiResult != 0)
	{
		return 500 + uiResult;
	}

	//Closing it lets the board go.
	if ((KernalDeviceClose(uiPort1) != KERNAL_DEVICE_SUCCESS) || KernalDeviceIsOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0))
	{
		return 600;
	}
	return 0;
}

