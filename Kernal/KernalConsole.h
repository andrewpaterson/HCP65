#ifndef __KERNAL_CONSOLE_H__
#define __KERNAL_CONSOLE_H__
#include "BaseLib/PrimitiveTypes.h"
#include "KernalDriver.h"
#include "KernalKeyboard.h"


#define KERNAL_CONSOLE_OWNER			1		//The process ID the console opens its boards' units as: no process has it.
#define KERNAL_CONSOLE_BUFFER_SIZE		64		//Bytes the console moves at a time.
#define KERNAL_CONSOLE_UART_COLUMNS		80		//What a terminal on the UART is taken to be.
#define KERNAL_CONSOLE_UART_ROWS		24
#define KERNAL_CONSOLE_FONT_FILE		"\\OS\\Fonts\\CONSOLE.SFT"	//256 8x16 glyphs, Latin-1, as SFT images (HCP65/Fonts).
#define KERNAL_CONSOLE_FONT_CHUNK		512		//Bytes of it given to the Video Board's driver at a time.
#define KERNAL_CONSOLE_TYPED_SIZE		32		//Characters typed and not yet read.
#define KERNAL_CONSOLE_POLL_TICKS		4		//A satellite's program waiting on the console asks MPU0 this often (C12).


//The console: what every process's standard handles reach (KERNAL_STANDARD_INPUT and KERNAL_STANDARD_OUTPUT in
//HCP65User.h), through the device calls.  Its output is the Video Board's text (in 640x480, 80 by 30, with the font
//KERNAL_CONSOLE_FONT_FILE) or else the UART Board's TTL port; its input the PS2 Board's keyboard in port 1, or else
//that port.  It takes the boards' units when a process first uses it (so a program that opens one itself can, if it
//does so first) and keeps them, as KERNAL_CONSOLE_OWNER.  Without a board for one it is quiet: what is written is
//dropped, and nothing is read.  While a process has the picture (the screen's calls: KernalScreen.h) what is written
//isn't drawn either; when the picture is given back the text starts again, blank.
//
//Output is text.  '\n' starts the next line (a terminal on the UART is sent "\r\n"), '\r' goes back to the line's
//start, '\b' back a character, '\t' on to the next multiple of 8 and '\f' clears the screen.  On the Video Board a
//line that reaches the right edge goes on on the next, and the text scrolls up from the bottom; the cursor blinks where
//the next character goes while a process reads or waits for what is typed (it isn't drawn while text is written).
//Input is bytes as they come: the UART's as a terminal sends them (Enter is '\r'), the keyboard's as the characters a
//terminal would send (CKernalKeyboard).  Nothing is echoed: a program that wants what is typed shown writes it.
//
//SetCopyToUART (STARTUP.TXT's "console uart" line, Kernal.cpp; off by default) sends what is written to the Video
//Board's text to the UART Board's TTL port as well, as a terminal there is sent it, so what ran the HCP65 can read a
//program's output (the emulator prints what that port sends: HCP65-IDE's TestBaseLibOnHCP65Plan.txt T3).  Off by
//default because the text would then wait on the UART.  With no Video Board the output is the UART's already.  Finish
//sends what is queued for the UART before the kernal stops taking interrupts (the start up program has ended).
class CKernalConsole
{
protected:
	CKernalDriver*	mpcOutput;			//NULL until taken.
	uint16			muiOutputUnit;
	bool			mbVideo;			//The output is the Video Board's text.
	CKernalDriver*	mpcInput;
	uint16			muiInputUnit;
	bool			mbKeyboard;			//The input is the PS2 Board's keyboard.
	bool			mbKeyboardBusy;		//A process had the keyboard when the console last asked for it: Take asks again.
	bool			mbCopyToUART;		//SetCopyToUART: the Video Board's text goes to mpcCopy too.
	CKernalDriver*	mpcCopy;			//The UART Board, once taken for the copy.
	uint16			muiCopyUnit;
	uint16			muiColumn;			//The Video Board's cursor.
	uint16			muiRow;
	uint16			muiColumns;
	uint16			muiRows;
	CKernalKeyboard	mcKeyboard;
	bool			mbCapsLock;			//What the keyboard's LED shows.
	bool			mbGraphics;			//A process has the picture (KernalScreen.h): the text isn't drawn.
	uint8			muiVideoMode;		//The text's VIDEO_MODE_*.
	bool			mbCursorShown;		//The Video Board shows the cursor, where the next character goes.
	char			macTyped[KERNAL_CONSOLE_TYPED_SIZE];
	uint16			muiTyped;
	uint8			mauiBuffer[KERNAL_CONSOLE_BUFFER_SIZE * 2];

public:
	void	Init(void);

	uint16	Read(uint32 uiUserAddress, uint32 uiLength, uint32* puiDone);
	uint16	Write(uint32 uiUserAddress, uint32 uiLength, uint32* puiDone);
	uint16	Control(uint16 uiCode, uint32 uiValue, uint32* puiResult);
	uint16	Wait(uint32 uiValue, bool* pbSleep);

	bool	IsVideo(void);
	uint32	Enter(void);
	void	Leave(uint32 uiGates);
	uint32	InputGate(void);
	uint16	WaitInput(uint16 uiTicks);
	void	SetGraphics(bool bGraphics);
	void	SetCopyToUART(bool bCopy);
	void	Finish(void);

protected:
	void	Take(void);
	bool	TakeVideo(void);
	bool	TakeKeyboard(void);
	void	RetakeKeyboard(void);
	void	TakeCopy(void);
	uint16	Send(const uint8* puiBytes, uint32 uiLength);
	uint16	SendTo(CKernalDriver* pcDriver, uint16 uiUnit, const uint8* puiBytes, uint32 uiLength);
	uint16	SendLines(CKernalDriver* pcDriver, uint16 uiUnit, const uint8* puiBytes, uint32 uiLength);
	uint16	SendText(const char* szText);
	uint16	VideoControl(uint16 uiCode, uint32 uiValue, uint32* puiResult);
	uint16	VideoText(const uint8* puiChars, uint32 uiLength);
	void	VideoNewLine(void);
	void	VideoWrite(const uint8* puiBytes, uint32 uiLength);
	void	VideoCursor(void);
	void	ShowCursor(void);
	void	HideCursor(void);
	uint16	VideoMode(uint32 uiMode);
	void	ReadKeyboard(void);
};


extern CKernalConsole	gcKernalConsole;


#endif // __KERNAL_CONSOLE_H__
