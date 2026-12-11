#include <string.h>
#include "WinHCP65Lib/WinHCP65Colours.h"
#include "WinHCP65Lib/WinHCP65Keys.h"
#include "TestLib/Assert.h"


//A direct colour pixel (HCP65User.h's KERNAL_SCREEN_RGB).
#define TEST_WIN_HCP65_DIRECT(red, green, blue)	(((((blue) * 28) >> 8) + 4) << 10 | (((green) >> 3) << 5) | ((red) >> 3))


//////////////////////////////////////////////////////////////////////////
//
// A theme's colours are the window palette's entries, 1 on, in the order
// they are added; the second of two the same is the first's entry.  Any
// other colour is a direct colour pixel: red's top five bits, then
// green's, then one of 28 blues, 4 on, so that its palette number is 16
// or more.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65Colours(void)
{
	CWinHCP65Colours	cColours;
	uint8				auiSource[5 * 4];
	uint8				auiIndices[5];
	uint8				auiNumbers[5];
	int					i;

	cColours.Init();
	AssertSize(0, cColours.NumWindowColours());
	AssertInt(0x1000, cColours.Pixel(0, 0, 0));

	AssertTrue(cColours.AddWindowColour(0x2B, 0x2D, 0x31));
	AssertTrue(cColours.AddWindowColour(0xFF, 0xFF, 0xFF));
	AssertTrue(cColours.AddWindowColour(0x2B, 0x2D, 0x31));
	AssertTrue(cColours.AddWindowColour(0x35, 0x74, 0xF0));
	AssertSize(4, cColours.NumWindowColours());
	AssertInt(0x0001, cColours.Pixel(0x2B, 0x2D, 0x31));
	AssertInt(0x0002, cColours.Pixel(0xFF, 0xFF, 0xFF));
	AssertInt(0x0004, cColours.Pixel(0x35, 0x74, 0xF0));

	//One off a theme's colour isn't it.
	AssertInt(TEST_WIN_HCP65_DIRECT(0x2B, 0x2D, 0x30), cColours.Pixel(0x2B, 0x2D, 0x30));
	AssertInt((9 << 10) | (5 << 5) | 5, cColours.Pixel(0x2B, 0x2D, 0x30));
	AssertInt(0x121F, cColours.Pixel(255, 128, 0));
	AssertInt((31 << 10) | (31 << 5) | 31, cColours.Pixel(255, 255, 254));
	AssertInt(31 << 10, cColours.Pixel(7, 7, 255));
	AssertInt(7 << 10, cColours.Pixel(0, 0, 32));

	//A row of pixels, four bytes each with red third, green second and blue first, into the screen's two planes.
	memset(auiSource, 0xEE, sizeof(auiSource));
	auiSource[0] = 0x31;	auiSource[1] = 0x2D;	auiSource[2] = 0x2B;
	auiSource[4] = 0x31;	auiSource[5] = 0x2D;	auiSource[6] = 0x2B;
	auiSource[8] = 0x00;	auiSource[9] = 0x80;	auiSource[10] = 0xFF;
	auiSource[12] = 0xF0;	auiSource[13] = 0x74;	auiSource[14] = 0x35;
	auiSource[16] = 0x00;	auiSource[17] = 0x80;	auiSource[18] = 0xFF;
	memset(auiIndices, 0xEE, sizeof(auiIndices));
	memset(auiNumbers, 0xEE, sizeof(auiNumbers));
	cColours.Convert(auiSource, 4, 2, 1, 0, auiIndices, auiNumbers, 5);
	AssertInt(1, auiIndices[0]);	AssertInt(0, auiNumbers[0]);
	AssertInt(1, auiIndices[1]);	AssertInt(0, auiNumbers[1]);
	AssertInt(0x1F, auiIndices[2]);	AssertInt(0x12, auiNumbers[2]);
	AssertInt(4, auiIndices[3]);	AssertInt(0, auiNumbers[3]);
	AssertInt(0x1F, auiIndices[4]);	AssertInt(0x12, auiNumbers[4]);

	//No more than the palette's 63.
	for (i = 4; i < WIN_HCP65_WINDOW_COLOURS; i++)
	{
		AssertTrue(cColours.AddWindowColour((uint8)i, (uint8)(i * 3), 9));
	}
	AssertFalse(cColours.AddWindowColour(1, 2, 3));
	AssertSize(WIN_HCP65_WINDOW_COLOURS, cColours.NumWindowColours());
	AssertInt(WIN_HCP65_WINDOW_COLOURS, cColours.Pixel(62, 186, 9));
	AssertInt(0x0001, cColours.Pixel(0x2B, 0x2D, 0x31));
	cColours.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The bytes a key sends and the key they end.
//
//////////////////////////////////////////////////////////////////////////
static void AssertWinHCP65Key(CWinHCP65Keys* pcKeys, const uint8* puiBytes, size uiNumBytes, uint16 uiMakeCode, uint16 uiFlags, uint16 uiVKey)
{
	SWinHCP65RawKey	sKey;
	size			i;

	memset(&sKey, 0xEE, sizeof(sKey));
	for (i = 0; i + 1 < uiNumBytes; i++)
	{
		AssertFalse(pcKeys->Byte(puiBytes[i], &sKey));
	}
	AssertTrue(pcKeys->Byte(puiBytes[uiNumBytes - 1], &sKey));
	AssertInt(uiMakeCode, sKey.usMakeCode);
	AssertInt(uiFlags, sKey.usFlags);
	AssertInt(uiVKey, sKey.usVKey);
	AssertInt(0, sKey.usReserved);
	AssertInt(0, (int)sKey.uiMessage);
	AssertInt(0, (int)sKey.uiExtraInformation);
}


//////////////////////////////////////////////////////////////////////////
//
// A PS/2 keyboard's bytes (scan code set 2) as Windows raw input's keys:
// a key pressed and let go, an extended key (E0), the shifts a keyboard
// fakes around some of those, which are no key's, Pause's eight bytes,
// and what isn't a key's at all.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65Keys(void)
{
	static const uint8	auiA[] = { 0x1C };
	static const uint8	auiAUp[] = { 0xF0, 0x1C };
	static const uint8	auiEnter[] = { 0x5A };
	static const uint8	auiPadEnter[] = { 0xE0, 0x5A };
	static const uint8	auiPad8[] = { 0x75 };
	static const uint8	auiUp[] = { 0xE0, 0x75 };
	static const uint8	auiUpUp[] = { 0xE0, 0xF0, 0x75 };
	static const uint8	auiUpFaked[] = { 0xE0, 0x12, 0xE0, 0x75 };
	static const uint8	auiUpUpFaked[] = { 0xE0, 0xF0, 0x75, 0xE0, 0xF0, 0x12 };
	static const uint8	auiPause[] = { 0xE1, 0x14, 0x77, 0xE1, 0xF0, 0x14, 0xF0, 0x77 };
	static const uint8	auiShift[] = { 0x12 };
	static const uint8	auiEscape[] = { 0x76 };
	CWinHCP65Keys		cKeys;
	SWinHCP65RawKey		sKey;

	cKeys.Init();
	AssertWinHCP65Key(&cKeys, auiA, sizeof(auiA), 0x1E, 0, 'A');
	AssertWinHCP65Key(&cKeys, auiAUp, sizeof(auiAUp), 0x1E, WIN_HCP65_KEY_BREAK, 'A');
	AssertWinHCP65Key(&cKeys, auiEnter, sizeof(auiEnter), 0x1C, 0, 13);
	AssertWinHCP65Key(&cKeys, auiPadEnter, sizeof(auiPadEnter), 0x1C, WIN_HCP65_KEY_E0, 13);
	AssertWinHCP65Key(&cKeys, auiPad8, sizeof(auiPad8), 0x48, 0, 38);
	AssertWinHCP65Key(&cKeys, auiUp, sizeof(auiUp), 0x48, WIN_HCP65_KEY_E0, 38);
	AssertWinHCP65Key(&cKeys, auiUpUp, sizeof(auiUpUp), 0x48, WIN_HCP65_KEY_E0 | WIN_HCP65_KEY_BREAK, 38);
	AssertWinHCP65Key(&cKeys, auiShift, sizeof(auiShift), 0x2A, 0, 16);
	AssertWinHCP65Key(&cKeys, auiEscape, sizeof(auiEscape), 0x01, 0, 27);

	//The faked shift before an arrow is dropped, and the one after its release leaves nothing behind.
	AssertWinHCP65Key(&cKeys, auiUpFaked, sizeof(auiUpFaked), 0x48, WIN_HCP65_KEY_E0, 38);
	AssertWinHCP65Key(&cKeys, auiUpUpFaked, 3, 0x48, WIN_HCP65_KEY_E0 | WIN_HCP65_KEY_BREAK, 38);
	AssertFalse(cKeys.Byte(auiUpUpFaked[3], &sKey));
	AssertFalse(cKeys.Byte(auiUpUpFaked[4], &sKey));
	AssertFalse(cKeys.Byte(auiUpUpFaked[5], &sKey));
	AssertWinHCP65Key(&cKeys, auiA, sizeof(auiA), 0x1E, 0, 'A');

	//Pause, which is never let go, then a key as before.
	AssertWinHCP65Key(&cKeys, auiPause, sizeof(auiPause), WIN_HCP65_PAUSE_MAKE, WIN_HCP65_KEY_E1, WIN_HCP65_PAUSE_VKEY);
	AssertWinHCP65Key(&cKeys, auiAUp, sizeof(auiAUp), 0x1E, WIN_HCP65_KEY_BREAK, 'A');

	//An answer to a command (FA) and a code no key has are dropped, with the E0 or F0 before them.
	AssertFalse(cKeys.Byte(0xFA, &sKey));
	AssertFalse(cKeys.Byte(0xF0, &sKey));
	AssertFalse(cKeys.Byte(0x02, &sKey));
	AssertWinHCP65Key(&cKeys, auiA, sizeof(auiA), 0x1E, 0, 'A');
	AssertFalse(cKeys.Byte(0xE0, &sKey));
	AssertFalse(cKeys.Byte(0x02, &sKey));
	AssertWinHCP65Key(&cKeys, auiPad8, sizeof(auiPad8), 0x48, 0, 38);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65(void)
{
	BeginTests();

	TestWinHCP65Colours();
	TestWinHCP65Keys();

	TestStatistics();
}

