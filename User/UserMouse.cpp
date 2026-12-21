#include <string.h>
#include "HCP65PS2Board.h"


#define USER_MOUSE_READ		32		//Bytes PS2MouseRead takes at a time.


//////////////////////////////////////////////////////////////////////////
//
// The mouse on the open port uiHandle started by the driver, for its
// bytes (HCP65PS2Board.h's PS2_BOARD_START_MOUSE: reset, asked for its
// wheel and enabled, at 100 packets a second).  KERNAL_DEVICE_FAILED if
// what is plugged in doesn't answer as a mouse.
//
//////////////////////////////////////////////////////////////////////////
uint16 PS2MouseStart(SPS2Mouse* psMouse, uint16 uiHandle)
{
	uint32	uiResult32;
	uint16	uiResult;

	memset(psMouse, 0, sizeof(SPS2Mouse));
	psMouse->uiHandle = uiHandle;
	psMouse->uiPacketSize = 3;
	uiResult32 = 0;
	uiResult = KernalDeviceControl(uiHandle, PS2_BOARD_START_MOUSE, 0, &uiResult32);
	if (uiResult == KERNAL_DEVICE_SUCCESS)
	{
		psMouse->uiPacketSize = (uint8)uiResult32;
	}
	return uiResult;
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
