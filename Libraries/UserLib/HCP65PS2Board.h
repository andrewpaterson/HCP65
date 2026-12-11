#ifndef __HCP65_PS2_BOARD_H__
#define __HCP65_PS2_BOARD_H__
#include "HCP65User.h"


//The HCP65 PS2 Board (HCP65Lib/HCP65PS2.h has the board) through its driver, \OS\Drivers\PS2.DRV: open a port with
//KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, index, unit, &handle) (HCP65User.h).  Two PS/2 ports, for a
//keyboard or a mouse.  Each port is opened on its own: two programs can have one each.
//
//A port is a stream of the bytes its device sends, as it sends them: a keyboard's scan codes (set 2: 1C is A down,
//F0 1C A up), and its answers to commands (FA ...).  The driver doesn't interpret them.  KernalDeviceRead takes what
//has arrived, up to the length, without waiting (the offset is ignored): *puiDone may be 0.  KernalDeviceWait waits for
//bytes to arrive.  A port opens with nothing buffered; bytes that arrive while it is closed are kept until it is opened.
//
//KernalDeviceWrite sends bytes to the device, one at a time, each acknowledged by the device on the line: a command
//(FF reset, ED set LEDs ...) or a command's argument.  What the device answers (FA) arrives to be read, as any byte
//does: wait for it before sending a command's argument.  Write fails (KERNAL_DEVICE_FAILED, having sent what *puiDone
//says) if the device doesn't clock a byte in, or doesn't acknowledge it, in PS2_BOARD_SEND_TICKS: nothing is plugged
//in, say.  While a byte is being sent the device can't send, and anything it was sending is sent again afterwards.
#define PS2_BOARD_MANUFACTURER			"HCP65"
#define PS2_BOARD_NAME					"PS2 Board"

//Units.
#define PS2_BOARD_PORT_1				0
#define PS2_BOARD_PORT_2				1

#define PS2_BOARD_BUFFER_SIZE			255		//Bytes the driver buffers, per port.
#define PS2_BOARD_SEND_TICKS			8		//About 30ms (KERNAL_DEVICE_TICKS_PER_SECOND): a device clocks within 15ms.

//KernalDeviceControl codes.
#define PS2_BOARD_GET_RX_COUNT			0		//Bytes waiting to be read.
#define PS2_BOARD_FLUSH					1		//Drops the bytes waiting to be read.
#define PS2_BOARD_GET_OVERRUNS			2		//Bytes lost since the last GET_OVERRUNS (or the open) because the buffer was full, then cleared.

//KernalDeviceWait's value: how many bytes, 1 to PS2_BOARD_BUFFER_SIZE, to wait for.

//Keyboard commands and answers (set 2).
#define PS2_KEYBOARD_SET_LEDS			0xED	//Argument: PS2_KEYBOARD_LED_*.
#define PS2_KEYBOARD_ECHO				0xEE
#define PS2_KEYBOARD_IDENTIFY			0xF2
#define PS2_KEYBOARD_ENABLE				0xF4
#define PS2_KEYBOARD_DISABLE			0xF5
#define PS2_KEYBOARD_RESET				0xFF
#define PS2_KEYBOARD_ACK				0xFA
#define PS2_KEYBOARD_RESEND				0xFE
#define PS2_KEYBOARD_BAT_OK				0xAA	//After a reset (and at power on): its self test passed.
#define PS2_KEYBOARD_EXTENDED			0xE0	//Before an extended key's code.
#define PS2_KEYBOARD_BREAK				0xF0	//Before a key's code when it goes up.

#define PS2_KEYBOARD_LED_SCROLL			0x01
#define PS2_KEYBOARD_LED_NUM			0x02
#define PS2_KEYBOARD_LED_CAPS			0x04


//A mouse.  After a reset (FF: FA AA and its ID, 00) it sends nothing until it is enabled (F4).  Then it sends a packet
//whenever it moves or a button changes, as often as its sample rate: its buttons and signs (PS2_MOUSE_PACKET_*), how
//far it moved across, and how far up the desk, each 8 bits whose ninth, the sign, is in the first byte.  A mouse with
//a wheel answers ID 03 once its sample rate has been set to 200, 100 and 80, and its packets then have a fourth byte,
//the wheel's turns.
//
//PS2MouseStart does that on an open port (UserMouse.cpp): resets what is plugged in, asks for the wheel and enables
//it.  KERNAL_DEVICE_FAILED if it isn't a mouse (a keyboard, or nothing).  PS2MouseRead takes the packets that have
//arrived, without waiting, and adds them up: how far it moved (iY down the screen), the wheel's turns (towards the hand
//positive), the buttons as they are now (PS2_MOUSE_PACKET_LEFT, _RIGHT, _MIDDLE), and those that went down or up since
//the last read.  A byte that can't start a packet is skipped, so it finds the packets again after bytes are lost.
//KernalDeviceWait on the port waits for bytes (PS2MouseRead's are a packet's size, psMouse->uiPacketSize).
#define PS2_MOUSE_SET_RESOLUTION		0xE8	//Argument: 0 to 3, 1, 2, 4 or 8 counts a millimetre.
#define PS2_MOUSE_IDENTIFY				0xF2
#define PS2_MOUSE_SET_SAMPLE_RATE		0xF3	//Argument: packets a second, 10 to 200.
#define PS2_MOUSE_ENABLE				0xF4
#define PS2_MOUSE_DISABLE				0xF5
#define PS2_MOUSE_RESET					0xFF
#define PS2_MOUSE_ACK					0xFA
#define PS2_MOUSE_BAT_OK				0xAA
#define PS2_MOUSE_ID					0x00
#define PS2_MOUSE_ID_WHEEL				0x03

#define PS2_MOUSE_PACKET_LEFT			0x01
#define PS2_MOUSE_PACKET_RIGHT			0x02
#define PS2_MOUSE_PACKET_MIDDLE			0x04
#define PS2_MOUSE_PACKET_ALWAYS			0x08	//Set in every packet's first byte.
#define PS2_MOUSE_PACKET_X_SIGN			0x10
#define PS2_MOUSE_PACKET_Y_SIGN			0x20
#define PS2_MOUSE_PACKET_OVERFLOW		0xC0	//It moved further than the packet can say: the packet is dropped.

#define PS2_MOUSE_START_TICKS			(2 * KERNAL_DEVICE_TICKS_PER_SECOND)	//A mouse's self test takes up to half a second.
#define PS2_MOUSE_ANSWER_TICKS			(KERNAL_DEVICE_TICKS_PER_SECOND / 4)


//A mouse on a port, for PS2MouseRead.
struct SPS2Mouse
{
	uint16	uiHandle;
	uint8	uiPacketSize;		//3, or 4 with a wheel.
	uint8	uiCount;			//Bytes of the next packet that have arrived.
	uint8	auiPacket[4];
	uint8	uiButtons;
};


//What a mouse did since the last PS2MouseRead.
struct SPS2MouseMove
{
	int16	iX;
	int16	iY;
	int16	iWheel;
	uint8	uiButtons;
	uint8	uiPressed;
	uint8	uiReleased;
};


uint16	PS2MouseStart(SPS2Mouse* psMouse, uint16 uiHandle);
uint16	PS2MouseRead(SPS2Mouse* psMouse, SPS2MouseMove* psMove);


#endif // __HCP65_PS2_BOARD_H__

