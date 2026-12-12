#ifndef __HCP65_PS2_MOUSE_H__
#define __HCP65_PS2_MOUSE_H__
#include "BaseLib/Mutex.h"
#include "HCP65PS2.h"


#define HCP65_PS2_MOUSE_ACK				0xFA
#define HCP65_PS2_MOUSE_RESEND_ANSWER	0xFE
#define HCP65_PS2_MOUSE_BAT_OK			0xAA	//The self test passed: sent, with its ID after it, at power on and after a reset.
#define HCP65_PS2_MOUSE_ID				0x00	//A mouse of two axes and three buttons.
#define HCP65_PS2_MOUSE_ID_WHEEL		0x03	//One with a wheel as well.

#define HCP65_PS2_MOUSE_SCALING_1		0xE6
#define HCP65_PS2_MOUSE_SCALING_2		0xE7
#define HCP65_PS2_MOUSE_RESOLUTION		0xE8
#define HCP65_PS2_MOUSE_STATUS			0xE9
#define HCP65_PS2_MOUSE_STREAM			0xEA
#define HCP65_PS2_MOUSE_READ			0xEB
#define HCP65_PS2_MOUSE_WRAP_OFF		0xEC
#define HCP65_PS2_MOUSE_WRAP_ON			0xEE
#define HCP65_PS2_MOUSE_REMOTE			0xF0
#define HCP65_PS2_MOUSE_IDENTIFY		0xF2
#define HCP65_PS2_MOUSE_SAMPLE_RATE		0xF3
#define HCP65_PS2_MOUSE_ENABLE			0xF4
#define HCP65_PS2_MOUSE_DISABLE			0xF5
#define HCP65_PS2_MOUSE_DEFAULTS		0xF6
#define HCP65_PS2_MOUSE_RESEND			0xFE
#define HCP65_PS2_MOUSE_RESET			0xFF

//A packet's first byte.
#define HCP65_PS2_MOUSE_LEFT			0x01
#define HCP65_PS2_MOUSE_RIGHT			0x02
#define HCP65_PS2_MOUSE_MIDDLE			0x04
#define HCP65_PS2_MOUSE_ALWAYS			0x08
#define HCP65_PS2_MOUSE_X_SIGN			0x10
#define HCP65_PS2_MOUSE_Y_SIGN			0x20
#define HCP65_PS2_MOUSE_X_OVERFLOW		0x40
#define HCP65_PS2_MOUSE_Y_OVERFLOW		0x80

#define HCP65_PS2_MOUSE_DEFAULT_RATE	100		//Packets a second.
#define HCP65_PS2_MOUSE_DEFAULT_RESOLUTION	2	//4 counts a millimetre.
#define HCP65_PS2_MOUSE_MOST			255		//The furthest a packet says it moved, each way: the rest is in the next.
#define HCP65_PS2_MOUSE_MOST_WHEEL		7
#define HCP65_PS2_MOUSE_MAX_PACKET		4


//A PS/2 mouse plugged into a port (Attach): two axes, three buttons and a wheel.  It sends AA 00 when it is plugged in,
//as at power on, and then nothing until the computer enables it (F4).
//
//Move, Button and Wheel are what the hand does, and can come from another thread (the window's): they are added up under
//a lock.  While it is enabled, in stream mode, a packet of what has changed is sent each time the port is caught up, has
//nothing of the mouse's still to send and the sample rate's time has passed since the last: buttons, signs and the
//always-set bit (HCP65_PS2_MOUSE_*), then how far it moved across and up, each -255 to 255 with its sign in the first
//byte (what is further waits for the next packet; the overflow bits aren't used).  Move's iDown is down the screen;
//the packet's is up the desk.  Before the computer has asked for the wheel the wheel's turns are dropped.
//
//Point is for a host whose own pointer is over a picture of the computer's screen: the mouse moves as far as the
//point did since the last one (the first, or the first after Unpoint, only says where the point is), so a pointer
//the computer moves a pixel for each count stays under the host's.
//
//The wheel is the IntelliMouse's: once the computer has set the sample rate to 200, 100 and 80 its ID is 03 and its
//packets have a fourth byte, the wheel's turns (-7 to 7 a packet, towards the hand positive).
//
//The commands it answers: FF reset (FA AA 00; its defaults, and no wheel), F6 defaults (FA), F4 enable and F5 disable
//(FA), F2 identify (FA and the ID), F3 sample rate and E8 resolution (FA, then FA for the argument), E6 and E7 scaling
//(FA), E9 status (FA and three bytes: mode, enabled, scaling and buttons; resolution; sample rate), EA stream mode and
//F0 remote mode (FA), EB read (FA and a packet, of what has changed or not), EE wrap mode (FA: every byte but EC and FF
//comes back until EC), FE resend (its last packet, or byte).  Anything else gets FE.  Scaling isn't applied.
class CHCP65PS2Mouse : public CHCP65PS2Device
{
protected:
	CHCP65PS2Port*	mpcPort;
	CMutex			mcMutex;
	int32			miX;				//Moved since the last packet, under mcMutex: across,
	int32			miY;				//down the screen,
	int32			miWheel;			//and the wheel towards the hand.
	int32			miPointX;			//Point's last, under mcMutex.
	int32			miPointY;
	bool			mbPoint;			//There is one.
	uint8			muiButtons;			//HCP65_PS2_MOUSE_LEFT, _RIGHT and _MIDDLE as they are, under mcMutex.
	uint8			muiSentButtons;		//As the last packet had them.
	uint8			muiCommand;			//The command whose argument is due, 0 if none.
	uint8			mauiLast[HCP65_PS2_MOUSE_MAX_PACKET];	//What FE sends again.
	uint8			muiLastLength;
	uint8			muiRate;
	uint8			muiResolution;
	uint8			mauiRates[3];		//The last three sample rates set: the wheel's knock.
	uint64			muiNextPacket;		//The port's tick a packet may next be sent at.
	uint64			muiPackets;
	bool			mbOverflow;			//The next packet says it overflowed (Overflow), under mcMutex.
	bool			mbEnabled;
	bool			mbRemote;
	bool			mbWrap;
	bool			mbScaling2;
	bool			mbWheel;

public:
	void	Init(void);
	void	Kill(void);

	void	Attach(CHCP65PS2Port* pcPort);
	void	Detach(void);
	CHCP65PS2Port*	GetPort(void) const;

	void	Move(int iAcross, int iDown);
	void	Button(uint8 uiButton, bool bDown);
	void	Wheel(int iTurns);
	void	Point(int iX, int iY);
	void	Unpoint(void);
	void	Overflow(void);

	bool	IsEnabled(void) const;
	bool	HasWheel(void) const;
	uint8	GetSampleRate(void) const;
	uint64	NumPackets(void) const;

	void	Received(CHCP65PS2Port* pcPort, uint8 uiByte) override;
	void	CatchUp(CHCP65PS2Port* pcPort) override;

protected:
	void	Defaults(void);
	void	Send(const uint8* puiBytes, uint8 uiLength);
	void	SendByte(uint8 uiByte);
	void	SendPacket(bool bAcknowledge);
	void	Argument(uint8 uiByte);
};


#endif // __HCP65_PS2_MOUSE_H__
