#include "HCP65Lib/HCP65PS2.h"
#include "HCP65Lib/HCP65PS2Keyboard.h"
#include "HCP65Lib/HCP65PS2Mouse.h"
#include "TestLib/Assert.h"
#include "TestHCP65Machine.h"


//////////////////////////////////////////////////////////////////////////
//
// The computer sends uiByte to pcPort's far end as a driver does through
// the GPIO: Clock low for 150us, Data low, Clock let go (the request to
// send), then each bit while the far end holds Clock low, and Data let go
// for the stop bit.  True if the far end acknowledged (Data low on its
// eleventh clock).
//
//////////////////////////////////////////////////////////////////////////
static bool TestHCP65PS2Send(CHCP65PS2Port* pcPort, uint8 uiByte)
{
	uint64	uiTick;
	uint64	uiEnd;
	uint16	uiFrame;
	int		iOnes;
	int		iFall;
	int		i;
	bool	bClock;
	bool	bAcknowledged;

	iOnes = 0;
	for (i = 0; i < 8; i++)
	{
		iOnes += (uiByte >> i) & 1;
	}
	uiFrame = (uint16)(uiByte | ((iOnes & 1) ? 0 : 0x100) | 0x200);

	uiTick = pcPort->GetTick();
	pcPort->SetBoardDrive(true, false);
	uiTick += 150;
	pcPort->CatchUp(uiTick);
	pcPort->SetBoardDrive(true, true);
	pcPort->SetBoardDrive(false, true);

	bAcknowledged = false;
	iFall = 0;
	bClock = pcPort->IsClockHigh();
	for (uiEnd = uiTick + 3000; uiTick < uiEnd; uiTick++)
	{
		pcPort->CatchUp(uiTick);
		if (bClock && !pcPort->IsClockHigh())
		{
			iFall++;
			if (iFall <= 10)
			{
				pcPort->SetBoardDrive(false, ((uiFrame >> (iFall - 1)) & 1) == 0);
			}
			else if (iFall == 11)
			{
				bAcknowledged = !pcPort->IsDataHigh();
			}
		}
		bClock = pcPort->IsClockHigh();
	}
	return bAcknowledged;
}


//////////////////////////////////////////////////////////////////////////
//
// One PS/2 port on its own, in microseconds: the far end's frames, the
// packet and code they make, the FIFO, the computer inhibiting the far
// end, and the computer sending it a byte.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65PS2Port(void)
{
	CHCP65PS2Port	cPort;
	uint8			auiBytes[4];
	uint64			uiStart;
	uint8			uiByte;
	int				i;

	cPort.Init();
	cPort.SetHeld(false);
	AssertTrue(cPort.IsClockHigh());
	AssertTrue(cPort.IsDataHigh());
	AssertLong((int64)HCP65_NEVER, (int64)cPort.NextEvent());

	//$1C (A) goes once the gap after power on is over: bit n's Clock is low from 1020 + 80n to 1060 + 80n.  The packet
	//ends 630 after the last rise, and the code 6700 after that.
	cPort.HostSend((const uint8*)"\x1C", 1);
	AssertLong(1000, (int64)cPort.NextEvent());
	cPort.CatchUp(1859);
	AssertFalse(cPort.IsClockHigh());
	cPort.CatchUp(1860);
	AssertTrue(cPort.IsClockHigh());
	AssertSize(0, cPort.NumHostToSend());
	cPort.CatchUp(2489);
	AssertFalse(cPort.IsPacketWaiting());
	AssertFalse(cPort.IsOutputReady());
	cPort.CatchUp(2490);
	AssertTrue(cPort.IsPacketWaiting());
	AssertTrue(cPort.IsOutputReady());
	AssertFalse(cPort.IsCodeWaiting());
	AssertInt(0x1C, cPort.ReadFIFO());
	AssertFalse(cPort.IsOutputReady());
	AssertInt(0x1C, cPort.ReadFIFO());
	cPort.CatchUp(9189);
	AssertFalse(cPort.IsCodeWaiting());
	cPort.CatchUp(9190);
	AssertTrue(cPort.IsCodeWaiting());
	cPort.ClearWaiting();
	AssertFalse(cPort.IsPacketWaiting());
	AssertFalse(cPort.IsCodeWaiting());

	//E0 70 (Insert) is two packets, 1000 apart, and one code.
	cPort.HostSend((const uint8*)"\xE0\x70", 2);
	cPort.CatchUp(9190 + 860 + 630);
	AssertTrue(cPort.IsPacketWaiting());
	cPort.ClearWaiting();
	cPort.CatchUp(9190 + 860 + 1000 + 860 + 630 - 1);
	AssertFalse(cPort.IsPacketWaiting());
	cPort.CatchUp(9190 + 860 + 1000 + 860 + 630);
	AssertTrue(cPort.IsPacketWaiting());
	cPort.CatchUp(9190 + 860 + 1000 + 860 + 630 + 6700 - 1);
	AssertFalse(cPort.IsCodeWaiting());
	cPort.CatchUp(9190 + 860 + 1000 + 860 + 630 + 6700);
	AssertTrue(cPort.IsCodeWaiting());
	AssertInt(0xE0, cPort.ReadFIFO());
	AssertInt(0x70, cPort.ReadFIFO());
	AssertFalse(cPort.IsOutputReady());
	cPort.ClearWaiting();

	//The computer holds Clock low: the far end waits.  Holding it is a fall of Clock that shifts and starts a packet,
	//but the far end's frame follows within the packet's quiet, so its last eleven bits are the byte.
	uiStart = cPort.GetTick() + 10000;
	cPort.CatchUp(uiStart);
	cPort.SetBoardDrive(true, false);
	cPort.HostSend((const uint8*)"\x55", 1);
	cPort.CatchUp(uiStart + 5000);
	AssertSize(1, cPort.NumHostToSend());
	AssertFalse(cPort.IsPacketWaiting());
	cPort.SetBoardDrive(false, false);
	cPort.CatchUp(uiStart + 5050 + 860 + 630);
	AssertSize(0, cPort.NumHostToSend());
	AssertTrue(cPort.IsPacketWaiting());
	AssertInt(0x55, cPort.ReadFIFO());
	AssertFalse(cPort.IsOutputReady());
	cPort.ClearWaiting();

	//Clock held low in the middle of a frame gives it up (at the next bit's Clock low); it is sent again after the gap.
	//What the computer did makes a packet of its own first, which the driver must throw away.
	uiStart = cPort.GetTick() + 10000;
	cPort.CatchUp(uiStart);
	cPort.HostSend((const uint8*)"\xAA", 1);
	uiStart = cPort.NextEvent();
	cPort.CatchUp(uiStart + 310);
	cPort.SetBoardDrive(true, false);
	cPort.CatchUp(uiStart + 500);
	AssertLong(1, (int64)cPort.NumAborts());
	AssertSize(1, cPort.NumHostToSend());
	cPort.SetBoardDrive(false, false);
	cPort.CatchUp(uiStart + 340 + 1000 + 860 + 630);
	AssertSize(0, cPort.NumHostToSend());
	cPort.ReadFIFO();
	AssertInt(0xAA, cPort.ReadFIFO());
	AssertFalse(cPort.IsOutputReady());
	cPort.ClearWaiting();

	//The computer sends ED (set the LEDs): the far end clocks it in and acknowledges.
	cPort.CatchUp(cPort.GetTick() + 10000);
	AssertTrue(TestHCP65PS2Send(&cPort, 0xED));
	AssertSize(1, cPort.HostReceive(auiBytes, 4));
	AssertInt(0xED, auiBytes[0]);
	AssertLong(0, (int64)cPort.NumErrors());

	//The FIFO holds sixteen bytes: those that come while it is full are lost, and counted.
	cPort.CatchUp(cPort.GetTick() + 10000);
	while (cPort.IsOutputReady())
	{
		cPort.ReadFIFO();
	}
	AssertLong(0, (int64)cPort.NumLost());
	for (i = 0; i < HCP65_PS2_FIFO_SIZE + 2; i++)
	{
		uiByte = (uint8)(0x10 + i);
		cPort.HostSend(&uiByte, 1);
	}
	cPort.CatchUp(cPort.GetTick() + (HCP65_PS2_FIFO_SIZE + 3) * 2000);
	AssertLong(2, (int64)cPort.NumLost());
	for (i = 0; i < HCP65_PS2_FIFO_SIZE; i++)
	{
		AssertInt(0x10 + i, cPort.ReadFIFO());
	}
	AssertFalse(cPort.IsOutputReady());

	cPort.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The bytes in pcPort's FIFO, once the far end has nothing more to send
// and the last packet has ended, into puiDest.
//
//////////////////////////////////////////////////////////////////////////
static size TestHCP65PS2Drain(CHCP65PS2Port* pcPort, uint8* puiDest, size uiMax)
{
	size	uiCount;

	pcPort->CatchUp(pcPort->GetTick());
	while (pcPort->NextEvent() != HCP65_NEVER)
	{
		pcPort->CatchUp(pcPort->NextEvent());
	}
	uiCount = 0;
	while (pcPort->IsOutputReady() && (uiCount < uiMax))
	{
		puiDest[uiCount++] = pcPort->ReadFIFO();
	}
	pcPort->ClearWaiting();
	return uiCount;
}


//////////////////////////////////////////////////////////////////////////
//
// A keyboard in a port: AA when it is plugged in, its answers to the
// computer's commands, and its keys' scan codes, which it drops while
// disabled.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65PS2Keyboard(void)
{
	CHCP65PS2Port		cPort;
	CHCP65PS2Keyboard	cKeyboard;
	uint8				auiBytes[16];
	size				uiCount;

	cPort.Init();
	cPort.SetHeld(false);
	cKeyboard.Init();
	cKeyboard.Attach(&cPort);
	AssertInt(1, (int)TestHCP65PS2Drain(&cPort, auiBytes, 16));
	AssertInt(HCP65_PS2_KEYBOARD_BAT_OK, auiBytes[0]);

	//A byte the computer sends makes a packet of its own (here the last 11 clocks: the acknowledge and the bits before).
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_KEYBOARD_RESET));
	uiCount = TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertInt(3, (int)uiCount);
	AssertInt(HCP65_PS2_KEYBOARD_ACK, auiBytes[1]);
	AssertInt(HCP65_PS2_KEYBOARD_BAT_OK, auiBytes[2]);

	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_KEYBOARD_SET_LEDS));
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_KEYBOARD_LED_CAPS));
	AssertInt(HCP65_PS2_KEYBOARD_LED_CAPS, cKeyboard.GetLEDs());
	TestHCP65PS2Drain(&cPort, auiBytes, 16);

	AssertTrue(cKeyboard.Key("Cursor Up", true));
	AssertTrue(cKeyboard.Key("Cursor Up", false));
	AssertFalse(cKeyboard.Key("No Such Key", true));
	uiCount = TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertInt(5, (int)uiCount);
	AssertInt(0xE0, auiBytes[0]);
	AssertInt(0x75, auiBytes[1]);
	AssertInt(0xE0, auiBytes[2]);
	AssertInt(0xF0, auiBytes[3]);
	AssertInt(0x75, auiBytes[4]);

	//Disabled, it drops its keys.
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_KEYBOARD_DISABLE));
	TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertFalse(cKeyboard.IsScanning());
	cKeyboard.Key("A", true);
	AssertInt(0, (int)TestHCP65PS2Drain(&cPort, auiBytes, 16));

	//Print Screen and Pause have codes of their own; Pause has no break code.
	AssertInt(6, (int)CHCP65PS2Keyboard::MakeCode("Print Screen", false, auiBytes));
	AssertInt(0x12, auiBytes[5]);
	AssertInt(8, (int)CHCP65PS2Keyboard::MakeCode("Pause/Break", true, auiBytes));
	AssertInt(0, (int)CHCP65PS2Keyboard::MakeCode("Pause/Break", false, auiBytes));
	AssertInt(2, (int)CHCP65PS2Keyboard::MakeCode("A", false, auiBytes));

	cKeyboard.Kill();
	AssertTrue(cPort.GetDevice() == NULL);
	cPort.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// What a mouse in pcPort sends in the uiTicks after now, into puiDest:
// the port caught up every half millisecond, as a running machine's is,
// since the mouse looks at what it has to send as the port is caught up.
//
//////////////////////////////////////////////////////////////////////////
static size TestHCP65PS2After(CHCP65PS2Port* pcPort, uint64 uiTicks, uint8* puiDest, size uiMax)
{
	uint64	uiEnd;
	size	uiCount;

	uiCount = 0;
	uiEnd = pcPort->GetTick() + uiTicks;
	while (pcPort->GetTick() < uiEnd)
	{
		pcPort->CatchUp(pcPort->GetTick() + 500);
		uiCount += TestHCP65PS2Drain(pcPort, puiDest + uiCount, uiMax - uiCount);
	}
	return uiCount;
}


//////////////////////////////////////////////////////////////////////////
//
// A mouse in a port: AA 00 when it is plugged in, and nothing of what it
// is moved until it is enabled; then packets of its buttons and how far
// it moved, up the desk positive, no further than 255 in one and no more
// often than its sample rate; its wheel once the computer has asked for
// it; its answers to the computer's commands.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65PS2Mouse(void)
{
	CHCP65PS2Port	cPort;
	CHCP65PS2Mouse	cMouse;
	uint8			auiBytes[16];
	uint64			uiPackets;
	size			uiCount;

	cPort.Init();
	cPort.SetHeld(false);
	cMouse.Init();
	cMouse.Attach(&cPort);
	AssertInt(2, (int)TestHCP65PS2Drain(&cPort, auiBytes, 16));
	AssertInt(HCP65_PS2_MOUSE_BAT_OK, auiBytes[0]);
	AssertInt(HCP65_PS2_MOUSE_ID, auiBytes[1]);

	//Not enabled: nothing, and what it moved is kept.
	cMouse.Move(5, 3);
	AssertInt(0, (int)TestHCP65PS2After(&cPort, 20000, auiBytes, 16));
	AssertFalse(cMouse.IsEnabled());

	//Reset (the send's own packet is first), identify and enable.
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_RESET));
	uiCount = TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertInt(4, (int)uiCount);
	AssertInt(HCP65_PS2_MOUSE_ACK, auiBytes[1]);
	AssertInt(HCP65_PS2_MOUSE_BAT_OK, auiBytes[2]);
	AssertInt(HCP65_PS2_MOUSE_ID, auiBytes[3]);
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_IDENTIFY));
	uiCount = TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertInt(3, (int)uiCount);
	AssertInt(HCP65_PS2_MOUSE_ACK, auiBytes[1]);
	AssertInt(HCP65_PS2_MOUSE_ID, auiBytes[2]);
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_ENABLE));
	uiCount = TestHCP65PS2After(&cPort, 20000, auiBytes, 16);
	AssertTrue(cMouse.IsEnabled());

	//The packet of what it moved while it wasn't enabled follows the answer: 5 across, 3 down the screen.
	AssertInt(5, (int)uiCount);
	AssertInt(HCP65_PS2_MOUSE_ACK, auiBytes[1]);
	AssertInt(HCP65_PS2_MOUSE_ALWAYS | HCP65_PS2_MOUSE_Y_SIGN, auiBytes[2]);
	AssertInt(5, auiBytes[3]);
	AssertInt(0xFD, auiBytes[4]);
	AssertLong(1, (int64)cMouse.NumPackets());

	//Nothing changed, nothing sent.  A button, then left and up with it held.
	AssertInt(0, (int)TestHCP65PS2After(&cPort, 20000, auiBytes, 16));
	cMouse.Button(HCP65_PS2_MOUSE_LEFT, true);
	AssertInt(3, (int)TestHCP65PS2After(&cPort, 20000, auiBytes, 16));
	AssertInt(HCP65_PS2_MOUSE_ALWAYS | HCP65_PS2_MOUSE_LEFT, auiBytes[0]);
	AssertInt(0, auiBytes[1]);
	AssertInt(0, auiBytes[2]);
	cMouse.Move(-2, -1);
	cMouse.Button(HCP65_PS2_MOUSE_RIGHT | HCP65_PS2_MOUSE_MIDDLE, true);
	AssertInt(3, (int)TestHCP65PS2After(&cPort, 20000, auiBytes, 16));
	AssertInt(HCP65_PS2_MOUSE_ALWAYS | HCP65_PS2_MOUSE_LEFT | HCP65_PS2_MOUSE_RIGHT | HCP65_PS2_MOUSE_MIDDLE | HCP65_PS2_MOUSE_X_SIGN, auiBytes[0]);
	AssertInt(0xFE, auiBytes[1]);
	AssertInt(1, auiBytes[2]);
	cMouse.Button(HCP65_PS2_MOUSE_LEFT | HCP65_PS2_MOUSE_RIGHT | HCP65_PS2_MOUSE_MIDDLE, false);
	AssertInt(3, (int)TestHCP65PS2After(&cPort, 20000, auiBytes, 16));
	AssertInt(HCP65_PS2_MOUSE_ALWAYS, auiBytes[0]);

	//Further than a packet says: 255 in the first and the rest in the next ones.
	cMouse.Move(300, -600);
	AssertInt(9, (int)TestHCP65PS2After(&cPort, 60000, auiBytes, 16));
	AssertInt(HCP65_PS2_MOUSE_ALWAYS, auiBytes[0]);
	AssertInt(255, auiBytes[1]);
	AssertInt(255, auiBytes[2]);
	AssertInt(HCP65_PS2_MOUSE_ALWAYS, auiBytes[3]);
	AssertInt(45, auiBytes[4]);
	AssertInt(255, auiBytes[5]);
	AssertInt(0, auiBytes[7]);
	AssertInt(90, auiBytes[8]);

	//No more often than the sample rate, 100 a second: five packets' worth takes over 40ms.
	uiPackets = cMouse.NumPackets();
	cMouse.Move(5 * 255, 0);
	uiCount = TestHCP65PS2After(&cPort, 25000, auiBytes, 16);
	AssertTrue(uiCount >= 3);
	AssertTrue(cMouse.NumPackets() - uiPackets <= 3);
	TestHCP65PS2After(&cPort, 100000, auiBytes, 16);
	AssertLong(5, (int64)(cMouse.NumPackets() - uiPackets));

	//The wheel's turns are dropped until the computer sets the sample rate to 200, 100 and 80: then its ID is 3 and
	//its packets are four bytes.
	cMouse.Wheel(2);
	AssertInt(0, (int)TestHCP65PS2After(&cPort, 20000, auiBytes, 16));
	AssertFalse(cMouse.HasWheel());
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_SAMPLE_RATE));
	AssertTrue(TestHCP65PS2Send(&cPort, 200));
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_SAMPLE_RATE));
	AssertTrue(TestHCP65PS2Send(&cPort, 100));
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_SAMPLE_RATE));
	AssertTrue(TestHCP65PS2Send(&cPort, 80));
	TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertTrue(cMouse.HasWheel());
	AssertInt(80, cMouse.GetSampleRate());
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_IDENTIFY));
	uiCount = TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertInt(3, (int)uiCount);
	AssertInt(HCP65_PS2_MOUSE_ID_WHEEL, auiBytes[2]);
	cMouse.Wheel(-9);
	cMouse.Move(1, 0);
	AssertInt(8, (int)TestHCP65PS2After(&cPort, 60000, auiBytes, 16));
	AssertInt(HCP65_PS2_MOUSE_ALWAYS, auiBytes[0]);
	AssertInt(1, auiBytes[1]);
	AssertInt(0, auiBytes[2]);
	AssertInt(0xF9, auiBytes[3]);
	AssertInt(0, auiBytes[5]);
	AssertInt(0xFE, auiBytes[7]);

	//A sample rate it hasn't is refused; status; disabled, it sends nothing, but answers a read with a packet.
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_SAMPLE_RATE));
	AssertTrue(TestHCP65PS2Send(&cPort, 5));
	uiCount = TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertInt(HCP65_PS2_MOUSE_RESEND_ANSWER, auiBytes[uiCount - 1]);
	AssertInt(80, cMouse.GetSampleRate());
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_DISABLE));
	TestHCP65PS2Drain(&cPort, auiBytes, 16);
	cMouse.Move(7, 0);
	AssertInt(0, (int)TestHCP65PS2After(&cPort, 20000, auiBytes, 16));
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_STATUS));
	uiCount = TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertInt(5, (int)uiCount);
	AssertInt(HCP65_PS2_MOUSE_ACK, auiBytes[1]);
	AssertInt(0, auiBytes[2]);
	AssertInt(HCP65_PS2_MOUSE_DEFAULT_RESOLUTION, auiBytes[3]);
	AssertInt(80, auiBytes[4]);
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_READ));
	uiCount = TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertInt(6, (int)uiCount);
	AssertInt(HCP65_PS2_MOUSE_ACK, auiBytes[1]);
	AssertInt(7, auiBytes[3]);

	//Points: the first says where the host's pointer is, each after it moves the mouse as far as the point moved,
	//and after Unpoint the next is a first again.
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_ENABLE));
	TestHCP65PS2After(&cPort, 30000, auiBytes, 16);
	cMouse.Point(100, 50);
	AssertInt(0, (int)TestHCP65PS2After(&cPort, 30000, auiBytes, 16));
	cMouse.Point(103, 48);
	cMouse.Point(104, 48);
	AssertInt(4, (int)TestHCP65PS2After(&cPort, 30000, auiBytes, 16));
	AssertInt(4, auiBytes[1]);
	AssertInt(2, auiBytes[2]);
	cMouse.Unpoint();
	cMouse.Point(0, 0);
	AssertInt(0, (int)TestHCP65PS2After(&cPort, 30000, auiBytes, 16));
	cMouse.Point(-1, 0);
	AssertInt(4, (int)TestHCP65PS2After(&cPort, 30000, auiBytes, 16));
	AssertInt(0xFF, auiBytes[1]);

	//A command it hasn't; and a reset takes the wheel away.
	AssertTrue(TestHCP65PS2Send(&cPort, 0xE1));
	uiCount = TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertInt(2, (int)uiCount);
	AssertInt(HCP65_PS2_MOUSE_RESEND_ANSWER, auiBytes[1]);
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_RESET));
	TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertFalse(cMouse.HasWheel());
	AssertFalse(cMouse.IsEnabled());
	AssertInt(HCP65_PS2_MOUSE_DEFAULT_RATE, cMouse.GetSampleRate());
	AssertLong(0, (int64)cPort.NumErrors());

	cMouse.Kill();
	AssertTrue(cPort.GetDevice() == NULL);
	cPort.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A computer's pointer for TestHCP65PS2MouseFollow, as the kernal keeps
// it: each packet taken moves it (kept in 640 by 480) and counts.
//
//////////////////////////////////////////////////////////////////////////
class CTestHCP65PS2Place : public CHCP65PS2PointerPlace
{
public:
	int		miX;
	int		miY;
	uint8	muiTaken;
	bool	mbShown;

	bool GetPointerPlace(int* piX, int* piY, uint8* puiTaken) override
	{
		*piX = miX;
		*piY = miY;
		*puiTaken = muiTaken;
		return mbShown;
	}

	void Take(const uint8* puiBytes, size uiCount)
	{
		size	i;

		for (i = 0; i + 3 <= uiCount; i += 3)
		{
			miX += (int)puiBytes[i + 1] - ((puiBytes[i] & HCP65_PS2_MOUSE_X_SIGN) ? 256 : 0);
			miY -= (int)puiBytes[i + 2] - ((puiBytes[i] & HCP65_PS2_MOUSE_Y_SIGN) ? 256 : 0);
			miX = (miX < 0) ? 0 : ((miX > 639) ? 639 : miX);
			miY = (miY < 0) ? 0 : ((miY > 479) ? 479 : miY);
			muiTaken++;
		}
	}
};


//////////////////////////////////////////////////////////////////////////
//
// A mouse following a computer's pointer (Follow): it brings the pointer
// to the host's point with ordinary packets, even with the point still;
// never while a packet the computer hasn't taken is under way (then only
// the point's own movement), one sent while it was hidden too; again after
// a packet the computer dropped; and not while the pointer is hidden or
// there is no point.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65PS2MouseFollow(void)
{
	CHCP65PS2Port		cPort;
	CHCP65PS2Mouse		cMouse;
	CTestHCP65PS2Place	cPlace;
	uint8				auiBytes[16];
	size				uiCount;

	cPort.Init();
	cPort.SetHeld(false);
	cMouse.Init();
	cMouse.Attach(&cPort);
	TestHCP65PS2Drain(&cPort, auiBytes, 16);
	AssertTrue(TestHCP65PS2Send(&cPort, HCP65_PS2_MOUSE_ENABLE));
	TestHCP65PS2Drain(&cPort, auiBytes, 16);
	cPlace.miX = 320;
	cPlace.miY = 240;
	cPlace.muiTaken = 7;
	cPlace.mbShown = true;
	cMouse.Follow(&cPlace);

	//No point: nothing.  The first point, still, brings the pointer to it.
	AssertInt(0, (int)TestHCP65PS2After(&cPort, 30000, auiBytes, 16));
	cMouse.Point(100, 50);
	uiCount = TestHCP65PS2After(&cPort, 5000, auiBytes, 16);
	AssertInt(3, (int)uiCount);
	cPlace.Take(auiBytes, uiCount);
	AssertInt(100, cPlace.miX);
	AssertInt(50, cPlace.miY);
	AssertInt(0, (int)TestHCP65PS2After(&cPort, 30000, auiBytes, 16));

	//The pointer put elsewhere (a mode, an edge), and further than a packet: brought back in two.
	cPlace.miX = 600;
	cPlace.miY = 0;
	uiCount = TestHCP65PS2After(&cPort, 5000, auiBytes, 16);
	AssertInt(3, (int)uiCount);
	cPlace.Take(auiBytes, uiCount);
	AssertInt(345, cPlace.miX);
	AssertInt(50, cPlace.miY);
	uiCount = TestHCP65PS2After(&cPort, 15000, auiBytes, 16);
	AssertInt(3, (int)uiCount);
	cPlace.Take(auiBytes, uiCount);
	AssertInt(100, cPlace.miX);

	//A packet not taken yet: the next has the point's movement only, and both taken leave it at the point.
	cMouse.Point(110, 50);
	uiCount = TestHCP65PS2After(&cPort, 15000, auiBytes, 16);
	AssertInt(3, (int)uiCount);
	AssertInt(10, auiBytes[1]);
	cMouse.Point(113, 52);
	uiCount += TestHCP65PS2After(&cPort, 15000, auiBytes + uiCount, 16 - uiCount);
	AssertInt(6, (int)uiCount);
	AssertInt(3, auiBytes[4]);
	AssertInt(0xFE, auiBytes[5]);
	cPlace.Take(auiBytes, uiCount);
	AssertInt(113, cPlace.miX);
	AssertInt(52, cPlace.miY);
	AssertInt(0, (int)TestHCP65PS2After(&cPort, 30000, auiBytes, 16));

	//A packet the computer drops, its count still: after HCP65_PS2_MOUSE_FOLLOW_LOST it is mended.
	cMouse.Point(120, 52);
	uiCount = TestHCP65PS2After(&cPort, 15000, auiBytes, 16);
	AssertInt(3, (int)uiCount);
	AssertInt(0, (int)TestHCP65PS2After(&cPort, 50000, auiBytes, 16));
	uiCount = TestHCP65PS2After(&cPort, 100000, auiBytes, 16);
	AssertInt(3, (int)uiCount);
	cPlace.Take(auiBytes, uiCount);
	AssertInt(120, cPlace.miX);
	AssertInt(52, cPlace.miY);

	//Hidden: the point's movement only.  Shown again with that packet not taken: the point's movement only, then
	//once both are taken the pointer brought to the point.  No point: nothing.
	cPlace.mbShown = false;
	cPlace.miX = 0;
	AssertInt(0, (int)TestHCP65PS2After(&cPort, 30000, auiBytes, 16));
	cMouse.Point(121, 52);
	uiCount = TestHCP65PS2After(&cPort, 15000, auiBytes, 16);
	AssertInt(3, (int)uiCount);
	AssertInt(1, auiBytes[1]);
	cPlace.mbShown = true;
	cMouse.Point(122, 52);
	uiCount += TestHCP65PS2After(&cPort, 15000, auiBytes + uiCount, 16 - uiCount);
	AssertInt(6, (int)uiCount);
	AssertInt(1, auiBytes[4]);
	cPlace.Take(auiBytes, uiCount);
	AssertInt(2, cPlace.miX);
	uiCount = TestHCP65PS2After(&cPort, 15000, auiBytes, 16);
	AssertInt(3, (int)uiCount);
	cPlace.Take(auiBytes, uiCount);
	AssertInt(122, cPlace.miX);
	AssertInt(52, cPlace.miY);
	cMouse.Unpoint();
	AssertInt(0, (int)TestHCP65PS2After(&cPort, 30000, auiBytes, 16));
	AssertLong(0, (int64)cPort.NumErrors());

	cMouse.Kill();
	cPort.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The PS2 Board decodes A0-A4 (A3 and A4 low), repeating every 32 bytes.
// Flags, State and Direct, its interrupt from a port's packet, and its
// GPIO pulling a line low while the board is enabled.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65PS2Board(void)
{
	CHCP65PS2Board	cBoard;
	CHCP65PS2Port*	pcPort;

	cBoard.Init();
	AssertInt(0x1A, cBoard.Read(0));		//The device ROM's magic, $C0DAFE1A.
	AssertInt(0xFF, cBoard.Read(0x800));
	AssertInt(0xFF, cBoard.Read(0x405));
	AssertInt(0xFF, cBoard.Read(0x408));
	AssertInt(0xFF, cBoard.Read(0x410));

	//Enable can't be set while the board is held in reset.  D7 reads whether it is interrupting.
	cBoard.Write(0x400, 0xC5);
	AssertInt(0x05, cBoard.Read(0x400));
	cBoard.SetHeldInReset(false);
	cBoard.Write(0x400, 0xC5);
	AssertInt(0x45, cBoard.Read(0x400));
	AssertInt(0x45, cBoard.Read(0x7E0));
	AssertInt(0x33, cBoard.Read(0x404));
	AssertInt(0x0F, cBoard.Read(0x403));

	//Port 1's far end sends $1C: a packet waiting interrupts, and State shows it and the byte.
	pcPort = cBoard.GetPort(0);
	pcPort->HostSend((const uint8*)"\x1C", 1);
	pcPort->CatchUp(2490);
	AssertTrue(cBoard.IsInterrupting());
	AssertInt(0xC5, cBoard.Read(0x400));
	AssertInt(0x36, cBoard.Read(0x404));
	AssertInt(0x1C, cBoard.Read(0x421));
	AssertInt(0x32, cBoard.Read(0x404));
	cBoard.Write(0x402, 0);
	AssertTrue(cBoard.IsInterrupting());
	cBoard.Write(0x401, 0);
	AssertFalse(cBoard.IsInterrupting());
	AssertInt(0x33, cBoard.Read(0x404));

	//Without the interrupt enable it doesn't interrupt, though the packet is waiting.
	pcPort->HostSend((const uint8*)"\x1C", 1);
	cBoard.Write(0x400, 0x45);
	pcPort->CatchUp(pcPort->GetTick() + 3000);
	AssertInt(0x36, cBoard.Read(0x404));
	AssertFalse(cBoard.IsInterrupting());
	AssertInt(0x1C, cBoard.Read(0x401));
	cBoard.Write(0x401, 0);

	//The GPIO pulls port 1's Clock low (its output enabled, its level low), but only while the board is enabled.
	cBoard.Write(0x403, HCP65_PS2_DIRECT_CLOCK_1 << HCP65_PS2_DIRECT_DRIVE);
	AssertInt(0x0D, cBoard.Read(0x403));
	AssertFalse(pcPort->IsClockHigh());
	cBoard.Write(0x400, 0x05);
	AssertInt(0x0F, cBoard.Read(0x403));
	cBoard.Write(0x400, 0x45);
	AssertInt(0x0D, cBoard.Read(0x403));
	cBoard.Write(0x403, 0);
	AssertInt(0x0F, cBoard.Read(0x403));

	//Reset turns Enable off and empties the FIFOs.
	cBoard.SetHeldInReset(true);
	AssertInt(0x05, cBoard.Read(0x400));
	AssertInt(0x33, cBoard.Read(0x404));

	cBoard.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The PS2 Board in socket 3: port 1's far end sends $5A and the processor
// is interrupted when its packet ends, 630us after the frame.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65PS2Interrupt(void)
{
	CHCP65				cHCP65;
	CHCP65PS2Board		cPS2;
	CHCP65MemoryBoard	cMemory;
	uint8*				puiRAM;
	uint64				uiDue;

	static const uint8 auiIrq[] = {
		0xAF, 0x01, 0x84, 0x11,		//lda $118401 (port 1's FIFO)
		0x8F, 0x10, 0x00, 0x20,		//sta $200010
		0xAF, 0x04, 0x84, 0x11,		//lda $118404 (State)
		0x8F, 0x11, 0x00, 0x20,		//sta $200011
		0x8F, 0x01, 0x84, 0x11,		//sta $118401 (clears port 1's waiting)
		0xDB };						//stp

	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	TestHCP65AddMemory(&cHCP65, &cMemory);
	cPS2.Init();
	AssertTrue(cHCP65.SetDevice(3, &cPS2));
	puiRAM = TestHCP65WaitingKernal(&cHCP65, 0x8200, 0x8300);
	TestHCP65Put(puiRAM, 0x8200, auiIrq, sizeof(auiIrq));

	cHCP65.Reset();
	cHCP65.Write(0x100003, 0x08);
	AssertFalse(cPS2.IsHeldInReset());
	cHCP65.Write(0x118400, HCP65_PS2_FLAG_ENABLE | HCP65_PS2_FLAG_INTERRUPT);
	cPS2.GetPort(0)->HostSend((const uint8*)"\x5A", 1);

	cHCP65.Run(100000);
	AssertTrue(cHCP65.IsStopped());
	AssertInt(0x5A, *TestHCP65Main(&cHCP65, 0x200010));
	AssertInt(0x32, *TestHCP65Main(&cHCP65, 0x200011));
	uiDue = cHCP65.CycleOfDeviceTick(1000 + 860 + 630, HCP65_PS2_TICK_RATE);
	AssertTrue(cHCP65.NumCycles() >= uiDue);
	AssertTrue(cHCP65.NumCycles() < uiDue + 60);
	AssertFalse(cPS2.IsInterrupting());

	cHCP65.Kill();
	cPS2.Kill();
	cMemory.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65PS2(void)
{
	BeginTests();

	TestHCP65PS2Port();
	TestHCP65PS2Keyboard();
	TestHCP65PS2Mouse();
	TestHCP65PS2MouseFollow();
	TestHCP65PS2Board();
	TestHCP65PS2Interrupt();

	TestStatistics();
}
