#include <string.h>
#include "HCP65PS2Mouse.h"


//////////////////////////////////////////////////////////////////////////
//
// Not plugged in.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Init(void)
{
	mpcPort = NULL;
	mcMutex.Init();
	miX = 0;
	miY = 0;
	miWheel = 0;
	miPointX = 0;
	miPointY = 0;
	mbPoint = false;
	muiButtons = 0;
	muiSentButtons = 0;
	muiLastLength = 0;
	muiNextPacket = 0;
	muiPackets = 0;
	mbOverflow = false;
	mpcFollow = NULL;
	mbFollowing = false;
	muiExpected = 0;
	muiLastTaken = 0;
	muiTakenTick = 0;
	Defaults();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Kill(void)
{
	Detach();
	mcMutex.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// As at power on and after FF or F6: stream mode, not enabled, 100
// packets a second, 4 counts a millimetre, scaling 1:1, and no wheel.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Defaults(void)
{
	muiCommand = 0;
	muiRate = HCP65_PS2_MOUSE_DEFAULT_RATE;
	muiResolution = HCP65_PS2_MOUSE_DEFAULT_RESOLUTION;
	memset(mauiRates, 0, sizeof(mauiRates));
	mbEnabled = false;
	mbRemote = false;
	mbWrap = false;
	mbScaling2 = false;
	mbWheel = false;
}


//////////////////////////////////////////////////////////////////////////
//
// Plugged into pcPort (out of any other), as at power on: its self test
// passes, so it sends AA and its ID.  What it moved before is forgotten.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Attach(CHCP65PS2Port* pcPort)
{
	Detach();
	mpcPort = pcPort;
	mpcPort->SetDevice(this);
	Defaults();
	muiNextPacket = 0;
	SendByte(HCP65_PS2_MOUSE_BAT_OK);
	SendByte(HCP65_PS2_MOUSE_ID);
}


//////////////////////////////////////////////////////////////////////////
//
// Unplugged.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Detach(void)
{
	if (mpcPort && (mpcPort->GetDevice() == this))
	{
		mpcPort->SetDevice(NULL);
	}
	mpcPort = NULL;
	mcMutex.Lock();
	miX = 0;
	miY = 0;
	miWheel = 0;
	mbPoint = false;
	mcMutex.Unlock();
}


CHCP65PS2Port* CHCP65PS2Mouse::GetPort(void) const { return mpcPort; }
bool CHCP65PS2Mouse::IsEnabled(void) const { return mbEnabled; }
bool CHCP65PS2Mouse::HasWheel(void) const { return mbWheel; }
uint8 CHCP65PS2Mouse::GetSampleRate(void) const { return muiRate; }
uint64 CHCP65PS2Mouse::NumPackets(void) const { return muiPackets; }


//////////////////////////////////////////////////////////////////////////
//
// It moved iAcross to the right and iDown down the screen.  Any thread.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Move(int iAcross, int iDown)
{
	mcMutex.Lock();
	miX += iAcross;
	miY += iDown;
	mcMutex.Unlock();
}


//////////////////////////////////////////////////////////////////////////
//
// The buttons in uiButton (HCP65_PS2_MOUSE_LEFT, _RIGHT, _MIDDLE) went
// down (bDown) or up.  Any thread.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Button(uint8 uiButton, bool bDown)
{
	uiButton &= HCP65_PS2_MOUSE_LEFT | HCP65_PS2_MOUSE_RIGHT | HCP65_PS2_MOUSE_MIDDLE;
	mcMutex.Lock();
	muiButtons = bDown ? (uint8)(muiButtons | uiButton) : (uint8)(muiButtons & ~uiButton);
	mcMutex.Unlock();
}


//////////////////////////////////////////////////////////////////////////
//
// The wheel turned iTurns clicks towards the hand (away if negative).
// Any thread.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Wheel(int iTurns)
{
	mcMutex.Lock();
	miWheel += iTurns;
	mcMutex.Unlock();
}


//////////////////////////////////////////////////////////////////////////
//
// The next packet says the mouse moved further than it can say, both
// ways (a real one's, moved too fast for its rate): a computer drops it.
// It is sent even if nothing else has changed.  Any thread.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Overflow(void)
{
	mcMutex.Lock();
	mbOverflow = true;
	mcMutex.Unlock();
}


//////////////////////////////////////////////////////////////////////////
//
// The host's pointer is at (iX, iY) of the computer's picture: the mouse
// moves as far as it is from the last point, if there was one.  Any
// thread.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Point(int iX, int iY)
{
	mcMutex.Lock();
	if (mbPoint)
	{
		miX += iX - miPointX;
		miY += iY - miPointY;
	}
	miPointX = iX;
	miPointY = iY;
	mbPoint = true;
	mcMutex.Unlock();
}


//////////////////////////////////////////////////////////////////////////
//
// The next Point only says where the pointer is.  Any thread.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Unpoint(void)
{
	mcMutex.Lock();
	mbPoint = false;
	mcMutex.Unlock();
}


//////////////////////////////////////////////////////////////////////////
//
// The computer keeps its pointer where pcPlace says: the mouse keeps it
// under the host's point while it is shown (NULL: it doesn't).  Before the
// computer runs.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Follow(CHCP65PS2PointerPlace* pcPlace)
{
	mpcFollow = pcPlace;
	mbFollowing = false;
}


//////////////////////////////////////////////////////////////////////////
//
// A packet, while it is enabled in stream mode, if anything has changed
// (or the computer's pointer isn't at the point: Correct), the port has
// sent all it was given and the sample rate's time is up.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::CatchUp(CHCP65PS2Port* pcPort)
{
	bool	bChanged;

	if (!mbEnabled || mbRemote || mbWrap || (muiCommand != 0) || (pcPort->NumHostToSend() != 0) || (pcPort->GetTick() < muiNextPacket))
	{
		return;
	}
	Correct(pcPort);
	mcMutex.Lock();
	if (!mbWheel)
	{
		miWheel = 0;
	}
	bChanged = (miX != 0) || (miY != 0) || (miWheel != 0) || (muiButtons != muiSentButtons) || mbOverflow;
	mcMutex.Unlock();
	if (bChanged)
	{
		SendPacket(false);
		muiNextPacket = pcPort->GetTick() + HCP65_PS2_TICK_RATE / muiRate;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A packet of what has changed since the last (after FA, for EB): what is
// further than a packet can say stays for the next.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::SendPacket(bool bAcknowledge)
{
	uint8	auiPacket[HCP65_PS2_MOUSE_MAX_PACKET];
	int32	iX;
	int32	iY;
	int32	iWheel;
	uint8	uiLength;
	uint8	uiOverflow;

	mcMutex.Lock();
	uiOverflow = mbOverflow ? (uint8)(HCP65_PS2_MOUSE_X_OVERFLOW | HCP65_PS2_MOUSE_Y_OVERFLOW) : 0;
	mbOverflow = false;
	iX = (miX > HCP65_PS2_MOUSE_MOST) ? HCP65_PS2_MOUSE_MOST : ((miX < -HCP65_PS2_MOUSE_MOST) ? -HCP65_PS2_MOUSE_MOST : miX);
	iY = (miY > HCP65_PS2_MOUSE_MOST) ? HCP65_PS2_MOUSE_MOST : ((miY < -HCP65_PS2_MOUSE_MOST) ? -HCP65_PS2_MOUSE_MOST : miY);
	iWheel = !mbWheel ? 0 : ((miWheel > HCP65_PS2_MOUSE_MOST_WHEEL) ? HCP65_PS2_MOUSE_MOST_WHEEL :
			((miWheel < -HCP65_PS2_MOUSE_MOST_WHEEL) ? -HCP65_PS2_MOUSE_MOST_WHEEL : miWheel));
	miX -= iX;
	miY -= iY;
	miWheel = mbWheel ? miWheel - iWheel : 0;
	muiSentButtons = muiButtons;
	mcMutex.Unlock();

	//Up the desk is positive.
	iY = -iY;
	auiPacket[0] = (uint8)(muiSentButtons | HCP65_PS2_MOUSE_ALWAYS | ((iX < 0) ? HCP65_PS2_MOUSE_X_SIGN : 0) | ((iY < 0) ? HCP65_PS2_MOUSE_Y_SIGN : 0) | uiOverflow);
	auiPacket[1] = (uint8)iX;
	auiPacket[2] = (uint8)iY;
	auiPacket[3] = (uint8)iWheel;
	uiLength = mbWheel ? 4 : 3;
	if (bAcknowledge)
	{
		SendByte(HCP65_PS2_MOUSE_ACK);
	}
	Send(auiPacket, uiLength);
	muiPackets++;
	muiExpected++;
	muiTakenTick = mpcPort ? mpcPort->GetTick() : 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Followed, a packet is due: if the computer shows its pointer and has
// taken all the packets sent, what is still to move is from its pointer
// to the point, if there is one.  Otherwise it is what the point moved,
// as without Follow.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Correct(CHCP65PS2Port* pcPort)
{
	int		iX;
	int		iY;
	uint8	uiTaken;
	uint64	uiTick;

	if (!mpcFollow || !mpcFollow->GetPointerPlace(&iX, &iY, &uiTaken))
	{
		return;
	}
	uiTick = pcPort->GetTick();
	if (!mbFollowing)
	{
		mbFollowing = true;
		muiExpected = uiTaken;
		muiLastTaken = uiTaken;
		muiTakenTick = uiTick;
	}
	if (uiTaken != muiLastTaken)
	{
		muiLastTaken = uiTaken;
		muiTakenTick = uiTick;
	}
	else if ((uiTaken != muiExpected) && (uiTick - muiTakenTick >= HCP65_PS2_MOUSE_FOLLOW_LOST))
	{
		muiExpected = uiTaken;
	}
	if (uiTaken != muiExpected)
	{
		return;
	}

	mcMutex.Lock();
	if (mbPoint)
	{
		miX = miPointX - iX;
		miY = miPointY - iY;
	}
	mcMutex.Unlock();
}


//////////////////////////////////////////////////////////////////////////
//
// A byte from the computer: a command, or the argument of the last one.
// A command stops a packet being made until it and its argument are
// answered.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Received(CHCP65PS2Port* pcPort, uint8 uiByte)
{
	uint8	auiStatus[4];

	if (mbWrap && (uiByte != HCP65_PS2_MOUSE_WRAP_OFF) && (uiByte != HCP65_PS2_MOUSE_RESET))
	{
		SendByte(uiByte);
		return;
	}
	if (muiCommand != 0)
	{
		Argument(uiByte);
		return;
	}

	switch (uiByte)
	{
	case HCP65_PS2_MOUSE_RESET:
		Defaults();
		SendByte(HCP65_PS2_MOUSE_ACK);
		SendByte(HCP65_PS2_MOUSE_BAT_OK);
		SendByte(HCP65_PS2_MOUSE_ID);
		break;

	case HCP65_PS2_MOUSE_RESEND:
		if (mpcPort && (muiLastLength > 0))
		{
			mpcPort->HostSend(mauiLast, muiLastLength);
		}
		break;

	case HCP65_PS2_MOUSE_DEFAULTS:
		Defaults();
		SendByte(HCP65_PS2_MOUSE_ACK);
		break;

	case HCP65_PS2_MOUSE_ENABLE:
		mbEnabled = true;
		SendByte(HCP65_PS2_MOUSE_ACK);
		break;

	case HCP65_PS2_MOUSE_DISABLE:
		mbEnabled = false;
		SendByte(HCP65_PS2_MOUSE_ACK);
		break;

	case HCP65_PS2_MOUSE_IDENTIFY:
		SendByte(HCP65_PS2_MOUSE_ACK);
		SendByte(mbWheel ? HCP65_PS2_MOUSE_ID_WHEEL : HCP65_PS2_MOUSE_ID);
		break;

	case HCP65_PS2_MOUSE_SAMPLE_RATE:
	case HCP65_PS2_MOUSE_RESOLUTION:
		muiCommand = uiByte;
		SendByte(HCP65_PS2_MOUSE_ACK);
		break;

	case HCP65_PS2_MOUSE_SCALING_1:
	case HCP65_PS2_MOUSE_SCALING_2:
		mbScaling2 = uiByte == HCP65_PS2_MOUSE_SCALING_2;
		SendByte(HCP65_PS2_MOUSE_ACK);
		break;

	case HCP65_PS2_MOUSE_STATUS:
		auiStatus[0] = HCP65_PS2_MOUSE_ACK;
		auiStatus[1] = (uint8)((mbRemote ? 0x40 : 0) | (mbEnabled ? 0x20 : 0) | (mbScaling2 ? 0x10 : 0) |
				((muiButtons & HCP65_PS2_MOUSE_LEFT) ? 0x04 : 0) | ((muiButtons & HCP65_PS2_MOUSE_MIDDLE) ? 0x02 : 0) |
				((muiButtons & HCP65_PS2_MOUSE_RIGHT) ? 0x01 : 0));
		auiStatus[2] = muiResolution;
		auiStatus[3] = muiRate;
		Send(auiStatus, 4);
		break;

	case HCP65_PS2_MOUSE_STREAM:
	case HCP65_PS2_MOUSE_REMOTE:
		mbRemote = uiByte == HCP65_PS2_MOUSE_REMOTE;
		SendByte(HCP65_PS2_MOUSE_ACK);
		break;

	case HCP65_PS2_MOUSE_READ:
		SendPacket(true);
		break;

	case HCP65_PS2_MOUSE_WRAP_ON:
		mbWrap = true;
		SendByte(HCP65_PS2_MOUSE_ACK);
		break;

	case HCP65_PS2_MOUSE_WRAP_OFF:
		mbWrap = false;
		SendByte(HCP65_PS2_MOUSE_ACK);
		break;

	default:
		SendByte(HCP65_PS2_MOUSE_RESEND_ANSWER);
		break;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The argument of F3 (10 to 200 packets a second: another value is
// refused, FE) or E8 (0 to 3).  The sample rates 200, 100 and 80 one after
// another turn the wheel on.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Argument(uint8 uiByte)
{
	uint8	uiCommand;

	uiCommand = muiCommand;
	muiCommand = 0;
	if (uiCommand == HCP65_PS2_MOUSE_SAMPLE_RATE)
	{
		if ((uiByte < 10) || (uiByte > 200))
		{
			SendByte(HCP65_PS2_MOUSE_RESEND_ANSWER);
			return;
		}
		muiRate = uiByte;
		mauiRates[0] = mauiRates[1];
		mauiRates[1] = mauiRates[2];
		mauiRates[2] = uiByte;
		if ((mauiRates[0] == 200) && (mauiRates[1] == 100) && (mauiRates[2] == 80))
		{
			mbWheel = true;
		}
	}
	else
	{
		if (uiByte > 3)
		{
			SendByte(HCP65_PS2_MOUSE_RESEND_ANSWER);
			return;
		}
		muiResolution = uiByte;
	}
	SendByte(HCP65_PS2_MOUSE_ACK);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65PS2Mouse::Send(const uint8* puiBytes, uint8 uiLength)
{
	if (mpcPort)
	{
		memcpy(mauiLast, puiBytes, uiLength);
		muiLastLength = uiLength;
		mpcPort->HostSend(puiBytes, uiLength);
	}
}


void CHCP65PS2Mouse::SendByte(uint8 uiByte)
{
	Send(&uiByte, 1);
}
