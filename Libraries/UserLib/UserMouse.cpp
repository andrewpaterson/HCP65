#include <string.h>
#include "HCP65PS2Board.h"


#define USER_MOUSE_READ		32		//Bytes PS2MouseRead takes at a time.


//////////////////////////////////////////////////////////////////////////
//
// uiCommand sent to the port, then its uiLength bytes of answer, waited
// for up to uiTicks, into puiAnswer.  KERNAL_DEVICE_FAILED if they aren't
// all there in time.
//
//////////////////////////////////////////////////////////////////////////
static uint16 UserMouseCommand(uint16 uiHandle, uint8 uiCommand, uint8* puiAnswer, uint16 uiLength, uint16 uiTicks)
{
	uint32	uiDone;
	uint16	uiResult;

	uiDone = 0;
	uiResult = KernalDeviceWrite(uiHandle, 0, &uiCommand, 1, &uiDone);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	uiResult = KernalDeviceWait(uiHandle, uiLength, uiTicks);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return (uiResult == KERNAL_DEVICE_TIMEOUT) ? KERNAL_DEVICE_FAILED : uiResult;
	}
	uiDone = 0;
	uiResult = KernalDeviceRead(uiHandle, 0, puiAnswer, uiLength, &uiDone);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	return ((uiDone == uiLength) && (puiAnswer[0] == PS2_MOUSE_ACK)) ? KERNAL_DEVICE_SUCCESS : KERNAL_DEVICE_FAILED;
}


//////////////////////////////////////////////////////////////////////////
//
// The mouse on the open port uiHandle reset, asked for its wheel (the
// sample rates 200, 100 and 80, then its ID) and enabled, at 100 packets
// a second.  KERNAL_DEVICE_FAILED if what is plugged in doesn't answer as
// a mouse.
//
//////////////////////////////////////////////////////////////////////////
uint16 PS2MouseStart(SPS2Mouse* psMouse, uint16 uiHandle)
{
	static const uint8	auiRates[4] = { 200, 100, 80, 100 };
	uint32	uiResult32;
	uint16	uiResult;
	uint8	auiAnswer[3];
	uint8	uiID;
	uint8	i;

	memset(psMouse, 0, sizeof(SPS2Mouse));
	psMouse->uiHandle = uiHandle;
	psMouse->uiPacketSize = 3;
	uiResult = KernalDeviceControl(uiHandle, PS2_BOARD_FLUSH, 0, &uiResult32);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	uiResult = UserMouseCommand(uiHandle, PS2_MOUSE_RESET, auiAnswer, 3, PS2_MOUSE_START_TICKS);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	if ((auiAnswer[1] != PS2_MOUSE_BAT_OK) || (auiAnswer[2] != PS2_MOUSE_ID))
	{
		return KERNAL_DEVICE_FAILED;
	}
	uiID = PS2_MOUSE_ID;
	for (i = 0; i < 4; i++)
	{
		if (i == 3)
		{
			uiResult = UserMouseCommand(uiHandle, PS2_MOUSE_IDENTIFY, auiAnswer, 2, PS2_MOUSE_ANSWER_TICKS);
			if (uiResult != KERNAL_DEVICE_SUCCESS)
			{
				return uiResult;
			}
			uiID = auiAnswer[1];
		}
		uiResult = UserMouseCommand(uiHandle, PS2_MOUSE_SET_SAMPLE_RATE, auiAnswer, 1, PS2_MOUSE_ANSWER_TICKS);
		if (uiResult == KERNAL_DEVICE_SUCCESS)
		{
			uiResult = UserMouseCommand(uiHandle, auiRates[i], auiAnswer, 1, PS2_MOUSE_ANSWER_TICKS);
		}
		if (uiResult != KERNAL_DEVICE_SUCCESS)
		{
			return uiResult;
		}
	}
	if (uiID == PS2_MOUSE_ID_WHEEL)
	{
		psMouse->uiPacketSize = 4;
	}
	return UserMouseCommand(uiHandle, PS2_MOUSE_ENABLE, auiAnswer, 1, PS2_MOUSE_ANSWER_TICKS);
}


//////////////////////////////////////////////////////////////////////////
//
// The packets that have arrived, added up into psMove; the bytes of one
// that hasn't all arrived are kept for the next read.
//
//////////////////////////////////////////////////////////////////////////
uint16 PS2MouseRead(SPS2Mouse* psMouse, SPS2MouseMove* psMove)
{
	uint32	uiDone;
	uint16	uiResult;
	uint16	i;
	uint8	auiBytes[USER_MOUSE_READ];
	uint8	uiByte;
	uint8	uiButtons;

	memset(psMove, 0, sizeof(SPS2MouseMove));
	do
	{
		uiDone = 0;
		uiResult = KernalDeviceRead(psMouse->uiHandle, 0, auiBytes, USER_MOUSE_READ, &uiDone);
		if (uiResult != KERNAL_DEVICE_SUCCESS)
		{
			return uiResult;
		}
		for (i = 0; i < (uint16)uiDone; i++)
		{
			uiByte = auiBytes[i];
			if ((psMouse->uiCount == 0) && !(uiByte & PS2_MOUSE_PACKET_ALWAYS))
			{
				continue;
			}
			psMouse->auiPacket[psMouse->uiCount] = uiByte;
			psMouse->uiCount++;
			if (psMouse->uiCount < psMouse->uiPacketSize)
			{
				continue;
			}
			psMouse->uiCount = 0;
			uiByte = psMouse->auiPacket[0];
			if (uiByte & PS2_MOUSE_PACKET_OVERFLOW)
			{
				continue;
			}
			psMove->iX += (int16)psMouse->auiPacket[1] - ((uiByte & PS2_MOUSE_PACKET_X_SIGN) ? 256 : 0);
			psMove->iY -= (int16)psMouse->auiPacket[2] - ((uiByte & PS2_MOUSE_PACKET_Y_SIGN) ? 256 : 0);
			if (psMouse->uiPacketSize == 4)
			{
				psMove->iWheel += (int16)(int8)psMouse->auiPacket[3];
			}
			uiButtons = (uint8)(uiByte & (PS2_MOUSE_PACKET_LEFT | PS2_MOUSE_PACKET_RIGHT | PS2_MOUSE_PACKET_MIDDLE));
			psMove->uiPressed |= (uint8)(uiButtons & ~psMouse->uiButtons);
			psMove->uiReleased |= (uint8)(psMouse->uiButtons & ~uiButtons);
			psMouse->uiButtons = uiButtons;
		}
	}
	while (uiDone == USER_MOUSE_READ);
	psMove->uiButtons = psMouse->uiButtons;
	return KERNAL_DEVICE_SUCCESS;
}
