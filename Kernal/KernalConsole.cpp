#include <string.h>
#include "BaseLib/FatFile.h"
#include "UserLib/HCP65User.h"
#include "UserLib/HCP65UARTBoard.h"
#include "UserLib/HCP65PS2Board.h"
#include "UserLib/HCP65VideoBoard.h"
#include "KernalProcess.h"
#include "KernalStartUp.h"
#include "KernalScheduler.h"
#include "KernalConsole.h"


CKernalConsole	gcKernalConsole;
static uint8	gauiKernalConsoleFont[KERNAL_CONSOLE_FONT_CHUNK];


//////////////////////////////////////////////////////////////////////////
//
// Nothing taken yet.
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::Init(void)
{
	mpcOutput = NULL;
	muiOutputUnit = 0;
	mbVideo = false;
	mpcInput = NULL;
	muiInputUnit = 0;
	mbKeyboard = false;
	mbKeyboardBusy = false;
	mbCopyToUART = false;
	mpcCopy = NULL;
	muiCopyUnit = 0;
	muiColumn = 0;
	muiRow = 0;
	muiColumns = 0;
	muiRows = 0;
	mcKeyboard.Init();
	mbCapsLock = false;
	mbGraphics = false;
	muiVideoMode = VIDEO_MODE_640_480;
	mbCursorShown = false;
	muiTyped = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The console's output is the Video Board's text.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalConsole::IsVideo(void)
{
	return mbVideo;
}


//////////////////////////////////////////////////////////////////////////
//
// What is written to the Video Board's text goes to the UART Board's TTL
// port as well (STARTUP.TXT's "console uart"), from the next write.
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::SetCopyToUART(bool bCopy)
{
	mbCopyToUART = bCopy;
}


//////////////////////////////////////////////////////////////////////////
//
// The start up program has ended: after it the kernal waits with
// interrupts off, so what is queued for the UART Board would never go.
// The console's UART unit is closed, which waits up to a second for it
// to be sent (CKernalUARTBoard::CloseUnit).
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::Finish(void)
{
	CKernalDriver*	pcUART;

	pcUART = KernalFindDriver(UART_BOARD_MANUFACTURER, UART_BOARD_NAME, 0);
	if (!pcUART || ((mpcOutput != pcUART) && (mpcInput != pcUART) && (mpcCopy != pcUART)))
	{
		return;
	}
	pcUART->Close(UART_BOARD_TTL, KERNAL_CONSOLE_OWNER);
	if (mpcOutput == pcUART)
	{
		mpcOutput = NULL;
	}
	if (mpcInput == pcUART)
	{
		mpcInput = NULL;
	}
	mpcCopy = NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// A process has the picture (the text isn't drawn) or has given it back:
// the text starts again in its mode, blank.  The keyboard is lent with
// the picture: the console closes the PS2 Board's port, for the process
// to open and read the keys' codes, and takes it again (Take) the next
// time something is read from the console, if no process has it then.
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::SetGraphics(bool bGraphics)
{
	mbGraphics = bGraphics;
	if (bGraphics && mbKeyboard)
	{
		mpcInput->Close(PS2_BOARD_PORT_1, KERNAL_CONSOLE_OWNER);
		mpcInput = NULL;
		mbKeyboard = false;
		muiTyped = 0;
	}
	if (!bGraphics && mbVideo)
	{
		VideoMode(muiVideoMode);
	}
}


static CFatFile	gcKernalConsoleFontFile;		//TakeVideo's font file, read on the file stack (KernalOnFileStack).
static lsize	guiKernalConsoleFontRead;
static bool		gbKernalConsoleFontResult;


//////////////////////////////////////////////////////////////////////////
//
// TakeVideo's jobs on the file stack: the font file opened, a chunk of it
// read into gauiKernalConsoleFont, and closed.
//
//////////////////////////////////////////////////////////////////////////
static void KernalConsoleFontOpen(void)
{
	gcKernalConsoleFontFile.Init(&gcKernalVolume);
	gbKernalConsoleFontResult = gcKernalConsoleFontFile.Open(KERNAL_CONSOLE_FONT_FILE, FAT_FILE_ACCESS_READ) == FAT_SUCCESS;
}


static void KernalConsoleFontRead(void)
{
	guiKernalConsoleFontRead = 0;
	gbKernalConsoleFontResult = gcKernalConsoleFontFile.Read(gauiKernalConsoleFont, KERNAL_CONSOLE_FONT_CHUNK, &guiKernalConsoleFontRead) == FAT_SUCCESS;
}


static void KernalConsoleFontClose(void)
{
	gcKernalConsoleFontFile.Close();
}


//////////////////////////////////////////////////////////////////////////
//
// The Video Board's text: its font loaded from the SD card, 640x480 (80
// by 30) and the cursor at the top left.  False (and the board let go) if
// there is no Video Board, its font or its pixels.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalConsole::TakeVideo(void)
{
	CKernalDriver*	pcVideo;
	uint32			uiOffset;
	uint32			uiDone;
	bool			bResult;

	pcVideo = KernalFindDriver(VIDEO_BOARD_MANUFACTURER, VIDEO_BOARD_NAME, 0);
	if (!pcVideo || (pcVideo->Open(VIDEO_BOARD_TEXT, KERNAL_CONSOLE_OWNER) != KERNAL_DRIVER_SUCCESS))
	{
		return false;
	}

	//The font file to the driver, a chunk at a time: the driver says if it is too big, and when the mode is set if it
	//isn't a font.
	//The file's reads go on the file stack (KernalOnFileStack), the driver's writes, which may sleep, on the process's.
	uiOffset = 0;
	KernalOnFileStack(KernalConsoleFontOpen);
	bResult = gbKernalConsoleFontResult;
	if (bResult)
	{
		do
		{
			KernalOnFileStack(KernalConsoleFontRead);
			bResult = gbKernalConsoleFontResult;
			if (bResult && (guiKernalConsoleFontRead > 0))
			{
				uiDone = 0;
				KernalSetKernalCopy(true);
				bResult = pcVideo->Write(VIDEO_BOARD_FONT, uiOffset, (uint32)gauiKernalConsoleFont, (uint32)guiKernalConsoleFontRead, &uiDone) == KERNAL_DRIVER_SUCCESS;
				KernalSetKernalCopy(false);
				uiOffset += (uint32)guiKernalConsoleFontRead;
			}
		}
		while (bResult && (guiKernalConsoleFontRead == KERNAL_CONSOLE_FONT_CHUNK));
		KernalOnFileStack(KernalConsoleFontClose);
	}
	mpcOutput = pcVideo;
	muiOutputUnit = VIDEO_BOARD_TEXT;
	bResult = bResult && (VideoMode(VIDEO_MODE_640_480) == KERNAL_DRIVER_SUCCESS);
	if (!bResult)
	{
		mpcOutput = NULL;
		pcVideo->Close(VIDEO_BOARD_TEXT, KERNAL_CONSOLE_OWNER);
		return false;
	}
	mbVideo = true;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The PS2 Board's port 1, for a keyboard.  False if there is no PS2
// Board, or a process has the port (mbKeyboardBusy).
//
//////////////////////////////////////////////////////////////////////////
bool CKernalConsole::TakeKeyboard(void)
{
	CKernalDriver*	pcPS2;

	pcPS2 = KernalFindDriver(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0);
	if (!pcPS2)
	{
		mbKeyboardBusy = false;
		return false;
	}
	if (pcPS2->Open(PS2_BOARD_PORT_1, KERNAL_CONSOLE_OWNER) != KERNAL_DRIVER_SUCCESS)
	{
		mbKeyboardBusy = true;
		return false;
	}
	mpcInput = pcPS2;
	muiInputUnit = PS2_BOARD_PORT_1;
	mbKeyboard = true;
	mbKeyboardBusy = false;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The console's input fell back to the UART Board because a process had
// the keyboard (a program that gave the picture back still holding it):
// the keyboard is asked for again, and once it is the console's the
// UART's unit is closed, unless the output or the copy uses it too.
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::RetakeKeyboard(void)
{
	CKernalDriver*	pcUART;
	uint16			uiUnit;

	pcUART = mpcInput;
	uiUnit = muiInputUnit;
	if (!TakeKeyboard())
	{
		return;
	}
	muiTyped = 0;
	if (((mpcOutput == pcUART) && (muiOutputUnit == uiUnit)) || ((mpcCopy == pcUART) && (muiCopyUnit == uiUnit)))
	{
		return;
	}
	pcUART->Close(uiUnit, KERNAL_CONSOLE_OWNER);
}


//////////////////////////////////////////////////////////////////////////
//
// The boards' units, if they aren't taken already and are there to take:
// the Video Board and the keyboard, or else the UART Board's TTL port.
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::Take(void)
{
	CKernalDriver*	pcUART;

	if (mpcOutput && mpcInput)
	{
		//Not while a process has the picture: the keyboard is lent with it.
		if (mbKeyboardBusy && !mbKeyboard && !mbGraphics)
		{
			RetakeKeyboard();
		}
		TakeCopy();
		return;
	}
	if (mbGraphics)
	{
		//A process has the picture: the output is taken once it is given back.  The keyboard was lent with the
		//picture (SetGraphics); a process that reads the console instead gets it back here, if none has opened it.
		if (!mpcInput)
		{
			TakeKeyboard();
		}
		return;
	}
	if (!mpcOutput)
	{
		TakeVideo();
	}
	if (!mpcInput)
	{
		TakeKeyboard();
	}
	if (mpcOutput && mpcInput)
	{
		return;
	}

	pcUART = KernalFindDriver(UART_BOARD_MANUFACTURER, UART_BOARD_NAME, 0);
	if (pcUART && (pcUART->Open(UART_BOARD_TTL, KERNAL_CONSOLE_OWNER) == KERNAL_DRIVER_SUCCESS))
	{
		if (!mpcOutput)
		{
			mpcOutput = pcUART;
			muiOutputUnit = UART_BOARD_TTL;
		}
		if (!mpcInput)
		{
			mpcInput = pcUART;
			muiInputUnit = UART_BOARD_TTL;
		}
	}
	TakeCopy();
}


//////////////////////////////////////////////////////////////////////////
//
// The UART Board's TTL port for SetCopyToUART's copy, if it is asked for,
// the output is the Video Board's and it isn't taken yet: the input's if
// that is the port already (a machine without a keyboard), else opened.
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::TakeCopy(void)
{
	CKernalDriver*	pcUART;

	if (!mbCopyToUART || !mbVideo || mpcCopy)
	{
		return;
	}
	pcUART = KernalFindDriver(UART_BOARD_MANUFACTURER, UART_BOARD_NAME, 0);
	if (pcUART == NULL)
	{
		return;
	}
	if ((mpcInput == pcUART) && (muiInputUnit == UART_BOARD_TTL))
	{
		mpcCopy = pcUART;
	}
	else if (pcUART->Open(UART_BOARD_TTL, KERNAL_CONSOLE_OWNER) == KERNAL_DRIVER_SUCCESS)
	{
		mpcCopy = pcUART;
	}
	muiCopyUnit = UART_BOARD_TTL;
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes of kernal memory to the UART, waiting while it is busy.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalConsole::Send(const uint8* puiBytes, uint32 uiLength)
{
	return SendTo(mpcOutput, muiOutputUnit, puiBytes, uiLength);
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes of kernal memory to pcDriver's unit (a UART's), waiting
// while it is busy.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalConsole::SendTo(CKernalDriver* pcDriver, uint16 uiUnit, const uint8* puiBytes, uint32 uiLength)
{
	uint32	uiSent;
	uint32	uiDone;
	uint16	uiResult;

	uiResult = KERNAL_DRIVER_SUCCESS;
	uiSent = 0;
	KernalSetKernalCopy(true);
	while (uiSent < uiLength)
	{
		uiDone = 0;
		uiResult = pcDriver->Write(uiUnit, 0, (uint32)&puiBytes[uiSent], uiLength - uiSent, &uiDone);
		uiSent += uiDone;
		if ((uiResult != KERNAL_DRIVER_SUCCESS) && (uiResult != KERNAL_DRIVER_TIMEOUT))
		{
			break;
		}
		uiResult = KERNAL_DRIVER_SUCCESS;
	}
	KernalSetKernalCopy(false);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalConsole::SendText(const char* szText)
{
	return Send((const uint8*)szText, (uint32)strlen(szText));
}


//////////////////////////////////////////////////////////////////////////
//
// A Video Board control, from the kernal.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalConsole::VideoControl(uint16 uiCode, uint32 uiValue, uint32* puiResult)
{
	uint32	uiResult;

	uiResult = 0;
	uiCode = mpcOutput->Control(muiOutputUnit, uiCode, uiValue, &uiResult);
	if (puiResult)
	{
		*puiResult = uiResult;
	}
	return uiCode;
}


//////////////////////////////////////////////////////////////////////////
//
// The Video Board in text mode uiMode, cleared, and its size.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalConsole::VideoMode(uint32 uiMode)
{
	uint32	uiColumns;
	uint32	uiRows;
	uint16	uiResult;

	uiResult = VideoControl(VIDEO_BOARD_SET_TEXT_MODE, uiMode, NULL);
	if (uiResult != KERNAL_DRIVER_SUCCESS)
	{
		return uiResult;
	}
	VideoControl(VIDEO_BOARD_GET_COLUMNS, 0, &uiColumns);
	VideoControl(VIDEO_BOARD_GET_ROWS, 0, &uiRows);
	muiVideoMode = (uint8)uiMode;
	muiColumns = (uint16)uiColumns;
	muiRows = (uint16)uiRows;
	muiColumn = 0;
	muiRow = 0;
	mbCursorShown = false;
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The cursor's cell to the Video Board.
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::VideoCursor(void)
{
	VideoControl(VIDEO_BOARD_SET_CURSOR, (uint32)muiRow * muiColumns + muiColumn, NULL);
}


//////////////////////////////////////////////////////////////////////////
//
// The cursor shown where the next character goes, if it isn't: when a
// process asks for what is typed.  It isn't drawn while text is written,
// which is most of what writing a little at a time would cost.
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::ShowCursor(void)
{
	if (mbVideo && !mbGraphics && !mbCursorShown)
	{
		if (muiColumn >= muiColumns)
		{
			VideoNewLine();
		}
		VideoCursor();
		mbCursorShown = true;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The cursor hidden, before the text moves on without writing over it.
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::HideCursor(void)
{
	if (mbCursorShown)
	{
		VideoControl(VIDEO_BOARD_SET_CURSOR, VIDEO_CURSOR_NONE, NULL);
		mbCursorShown = false;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength characters of kernal memory at the cursor, all on its row.
// The first is written over the cursor's cell, which the Video Board's
// driver then no longer shows as the cursor's.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalConsole::VideoText(const uint8* puiChars, uint32 uiLength)
{
	uint32	uiDone;
	uint16	uiResult;

	mbCursorShown = false;
	uiDone = 0;
	KernalSetKernalCopy(true);
	uiResult = mpcOutput->Write(muiOutputUnit, (uint32)muiRow * muiColumns + muiColumn, (uint32)puiChars, uiLength, &uiDone);
	KernalSetKernalCopy(false);
	muiColumn = (uint16)(muiColumn + uiLength);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The cursor to the start of the next row, the text scrolled up if it was
// on the last.
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::VideoNewLine(void)
{
	HideCursor();
	muiColumn = 0;
	if (muiRow + 1 < muiRows)
	{
		muiRow++;
	}
	else
	{
		VideoControl(VIDEO_BOARD_SCROLL_TEXT, 1, NULL);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes of kernal memory as text on the Video Board: runs of
// printable characters a row at a time, and the control characters.
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::VideoWrite(const uint8* puiBytes, uint32 uiLength)
{
	uint32	uiRun;
	uint32	uiFits;
	uint8	c;
	uint8	uiSpace;

	while (uiLength > 0)
	{
		c = *puiBytes;
		if ((c >= 0x20) && (c != 0x7F))
		{
			if (muiColumn >= muiColumns)
			{
				VideoNewLine();
			}
			uiFits = (uint32)(muiColumns - muiColumn);
			for (uiRun = 1; (uiRun < uiLength) && (uiRun < uiFits) && (puiBytes[uiRun] >= 0x20) && (puiBytes[uiRun] != 0x7F); uiRun++)
			{
			}
			VideoText(puiBytes, uiRun);
			puiBytes += uiRun;
			uiLength -= uiRun;
			continue;
		}

		if (c == '\n')
		{
			VideoNewLine();
		}
		else if (c == '\r')
		{
			HideCursor();
			muiColumn = 0;
		}
		else if (c == '\b')
		{
			HideCursor();
			if (muiColumn > 0)
			{
				muiColumn--;
			}
		}
		else if (c == '\t')
		{
			uiSpace = ' ';
			do
			{
				if (muiColumn >= muiColumns)
				{
					VideoNewLine();
				}
				VideoText(&uiSpace, 1);
			}
			while (muiColumn % 8);
		}
		else if (c == '\f')
		{
			VideoControl(VIDEO_BOARD_CLEAR_TEXT, 0, NULL);
			mbCursorShown = false;
			muiColumn = 0;
			muiRow = 0;
		}
		puiBytes++;
		uiLength--;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes of text in the buffer's second half to pcDriver's unit
// (a UART's), each '\n' sent as "\r\n", from the buffer's start.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalConsole::SendLines(CKernalDriver* pcDriver, uint16 uiUnit, const uint8* puiBytes, uint32 uiLength)
{
	uint32	uiOut;
	uint32	i;

	uiOut = 0;
	for (i = 0; i < uiLength; i++)
	{
		if (puiBytes[i] == '\n')
		{
			mauiBuffer[uiOut++] = '\r';
		}
		mauiBuffer[uiOut++] = puiBytes[i];
	}
	return SendTo(pcDriver, uiUnit, mauiBuffer, uiOut);
}


//////////////////////////////////////////////////////////////////////////
//
// The running process's uiLength bytes at uiUserAddress, as text.  All of
// them are done (dropped) without an output.  The Video Board's text is
// copied to the UART when SetCopyToUART asked for it.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalConsole::Write(uint32 uiUserAddress, uint32 uiLength, uint32* puiDone)
{
	uint8*	puiIn;
	uint32	uiChunk;
	uint16	uiResult;

	Take();
	if (!mpcOutput)
	{
		*puiDone += uiLength;
		return KERNAL_DRIVER_SUCCESS;
	}

	//The process's bytes go in the buffer's second half; for the UART, out with each '\n' sent as "\r\n" from its
	//start.
	puiIn = &mauiBuffer[KERNAL_CONSOLE_BUFFER_SIZE];
	while (uiLength > 0)
	{
		uiChunk = (uiLength < KERNAL_CONSOLE_BUFFER_SIZE / 2) ? uiLength : KERNAL_CONSOLE_BUFFER_SIZE / 2;
		if (!KernalCopyFromUser(puiIn, uiUserAddress, uiChunk))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		if (mbVideo)
		{
			if (!mbGraphics)
			{
				VideoWrite(puiIn, uiChunk);
			}
			if (mpcCopy)
			{
				SendLines(mpcCopy, muiCopyUnit, puiIn, uiChunk);
			}
		}
		else
		{
			uiResult = SendLines(mpcOutput, muiOutputUnit, puiIn, uiChunk);
			if (uiResult != KERNAL_DRIVER_SUCCESS)
			{
				return uiResult;
			}
		}
		*puiDone += uiChunk;
		uiUserAddress += uiChunk;
		uiLength -= uiChunk;
	}
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// What the keyboard has sent, as characters into macTyped (while there is
// room).  Caps Lock's LED follows it: ED and its argument in one write
// (the driver waits for the line to be quiet before each byte); the
// keyboard's answers (FA) are dropped with the keys.
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::ReadKeyboard(void)
{
	uint8	auiCodes[KERNAL_CONSOLE_BUFFER_SIZE];
	uint8	auiCommand[2];
	char	szChars[KERNAL_KEYBOARD_MAX_CHARS + 1];
	uint32	uiRead;
	uint32	uiDone;
	uint32	i;
	uint8	uiChars;
	uint8	j;

	for (;;)
	{
		if (muiTyped + KERNAL_KEYBOARD_MAX_CHARS > KERNAL_CONSOLE_TYPED_SIZE)
		{
			return;
		}
		uiRead = 0;
		KernalSetKernalCopy(true);
		mpcInput->Read(muiInputUnit, 0, (uint32)auiCodes, (KERNAL_CONSOLE_TYPED_SIZE - muiTyped) / KERNAL_KEYBOARD_MAX_CHARS, &uiRead);
		KernalSetKernalCopy(false);
		if (uiRead == 0)
		{
			return;
		}
		for (i = 0; i < uiRead; i++)
		{
			uiChars = mcKeyboard.Decode(auiCodes[i], szChars);
			for (j = 0; j < uiChars; j++)
			{
				macTyped[muiTyped++] = szChars[j];
			}
		}
		if (mcKeyboard.IsCapsLock() != mbCapsLock)
		{
			mbCapsLock = mcKeyboard.IsCapsLock();
			auiCommand[0] = PS2_KEYBOARD_SET_LEDS;
			auiCommand[1] = mbCapsLock ? PS2_KEYBOARD_LED_CAPS : 0;
			uiDone = 0;
			KernalSetKernalCopy(true);
			mpcInput->Write(muiInputUnit, 0, (uint32)auiCommand, 2, &uiDone);
			KernalSetKernalCopy(false);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// What has been typed, up to uiLength bytes, to the running process's
// memory at uiUserAddress, without waiting: *puiDone may be 0.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalConsole::Read(uint32 uiUserAddress, uint32 uiLength, uint32* puiDone)
{
	uint32	uiChunk;
	uint32	uiRead;
	uint16	uiResult;

	Take();
	if (!mpcInput)
	{
		return KERNAL_DRIVER_SUCCESS;
	}
	ShowCursor();

	if (mbKeyboard)
	{
		ReadKeyboard();
		uiChunk = (uiLength < muiTyped) ? uiLength : muiTyped;
		if ((uiChunk > 0) && !KernalCopyToUser(uiUserAddress, (uint8*)macTyped, uiChunk))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		memmove(macTyped, &macTyped[uiChunk], muiTyped - uiChunk);
		muiTyped = (uint16)(muiTyped - uiChunk);
		*puiDone += uiChunk;
		return KERNAL_DRIVER_SUCCESS;
	}

	uiChunk = (uiLength < KERNAL_CONSOLE_BUFFER_SIZE) ? uiLength : KERNAL_CONSOLE_BUFFER_SIZE;
	uiRead = 0;
	KernalSetKernalCopy(true);
	uiResult = mpcInput->Read(muiInputUnit, 0, (uint32)mauiBuffer, uiChunk, &uiRead);
	KernalSetKernalCopy(false);
	if ((uiRead > 0) && !KernalCopyToUser(uiUserAddress, mauiBuffer, uiRead))
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	*puiDone += uiRead;
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// HCP65User.h's KERNAL_CONSOLE_* codes.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalConsole::Control(uint16 uiCode, uint32 uiValue, uint32* puiResult)
{
	Take();
	switch (uiCode)
	{
	case KERNAL_CONSOLE_GET_COLUMNS:
		*puiResult = mbVideo ? muiColumns : (mpcOutput ? KERNAL_CONSOLE_UART_COLUMNS : 0);
		return KERNAL_DRIVER_SUCCESS;

	case KERNAL_CONSOLE_GET_ROWS:
		*puiResult = mbVideo ? muiRows : (mpcOutput ? KERNAL_CONSOLE_UART_ROWS : 0);
		return KERNAL_DRIVER_SUCCESS;

	case KERNAL_CONSOLE_CLEAR:
		if (mbVideo && mbGraphics)
		{
			return KERNAL_DRIVER_SUCCESS;
		}
		if (mbVideo)
		{
			muiColumn = 0;
			muiRow = 0;
			VideoControl(VIDEO_BOARD_CLEAR_TEXT, 0, NULL);
			mbCursorShown = false;
			return KERNAL_DRIVER_SUCCESS;
		}
		//A VT100's: erase the screen, then the cursor to the top left.
		return mpcOutput ? SendText("\x1B[2J\x1B[H") : KERNAL_DRIVER_SUCCESS;

	case KERNAL_CONSOLE_SET_MODE:
		if (!mbVideo || (uiValue >= VIDEO_NUM_TEXT_MODES))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		if (mbGraphics)
		{
			return KERNAL_DRIVER_IN_USE;
		}
		return VideoMode(uiValue);

	case KERNAL_CONSOLE_SET_COLOUR:
		if (uiValue >= VIDEO_TEXT_CURSOR_PALETTE)
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		return (mbVideo && !mbGraphics) ? VideoControl(VIDEO_BOARD_SET_TEXT_COLOUR, uiValue, NULL) : KERNAL_DRIVER_SUCCESS;

	default:
		return KERNAL_DRIVER_NOT_SUPPORTED;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A wait for KERNAL_CONSOLE_WAIT_INPUT, something typed, as far as it
// goes without sleeping: KERNAL_DRIVER_SUCCESS if something has been
// typed, KERNAL_DRIVER_TIMEOUT if there is no input; *pbSleep if the
// caller is to sleep in WaitInput (KernalDeviceCalls.cpp's
// KernalConsoleWait, which lets go of all but the input board's gate
// first).
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalConsole::Wait(uint32 uiValue, bool* pbSleep)
{
	*pbSleep = false;
	if (uiValue != KERNAL_CONSOLE_WAIT_INPUT)
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	Take();
	if (!mpcInput)
	{
		return KERNAL_DRIVER_TIMEOUT;
	}
	ShowCursor();
	if (mbKeyboard)
	{
		ReadKeyboard();
		if (muiTyped > 0)
		{
			return KERNAL_DRIVER_SUCCESS;
		}
	}
	*pbSleep = true;
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Sleeps up to uiTicks for something typed (Wait's *pbSleep), with the
// input board's gate (InputGate) and no other.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalConsole::WaitInput(uint16 uiTicks)
{
	return mpcInput->Wait(muiInputUnit, mbKeyboard ? 1 : (UART_WAIT_RX | 1), uiTicks);
}


//////////////////////////////////////////////////////////////////////////
//
// Takes the console's gate, then its boards' (taking the boards first if
// it hasn't yet): what a process's console call holds (KernalScheduler.h).
// The gates to let go of with Leave.
//
//////////////////////////////////////////////////////////////////////////
uint32 CKernalConsole::Enter(void)
{
	uint32	uiGates;

	KernalTakeGates(KERNAL_GATE(KERNAL_GATE_CONSOLE));
	Take();
	uiGates = 0;
	if (mpcOutput)
	{
		uiGates |= KERNAL_GATE(mpcOutput->GetSlot());
	}
	if (mpcCopy)
	{
		uiGates |= KERNAL_GATE(mpcCopy->GetSlot());
	}
	uiGates |= InputGate();
	KernalTakeGates(uiGates);
	return uiGates | KERNAL_GATE(KERNAL_GATE_CONSOLE);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CKernalConsole::Leave(uint32 uiGates)
{
	KernalLeaveGates(uiGates);
}


//////////////////////////////////////////////////////////////////////////
//
// The input board's gate, 0 without one.
//
//////////////////////////////////////////////////////////////////////////
uint32 CKernalConsole::InputGate(void)
{
	return mpcInput ? KERNAL_GATE(mpcInput->GetSlot()) : 0;
}
