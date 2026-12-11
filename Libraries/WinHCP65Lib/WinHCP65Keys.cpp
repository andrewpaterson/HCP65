#include <string.h>
#include "WinHCP65Keys.h"


struct SWinHCP65Key
{
	uint8	uiScanCode;		//Set 2's.
	uint8	uiMakeCode;		//Set 1's, raw input's.
	uint8	uiVKey;
};


//The keys of WinInputLib's 'Standard 104 Button Keyboard', as X11Lib's X11Input.cpp has them (the virtual keys are
//what raw input gives: the numpad's as if Num Lock were off), by their set 2 codes.
static const SWinHCP65Key	gasWinHCP65Keys[] =
{
	{ 0x01, 0x43, 120 },	//KEY_F9
	{ 0x03, 0x3F, 116 },	//KEY_F5
	{ 0x04, 0x3D, 114 },	//KEY_F3
	{ 0x05, 0x3B, 112 },	//KEY_F1
	{ 0x06, 0x3C, 113 },	//KEY_F2
	{ 0x07, 0x58, 123 },	//KEY_F12
	{ 0x09, 0x44, 121 },	//KEY_F10
	{ 0x0A, 0x42, 119 },	//KEY_F8
	{ 0x0B, 0x40, 117 },	//KEY_F6
	{ 0x0C, 0x3E, 115 },	//KEY_F4
	{ 0x0D, 0x0F,   9 },	//KEY_TAB
	{ 0x0E, 0x29, 192 },	//KEY_GRAVE
	{ 0x11, 0x38,  18 },	//KEY_LEFTALT
	{ 0x12, 0x2A,  16 },	//KEY_LEFTSHIFT
	{ 0x14, 0x1D,  17 },	//KEY_LEFTCTRL
	{ 0x15, 0x10,  81 },	//KEY_Q
	{ 0x16, 0x02,  49 },	//KEY_1
	{ 0x1A, 0x2C,  90 },	//KEY_Z
	{ 0x1B, 0x1F,  83 },	//KEY_S
	{ 0x1C, 0x1E,  65 },	//KEY_A
	{ 0x1D, 0x11,  87 },	//KEY_W
	{ 0x1E, 0x03,  50 },	//KEY_2
	{ 0x21, 0x2E,  67 },	//KEY_C
	{ 0x22, 0x2D,  88 },	//KEY_X
	{ 0x23, 0x20,  68 },	//KEY_D
	{ 0x24, 0x12,  69 },	//KEY_E
	{ 0x25, 0x05,  52 },	//KEY_4
	{ 0x26, 0x04,  51 },	//KEY_3
	{ 0x29, 0x39,  32 },	//KEY_SPACE
	{ 0x2A, 0x2F,  86 },	//KEY_V
	{ 0x2B, 0x21,  70 },	//KEY_F
	{ 0x2C, 0x14,  84 },	//KEY_T
	{ 0x2D, 0x13,  82 },	//KEY_R
	{ 0x2E, 0x06,  53 },	//KEY_5
	{ 0x31, 0x31,  78 },	//KEY_N
	{ 0x32, 0x30,  66 },	//KEY_B
	{ 0x33, 0x23,  72 },	//KEY_H
	{ 0x34, 0x22,  71 },	//KEY_G
	{ 0x35, 0x15,  89 },	//KEY_Y
	{ 0x36, 0x07,  54 },	//KEY_6
	{ 0x3A, 0x32,  77 },	//KEY_M
	{ 0x3B, 0x24,  74 },	//KEY_J
	{ 0x3C, 0x16,  85 },	//KEY_U
	{ 0x3D, 0x08,  55 },	//KEY_7
	{ 0x3E, 0x09,  56 },	//KEY_8
	{ 0x41, 0x33, 188 },	//KEY_COMMA
	{ 0x42, 0x25,  75 },	//KEY_K
	{ 0x43, 0x17,  73 },	//KEY_I
	{ 0x44, 0x18,  79 },	//KEY_O
	{ 0x45, 0x0B,  48 },	//KEY_0
	{ 0x46, 0x0A,  57 },	//KEY_9
	{ 0x49, 0x34, 190 },	//KEY_DOT
	{ 0x4A, 0x35, 191 },	//KEY_SLASH
	{ 0x4B, 0x26,  76 },	//KEY_L
	{ 0x4C, 0x27, 186 },	//KEY_SEMICOLON
	{ 0x4D, 0x19,  80 },	//KEY_P
	{ 0x4E, 0x0C, 189 },	//KEY_MINUS
	{ 0x52, 0x28, 222 },	//KEY_APOSTROPHE
	{ 0x54, 0x1A, 219 },	//KEY_LEFTBRACE
	{ 0x55, 0x0D, 187 },	//KEY_EQUAL
	{ 0x58, 0x3A,  20 },	//KEY_CAPSLOCK
	{ 0x59, 0x36,  16 },	//KEY_RIGHTSHIFT
	{ 0x5A, 0x1C,  13 },	//KEY_ENTER
	{ 0x5B, 0x1B, 221 },	//KEY_RIGHTBRACE
	{ 0x5D, 0x2B, 220 },	//KEY_BACKSLASH
	{ 0x61, 0x56, 226 },	//KEY_102ND
	{ 0x66, 0x0E,   8 },	//KEY_BACKSPACE
	{ 0x69, 0x4F,  35 },	//KEY_KP1
	{ 0x6B, 0x4B,  37 },	//KEY_KP4
	{ 0x6C, 0x47,  36 },	//KEY_KP7
	{ 0x70, 0x52,  45 },	//KEY_KP0
	{ 0x71, 0x53,  46 },	//KEY_KPDOT
	{ 0x72, 0x50,  40 },	//KEY_KP2
	{ 0x73, 0x4C,  12 },	//KEY_KP5
	{ 0x74, 0x4D,  39 },	//KEY_KP6
	{ 0x75, 0x48,  38 },	//KEY_KP8
	{ 0x76, 0x01,  27 },	//KEY_ESC
	{ 0x77, 0x45, 144 },	//KEY_NUMLOCK
	{ 0x78, 0x57, 122 },	//KEY_F11
	{ 0x79, 0x4E, 107 },	//KEY_KPPLUS
	{ 0x7A, 0x51,  34 },	//KEY_KP3
	{ 0x7B, 0x4A, 109 },	//KEY_KPMINUS
	{ 0x7C, 0x37, 106 },	//KEY_KPASTERISK
	{ 0x7D, 0x49,  33 },	//KEY_KP9
	{ 0x7E, 0x46, 145 },	//KEY_SCROLLLOCK
	{ 0x83, 0x41, 118 },	//KEY_F7
};


//The keys sent after E0.
static const SWinHCP65Key	gasWinHCP65ExtendedKeys[] =
{
	{ 0x11, 0x38,  18 },	//KEY_RIGHTALT
	{ 0x14, 0x1D,  17 },	//KEY_RIGHTCTRL
	{ 0x1F, 0x5B,  91 },	//KEY_LEFTMETA
	{ 0x27, 0x5C,  92 },	//KEY_RIGHTMETA
	{ 0x2F, 0x5D,  93 },	//KEY_COMPOSE
	{ 0x4A, 0x35, 111 },	//KEY_KPSLASH
	{ 0x5A, 0x1C,  13 },	//KEY_KPENTER
	{ 0x69, 0x4F,  35 },	//KEY_END
	{ 0x6B, 0x4B,  37 },	//KEY_LEFT
	{ 0x6C, 0x47,  36 },	//KEY_HOME
	{ 0x70, 0x52,  45 },	//KEY_INSERT
	{ 0x71, 0x53,  46 },	//KEY_DELETE
	{ 0x72, 0x50,  40 },	//KEY_DOWN
	{ 0x74, 0x4D,  39 },	//KEY_RIGHT
	{ 0x75, 0x48,  38 },	//KEY_UP
	{ 0x7A, 0x51,  34 },	//KEY_PAGEDOWN
	{ 0x7C, 0x37, 255 },	//KEY_SYSRQ
	{ 0x7D, 0x49,  33 },	//KEY_PAGEUP
};


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Keys::Init(void)
{
	mbExtended = false;
	mbBreak = false;
	muiPause = 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static const SWinHCP65Key* WinHCP65FindKey(const SWinHCP65Key* pasKeys, size uiNumKeys, uint8 uiScanCode)
{
	size	i;

	for (i = 0; i < uiNumKeys; i++)
	{
		if (pasKeys[i].uiScanCode == uiScanCode)
		{
			return &pasKeys[i];
		}
	}
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Keys::Byte(uint8 uiByte, SWinHCP65RawKey* psKey)
{
	const SWinHCP65Key*	psFound;
	bool				bExtended;
	bool				bBreak;

	//Pause is one sequence, and only ever pressed.
	if (muiPause > 0)
	{
		muiPause--;
		if (muiPause > 0)
		{
			return false;
		}
		memset(psKey, 0, sizeof(SWinHCP65RawKey));
		psKey->usMakeCode = WIN_HCP65_PAUSE_MAKE;
		psKey->usFlags = WIN_HCP65_KEY_E1;
		psKey->usVKey = WIN_HCP65_PAUSE_VKEY;
		return true;
	}
	if (uiByte == WIN_HCP65_SCAN_PAUSE)
	{
		muiPause = WIN_HCP65_PAUSE_BYTES - 1;
		mbExtended = false;
		mbBreak = false;
		return false;
	}
	if (uiByte == WIN_HCP65_SCAN_EXTENDED)
	{
		mbExtended = true;
		return false;
	}
	if (uiByte == WIN_HCP65_SCAN_BREAK)
	{
		mbBreak = true;
		return false;
	}

	bExtended = mbExtended;
	bBreak = mbBreak;
	mbExtended = false;
	mbBreak = false;
	if (bExtended)
	{
		if ((uiByte == WIN_HCP65_SCAN_FAKE_SHIFT) || (uiByte == WIN_HCP65_SCAN_FAKE_SHIFT_2))
		{
			return false;
		}
		psFound = WinHCP65FindKey(gasWinHCP65ExtendedKeys, sizeof(gasWinHCP65ExtendedKeys) / sizeof(SWinHCP65Key), uiByte);
	}
	else
	{
		psFound = WinHCP65FindKey(gasWinHCP65Keys, sizeof(gasWinHCP65Keys) / sizeof(SWinHCP65Key), uiByte);
	}
	if (psFound == NULL)
	{
		return false;
	}

	memset(psKey, 0, sizeof(SWinHCP65RawKey));
	psKey->usMakeCode = psFound->uiMakeCode;
	psKey->usFlags = (uint16)((bExtended ? WIN_HCP65_KEY_E0 : 0) | (bBreak ? WIN_HCP65_KEY_BREAK : 0));
	psKey->usVKey = psFound->uiVKey;
	return true;
}

