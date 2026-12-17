#include "KernalInterrupts.h"
#include "KernalProcess.h"
#include "PS2Board.h"


//////////////////////////////////////////////////////////////////////////
//
// The lines let go, what the FIFOs hold taken, the board enabled with its
// interrupt on.  The interrupt is trusted.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalPS2Board::Init(SKernalDevice* psDevice, uint16 uiSlot)
{
	uint16	uiResult;
	uint16	i;

	uiResult = CKernalDriver::Init(psDevice, uiSlot);
	mbSeparateUnits = true;
	muiDirect = 0;
	mpuiRegisters[PS2_DIRECT] = 0;
	for (i = 0; i < PS2_NUM_PORTS; i++)
	{
		masPorts[i].uiPacketSize = 0;
		masPorts[i].uiCount = 0;
		masPorts[i].uiButtons = 0;
		masPorts[i].iX = 0;
		masPorts[i].iY = 0;
		SetMouseBounds(&masPorts[i], PS2_MOUSE_WIDTH | ((uint32)PS2_MOUSE_HEIGHT << 16));
		SetMousePlace(&masPorts[i], (PS2_MOUSE_WIDTH / 2) | ((uint32)(PS2_MOUSE_HEIGHT / 2) << 16));
		Flush(i);
		mpuiRegisters[PS2_FIFO + i] = 0;
		Take(i, false);
		Flush(i);
	}
	SetInterrupt(&mpuiRegisters[PS2_FLAGS], true);
	mpuiRegisters[PS2_FLAGS] = PS2_FLAG_ENABLE | PS2_FLAG_INTERRUPT;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CKernalPS2Board::Kill(void)
{
	mpuiRegisters[PS2_FLAGS] = 0;
	mpuiRegisters[PS2_DIRECT] = 0;
	CKernalDriver::Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalPS2Board::NumUnits(void) const
{
	return PS2_NUM_PORTS;
}


//////////////////////////////////////////////////////////////////////////
//
// A port with a packet waiting has its waiting cleared, which quietens
// the board, then what its FIFO holds taken.  Cleared first, a packet
// that ends meanwhile interrupts again.  Trusted: only the board and the
// rings.
//
//////////////////////////////////////////////////////////////////////////
void CKernalPS2Board::Interrupt(void)
{
	uint8	uiState;
	uint16	i;

	uiState = mpuiRegisters[PS2_STATE];
	for (i = 0; i < PS2_NUM_PORTS; i++)
	{
		if (!(uiState & (uint8)(PS2_STATE_NO_PACKET << (i * PS2_STATE_PORT_SHIFT))))
		{
			mpuiRegisters[PS2_FIFO + i] = 0;
			Take(i, false);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A process has opened the port: what was buffered is dropped, and it is
// a port of bytes again.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalPS2Board::OpenUnit(uint16 uiUnit)
{
	masPorts[uiUnit].uiPacketSize = 0;
	masPorts[uiUnit].uiCount = 0;
	Flush(uiUnit);
	masPorts[uiUnit].uiOverruns = 0;
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// What has arrived, up to uiLength bytes, to the running process's memory
// at uiUserAddress, without waiting: a mouse's events (ReadEvents).  The
// offset is ignored.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalPS2Board::Read(uint16 uiUnit, uint32 uiOffset, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone)
{
	SKernalPS2Port*	psPort;
	uint16			uiPart;
	uint16			uiToEnd;

	psPort = &masPorts[uiUnit];
	if (psPort->uiPacketSize != 0)
	{
		return ReadEvents(psPort, uiUserAddress, uiLength, puiDone);
	}
	while (uiLength > 0)
	{
		uiPart = NumReceived(uiUnit);
		if (uiPart == 0)
		{
			break;
		}
		uiToEnd = (uint16)(PS2_RING_SIZE - psPort->uiTail);
		uiPart = (uiPart < uiToEnd) ? uiPart : uiToEnd;
		uiPart = (uiPart < uiLength) ? uiPart : (uint16)uiLength;
		if (!KernalCopyToUser(uiUserAddress, &psPort->auiRing[psPort->uiTail], uiPart))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		psPort->uiTail = (uint8)(psPort->uiTail + uiPart);
		uiUserAddress += uiPart;
		uiLength -= uiPart;
		*puiDone += uiPart;
	}
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The running process's bytes sent to the device, one at a time: it fails
// at the first the device doesn't take.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalPS2Board::Write(uint16 uiUnit, uint32 uiOffset, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone)
{
	uint8	uiByte;
	uint32	i;

	for (i = 0; i < uiLength; i++)
	{
		if (!KernalCopyFromUser(&uiByte, uiUserAddress + i, 1))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		if (!Send(uiUnit, uiByte))
		{
			return KERNAL_DRIVER_FAILED;
		}
		*puiDone += 1;
	}
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// HCP65PS2Board.h's PS2_BOARD_* codes.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalPS2Board::Control(uint16 uiUnit, uint16 uiCode, uint32 uiValue, uint32* puiResult)
{
	switch (uiCode)
	{
	case PS2_BOARD_GET_RX_COUNT:
		*puiResult = NumReceived(uiUnit);
		return KERNAL_DRIVER_SUCCESS;

	case PS2_BOARD_FLUSH:
		Flush(uiUnit);
		return KERNAL_DRIVER_SUCCESS;

	case PS2_BOARD_GET_OVERRUNS:
		*puiResult = masPorts[uiUnit].uiOverruns;
		masPorts[uiUnit].uiOverruns = 0;
		return KERNAL_DRIVER_SUCCESS;

	case PS2_BOARD_START_MOUSE:
		if (uiValue > PS2_BOARD_MOUSE_EVENTS)
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		return StartMouse(uiUnit, uiValue == PS2_BOARD_MOUSE_EVENTS, puiResult);

	case PS2_BOARD_SET_MOUSE_BOUNDS:
		if (((uint16)uiValue == 0) || ((uint16)(uiValue >> 16) == 0) || ((uint16)uiValue > 0x7FFF) || ((uint16)(uiValue >> 16) > 0x7FFF))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		SetMouseBounds(&masPorts[uiUnit], uiValue);
		return KERNAL_DRIVER_SUCCESS;

	case PS2_BOARD_GET_MOUSE_PLACE:
		*puiResult = (uint32)(uint16)masPorts[uiUnit].iX | ((uint32)(uint16)masPorts[uiUnit].iY << 16);
		return KERNAL_DRIVER_SUCCESS;

	case PS2_BOARD_SET_MOUSE_PLACE:
		SetMousePlace(&masPorts[uiUnit], uiValue);
		return KERNAL_DRIVER_SUCCESS;

	case PS2_BOARD_GET_MOUSE_PLACE_ADDRESS:
		*puiResult = (uint32)&masPorts[uiUnit].iX;
		return KERNAL_DRIVER_SUCCESS;

	default:
		return KERNAL_DRIVER_NOT_SUPPORTED;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Sleeps up to uiTicks for uiValue bytes to have arrived.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalPS2Board::Wait(uint16 uiUnit, uint32 uiValue, uint16 uiTicks)
{
	if ((uiValue == 0) || (uiValue > PS2_BOARD_BUFFER_SIZE))
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	return WaitFor(uiUnit, uiValue, uiTicks);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CKernalPS2Board::IsWaitOver(uint16 uiUnit, uint32 uiValue)
{
	return NumReceived(uiUnit) >= uiValue;
}


//////////////////////////////////////////////////////////////////////////
//
// The bytes in the port's FIFO into its ring, but the first if
// bDropFirst.
//
//////////////////////////////////////////////////////////////////////////
void CKernalPS2Board::Take(uint16 uiPort, bool bDropFirst)
{
	uint8	uiReady;
	uint8	uiByte;

	uiReady = (uint8)(PS2_STATE_READY << (uiPort * PS2_STATE_PORT_SHIFT));
	while (mpuiRegisters[PS2_STATE] & uiReady)
	{
		uiByte = mpuiRegisters[PS2_FIFO + uiPort];
		if (bDropFirst)
		{
			bDropFirst = false;
		}
		else
		{
			Add(uiPort, uiByte);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A full ring loses the byte.  A mouse's is a packet's (MouseByte).
//
//////////////////////////////////////////////////////////////////////////
void CKernalPS2Board::Add(uint16 uiPort, uint8 uiByte)
{
	SKernalPS2Port*	psPort;

	psPort = &masPorts[uiPort];
	if (psPort->uiPacketSize != 0)
	{
		MouseByte(psPort, uiByte);
		return;
	}
	if (NumReceived(uiPort) >= PS2_BOARD_BUFFER_SIZE)
	{
		psPort->uiOverruns++;
		return;
	}
	psPort->auiRing[psPort->uiHead] = uiByte;
	psPort->uiHead = (uint8)(psPort->uiHead + 1);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8 CKernalPS2Board::NumReceived(uint16 uiPort)
{
	return (uint8)(masPorts[uiPort].uiHead - masPorts[uiPort].uiTail);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CKernalPS2Board::Flush(uint16 uiPort)
{
	masPorts[uiPort].uiTail = masPorts[uiPort].uiHead;
}


//////////////////////////////////////////////////////////////////////////
//
// uiByte to the device: start (the request to send), eight data bits from
// D0, odd parity and stop.  Afterwards the packet the clocks made is
// thrown away.  Not inlined: Write and MouseCommand would each have a
// copy, and the drivers only just fit the MPU RAM below the kernal's heap
// (kernal.md's driver loading).
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE bool CKernalPS2Board::Send(uint16 uiPort, uint8 uiByte)
{
	uint16	uiFrame;
	uint16	uiOnes;
	uint16	i;
	bool	bSent;

	uiOnes = 0;
	for (i = 0; i < 8; i++)
	{
		uiOnes += (uint16)((uiByte >> i) & 1);
	}
	uiFrame = (uint16)(uiByte | ((uiOnes & 1) ? 0 : 0x100) | 0x200);

	WaitQuiet(uiPort);
	bSent = SendBits(uiPort, uiFrame);
	SetLow(uiPort, PS2_DIRECT_DATA, false);
	SetLow(uiPort, PS2_DIRECT_CLOCK, false);
	TakePacket(uiPort);
	return bSent;
}


//////////////////////////////////////////////////////////////////////////
//
// The request to send, the ten bits on the device's clocks, and its
// acknowledge on the eleventh: Data low.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalPS2Board::SendBits(uint16 uiPort, uint16 uiFrame)
{
	uint32	uiStart;
	uint16	i;
	bool	bAcknowledged;

	SetLow(uiPort, PS2_DIRECT_CLOCK, true);
	for (i = 0; i < PS2_INHIBIT_READS; i++)
	{
		IsLineHigh(uiPort, PS2_DIRECT_CLOCK);
	}
	SetLow(uiPort, PS2_DIRECT_DATA, true);
	SetLow(uiPort, PS2_DIRECT_CLOCK, false);

	uiStart = KernalTicks();
	for (i = 0; i < 10; i++)
	{
		if (!WaitClock(uiPort, false, uiStart))
		{
			return false;
		}
		SetLow(uiPort, PS2_DIRECT_DATA, ((uiFrame >> i) & 1) == 0);
		if (!WaitClock(uiPort, true, uiStart))
		{
			return false;
		}
	}
	if (!WaitClock(uiPort, false, uiStart))
	{
		return false;
	}
	bAcknowledged = !IsLineHigh(uiPort, PS2_DIRECT_DATA);
	return WaitClock(uiPort, true, uiStart) && bAcknowledged;
}


//////////////////////////////////////////////////////////////////////////
//
// Until no packet can be under way, then the bytes the FIFO holds into the
// ring: holding Clock low while a packet hasn't ended would run into it,
// losing its byte.  With the port's waiting cleared, either a packet ends
// (the device's last frame, a byte that is now in the FIFO), or Clock is
// high for PS2_QUIET_TICKS, longer than any packet's quiet.  A device
// that keeps sending ends a packet after each frame, so the send can go
// then: a frame the device has started by the time Clock is held low is
// given up and sent again.  It is given PS2_BOARD_SEND_TICKS in all.
//
//////////////////////////////////////////////////////////////////////////
void CKernalPS2Board::WaitQuiet(uint16 uiPort)
{
	uint32	uiStart;
	uint32	uiQuiet;
	uint8	uiNoPacket;

	uiNoPacket = (uint8)(PS2_STATE_NO_PACKET << (uiPort * PS2_STATE_PORT_SHIFT));
	mpuiRegisters[PS2_FIFO + uiPort] = 0;
	Take(uiPort, false);

	uiStart = KernalTicks();
	uiQuiet = uiStart;
	while ((KernalTicks() - uiQuiet) < PS2_QUIET_TICKS)
	{
		if (!(mpuiRegisters[PS2_STATE] & uiNoPacket))
		{
			break;
		}
		if (!IsLineHigh(uiPort, PS2_DIRECT_CLOCK))
		{
			uiQuiet = KernalTicks();
		}
		if ((KernalTicks() - uiStart) > PS2_BOARD_SEND_TICKS)
		{
			break;
		}
	}
	mpuiRegisters[PS2_FIFO + uiPort] = 0;
	Take(uiPort, false);
}


//////////////////////////////////////////////////////////////////////////
//
// The packet a send made, once it has ended: its byte is thrown away.
//
//////////////////////////////////////////////////////////////////////////
void CKernalPS2Board::TakePacket(uint16 uiPort)
{
	uint32	uiStart;
	uint8	uiNoPacket;

	uiNoPacket = (uint8)(PS2_STATE_NO_PACKET << (uiPort * PS2_STATE_PORT_SHIFT));
	uiStart = KernalTicks();
	while ((mpuiRegisters[PS2_STATE] & uiNoPacket) && ((KernalTicks() - uiStart) <= PS2_PACKET_TICKS))
	{
	}
	mpuiRegisters[PS2_FIFO + uiPort] = 0;
	Take(uiPort, true);
}


//////////////////////////////////////////////////////////////////////////
//
// Until the port's Clock is bHigh; false if that takes past
// PS2_BOARD_SEND_TICKS from uiStart.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalPS2Board::WaitClock(uint16 uiPort, bool bHigh, uint32 uiStart)
{
	while (IsLineHigh(uiPort, PS2_DIRECT_CLOCK) != bHigh)
	{
		if ((KernalTicks() - uiStart) > PS2_BOARD_SEND_TICKS)
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CKernalPS2Board::IsLineHigh(uint16 uiPort, uint8 uiLine)
{
	return (mpuiRegisters[PS2_DIRECT] & (uint8)(uiLine << (uiPort * 2))) != 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The GPIO pulls the port's line low (its output enabled with a low
// level), or lets it go.
//
//////////////////////////////////////////////////////////////////////////
void CKernalPS2Board::SetLow(uint16 uiPort, uint8 uiLine, bool bLow)
{
	uint8	uiBit;

	uiBit = (uint8)(uiLine << (uiPort * 2));
	muiDirect = (uint8)(muiDirect & ~uiBit);
	if (bLow)
	{
		muiDirect = (uint8)(muiDirect | (uiBit << PS2_DIRECT_DRIVE));
	}
	else
	{
		muiDirect = (uint8)(muiDirect & ~(uiBit << PS2_DIRECT_DRIVE));
	}
	mpuiRegisters[PS2_DIRECT] = muiDirect;
}


//////////////////////////////////////////////////////////////////////////
//
// The mouse on the port reset, asked for its wheel (the sample rates 200,
// 100 and 80, then its ID) and enabled at 100 packets a second, as
// HCP65PS2Board.h says; *puiResult its packet's size.  With bEvents its
// packets are events from now on, what arrived after the enable's answer
// the first of them.  KERNAL_DRIVER_FAILED if what is plugged in doesn't
// answer as a mouse: the port is left a port of bytes.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalPS2Board::StartMouse(uint16 uiPort, bool bEvents, uint32* puiResult)
{
	static const uint8	auiRates[4] = { 200, 100, 80, 100 };
	SKernalPS2Port*	psPort;
	uint8			auiAnswer[3];
	uint8			auiLeft[PS2_MOUSE_START_LEFT];
	uint8			uiLeft;
	uint8			uiID;
	uint8			i;

	psPort = &masPorts[uiPort];
	psPort->uiPacketSize = 0;
	psPort->uiCount = 0;
	Flush(uiPort);
	if (!MouseCommand(uiPort, PS2_MOUSE_RESET, auiAnswer, 3, PS2_MOUSE_START_TICKS) || (auiAnswer[1] != PS2_MOUSE_BAT_OK) || (auiAnswer[2] != PS2_MOUSE_ID))
	{
		return KERNAL_DRIVER_FAILED;
	}
	uiID = PS2_MOUSE_ID;
	for (i = 0; i < 4; i++)
	{
		if (i == 3)
		{
			if (!MouseCommand(uiPort, PS2_MOUSE_IDENTIFY, auiAnswer, 2, PS2_MOUSE_ANSWER_TICKS))
			{
				return KERNAL_DRIVER_FAILED;
			}
			uiID = auiAnswer[1];
		}
		if (!MouseCommand(uiPort, PS2_MOUSE_SET_SAMPLE_RATE, auiAnswer, 1, PS2_MOUSE_ANSWER_TICKS) ||
			!MouseCommand(uiPort, auiRates[i], auiAnswer, 1, PS2_MOUSE_ANSWER_TICKS))
		{
			return KERNAL_DRIVER_FAILED;
		}
	}
	if (!MouseCommand(uiPort, PS2_MOUSE_ENABLE, auiAnswer, 1, PS2_MOUSE_ANSWER_TICKS))
	{
		return KERNAL_DRIVER_FAILED;
	}
	*puiResult = (uiID == PS2_MOUSE_ID_WHEEL) ? 4 : 3;
	if (!bEvents)
	{
		return KERNAL_DRIVER_SUCCESS;
	}

	//The events take the ring's place, so what is in it is taken out first: a packet at most, this soon.
	uiLeft = 0;
	while ((NumReceived(uiPort) > 0) && (uiLeft < PS2_MOUSE_START_LEFT))
	{
		auiLeft[uiLeft] = psPort->auiRing[psPort->uiTail];
		psPort->uiTail = (uint8)(psPort->uiTail + 1);
		uiLeft++;
	}
	psPort->uiHead = 0;
	psPort->uiTail = 0;
	psPort->uiButtons = 0;
	psPort->uiPacketSize = (uint8)*puiResult;
	for (i = 0; i < uiLeft; i++)
	{
		MouseByte(psPort, auiLeft[i]);
	}
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// uiCommand sent to the mouse, then its uiLength bytes of answer, waited
// for up to uiTicks, into puiAnswer.  False if they aren't all there in
// time, or the first isn't its acknowledge.  What came before the command
// was sent is dropped: the answer comes after it.  (A mouse plugged in
// after boot sends its self test's AA and ID unasked, which would
// otherwise be read as the start of the reset's answer, and each answer
// after it as much out of step.)
//
//////////////////////////////////////////////////////////////////////////
bool CKernalPS2Board::MouseCommand(uint16 uiPort, uint8 uiCommand, uint8* puiAnswer, uint8 uiLength, uint16 uiTicks)
{
	SKernalPS2Port*	psPort;
	uint8			i;

	if (!Send(uiPort, uiCommand))
	{
		return false;
	}
	Flush(uiPort);
	if (WaitFor(uiPort, uiLength, uiTicks) != KERNAL_DRIVER_SUCCESS)
	{
		return false;
	}
	psPort = &masPorts[uiPort];
	for (i = 0; i < uiLength; i++)
	{
		puiAnswer[i] = psPort->auiRing[psPort->uiTail];
		psPort->uiTail = (uint8)(psPort->uiTail + 1);
	}
	return puiAnswer[0] == PS2_MOUSE_ACK;
}


//////////////////////////////////////////////////////////////////////////
//
// A byte of a mouse's packet: a packet once it has them all.  One that
// can't start a packet is skipped, which finds the packets again after
// bytes are lost.  Trusted (the interrupt's).
//
//////////////////////////////////////////////////////////////////////////
void CKernalPS2Board::MouseByte(SKernalPS2Port* psPort, uint8 uiByte)
{
	if ((psPort->uiCount == 0) && !(uiByte & PS2_MOUSE_PACKET_ALWAYS))
	{
		return;
	}
	psPort->auiPacket[psPort->uiCount] = uiByte;
	psPort->uiCount++;
	if (psPort->uiCount < psPort->uiPacketSize)
	{
		return;
	}
	psPort->uiCount = 0;
	MousePacket(psPort);
}


//////////////////////////////////////////////////////////////////////////
//
// iValue moved by iBy, kept from -iMost - 1 to iMost: an event added to
// again and again while no one reads it never wraps.
//
//////////////////////////////////////////////////////////////////////////
static int16 PS2AddCounts(int16 iValue, int16 iBy, int16 iMost)
{
	if ((iBy > 0) && (iValue > iMost - iBy))
	{
		return iMost;
	}
	if ((iBy < 0) && (iValue < -iMost - 1 - iBy))
	{
		return (int16)(-iMost - 1);
	}
	return (int16)(iValue + iBy);
}


//////////////////////////////////////////////////////////////////////////
//
// iValue kept from 0 to iSize - 1.
//
//////////////////////////////////////////////////////////////////////////
static int16 PS2Clamp(int16 iValue, int16 iSize)
{
	if (iValue < 0)
	{
		return 0;
	}
	return (iValue >= iSize) ? (int16)(iSize - 1) : iValue;
}


//////////////////////////////////////////////////////////////////////////
//
// A mouse's packet: its place moved, and an event (HCP65PS2Board.h says
// when it is added to the last instead).  One that overflowed is dropped.
// Trusted: adds and compares only.
//
//////////////////////////////////////////////////////////////////////////
void CKernalPS2Board::MousePacket(SKernalPS2Port* psPort)
{
	SKernalPointerEvent*	psEvent;
	uint8					uiFirst;
	uint8					uiButtons;
	uint8					uiPressed;
	uint8					uiReleased;
	uint8					uiWaiting;
	int16					iX;
	int16					iY;
	int16					iWheel;

	uiFirst = psPort->auiPacket[0];
	if (uiFirst & PS2_MOUSE_PACKET_OVERFLOW)
	{
		psPort->uiTaken++;
		return;
	}
	iX = (int16)((int16)psPort->auiPacket[1] - ((uiFirst & PS2_MOUSE_PACKET_X_SIGN) ? 256 : 0));
	iY = (int16)(((uiFirst & PS2_MOUSE_PACKET_Y_SIGN) ? 256 : 0) - (int16)psPort->auiPacket[2]);
	iWheel = (psPort->uiPacketSize == 4) ? (int16)(int8)psPort->auiPacket[3] : 0;
	uiButtons = (uint8)(uiFirst & PS2_MOUSE_BUTTONS);
	uiPressed = (uint8)(uiButtons & ~psPort->uiButtons);
	uiReleased = (uint8)(psPort->uiButtons & ~uiButtons);
	psPort->uiButtons = uiButtons;
	psPort->iX = PS2Clamp((int16)(psPort->iX + iX), psPort->iWidth);
	psPort->iY = PS2Clamp((int16)(psPort->iY + iY), psPort->iHeight);
	psPort->uiTaken++;

	uiWaiting = (uint8)(psPort->uiHead - psPort->uiTail);
	if (uiWaiting > 0)
	{
		psEvent = &psPort->asEvents[(uint8)(psPort->uiHead - 1) & PS2_MOUSE_EVENT_MASK];
		if ((uiWaiting >= PS2_MOUSE_EVENTS) || ((uiPressed == 0) && (uiReleased == 0) && (psEvent->uiPressed == 0) && (psEvent->uiReleased == 0)))
		{
			psEvent->iX = PS2AddCounts(psEvent->iX, iX, 0x7FFF);
			psEvent->iY = PS2AddCounts(psEvent->iY, iY, 0x7FFF);
			psEvent->iWheel = (int8)PS2AddCounts(psEvent->iWheel, iWheel, 0x7F);
			psEvent->uiButtons = uiButtons;
			psEvent->uiPressed = (uint8)(psEvent->uiPressed | uiPressed);
			psEvent->uiReleased = (uint8)(psEvent->uiReleased | uiReleased);
			psEvent->iPlaceX = psPort->iX;
			psEvent->iPlaceY = psPort->iY;
			return;
		}
	}
	psEvent = &psPort->asEvents[psPort->uiHead & PS2_MOUSE_EVENT_MASK];
	psEvent->iX = iX;
	psEvent->iY = iY;
	psEvent->iWheel = (int8)iWheel;
	psEvent->uiButtons = uiButtons;
	psEvent->uiPressed = uiPressed;
	psEvent->uiReleased = uiReleased;
	psEvent->iPlaceX = psPort->iX;
	psEvent->iPlaceY = psPort->iY;
	psPort->uiHead = (uint8)(psPort->uiHead + 1);
}


//////////////////////////////////////////////////////////////////////////
//
// The mouse's bounds, the width in uiValue's low word and the height in
// its high, its place moved into them if it isn't.
//
//////////////////////////////////////////////////////////////////////////
void CKernalPS2Board::SetMouseBounds(SKernalPS2Port* psPort, uint32 uiValue)
{
	psPort->iWidth = (int16)(uint16)uiValue;
	psPort->iHeight = (int16)(uint16)(uiValue >> 16);
	psPort->iX = PS2Clamp(psPort->iX, psPort->iWidth);
	psPort->iY = PS2Clamp(psPort->iY, psPort->iHeight);
}


//////////////////////////////////////////////////////////////////////////
//
// The mouse's place, x in uiValue's low word and y in its high, kept in
// its bounds.
//
//////////////////////////////////////////////////////////////////////////
void CKernalPS2Board::SetMousePlace(SKernalPS2Port* psPort, uint32 uiValue)
{
	psPort->iX = PS2Clamp((int16)(uint16)uiValue, psPort->iWidth);
	psPort->iY = PS2Clamp((int16)(uint16)(uiValue >> 16), psPort->iHeight);
}


//////////////////////////////////////////////////////////////////////////
//
// A mouse's waiting events, as many whole ones as fit in uiLength bytes,
// to the running process's memory at uiUserAddress.  Each is taken off
// before it is copied: a copy to a low bank waits for the copier, and the
// interrupt would add to an event still waiting.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalPS2Board::ReadEvents(SKernalPS2Port* psPort, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone)
{
	SKernalPointerEvent	sEvent;

	while ((uiLength >= sizeof(SKernalPointerEvent)) && (psPort->uiHead != psPort->uiTail))
	{
		sEvent = psPort->asEvents[psPort->uiTail & PS2_MOUSE_EVENT_MASK];
		psPort->uiTail = (uint8)(psPort->uiTail + 1);
		if (!KernalCopyToUser(uiUserAddress, (uint8*)&sEvent, sizeof(SKernalPointerEvent)))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		uiUserAddress += sizeof(SKernalPointerEvent);
		uiLength -= sizeof(SKernalPointerEvent);
		*puiDone += sizeof(SKernalPointerEvent);
	}
	return KERNAL_DRIVER_SUCCESS;
}


//The drivers of the PS2 boards, in slot order.
static CKernalPS2Board	gacPS2Boards[PS2_BOARD_MAX_BOARDS];


//////////////////////////////////////////////////////////////////////////
//
// The kernal's loader calls it, once the driver is in place and its
// globals are constructed, for each board it drives: the driver of the
// uiIndex'th, NULL if there are too many.
//
//////////////////////////////////////////////////////////////////////////
extern "C" CKernalDriver* KernalCreateDriver(uint16 uiIndex)
{
	return (uiIndex < PS2_BOARD_MAX_BOARDS) ? &gacPS2Boards[uiIndex] : NULL;
}

