#ifndef __WIN_HCP65_KEYS_H__
#define __WIN_HCP65_KEYS_H__
#include "BaseLib/PrimitiveTypes.h"


//Windows raw input's keyboard flags (WinInputLib's 'WinRAW Keyboard' format).
#define WIN_HCP65_KEY_BREAK			0x0001
#define WIN_HCP65_KEY_E0			0x0002
#define WIN_HCP65_KEY_E1			0x0004

//What a PS/2 keyboard sends (scan code set 2).
#define WIN_HCP65_SCAN_EXTENDED		0xE0
#define WIN_HCP65_SCAN_PAUSE		0xE1
#define WIN_HCP65_SCAN_BREAK		0xF0
#define WIN_HCP65_SCAN_FAKE_SHIFT	0x12	//After E0: sent around Print Screen and some arrows, not a key.
#define WIN_HCP65_SCAN_FAKE_SHIFT_2	0x59
#define WIN_HCP65_PAUSE_BYTES		8		//E1 14 77 E1 F0 14 F0 77: Pause, which has no break.
#define WIN_HCP65_PAUSE_MAKE		0x1D
#define WIN_HCP65_PAUSE_VKEY		19


//A key as Windows raw input gives it (SRawKeyboardEvent in WinInputLib, SX11RawKeyboardEvent in X11Lib): its PC (set
//1) make code, WIN_HCP65_KEY_* and Windows' virtual key.
struct SWinHCP65RawKey
{
	uint16		usMakeCode;
	uint16		usFlags;
	uint16		usReserved;
	uint16		usVKey;
	uint32		uiMessage;
	uint32		uiExtraInformation;
};


//Design page: Docs/hcp65/design/windows.md
//A PS/2 keyboard's bytes (scan code set 2) as Windows raw input's keys, so WinInputLib's standard keyboard's
//description and WindowLib's key map work on the HCP65 as they do on Windows and X11.  Byte gives each byte the
//keyboard sent, in order, and is true when it ends a key, which is then in *psKey.  What isn't a key's (an answer to
//a command, an unknown code) is dropped.
class CWinHCP65Keys
{
protected:
	bool	mbExtended;		//E0 came.
	bool	mbBreak;		//F0 came.
	uint8	muiPause;		//Bytes of Pause's eight still to come, 0 outside it.

public:
	void	Init(void);
	bool	Byte(uint8 uiByte, SWinHCP65RawKey* psKey);
};


#endif // __WIN_HCP65_KEYS_H__

