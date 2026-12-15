#ifndef __WINDOW_TEST_H__
#define __WINDOW_TEST_H__
#include "UserLib/HCP65VideoBoard.h"
#include "WindowLib/ThemeColour.h"


//What wintest.exe and its kernal test (TestHCP65Lib's TestHCP65KernalWindow.cpp) both know: its arguments, its exit
//codes, the stages it puts as it starts, its view and the files it reads (WindowTest.cpp's comment at its top).


#define WINDOW_TEST_STOP_X			250
#define WINDOW_TEST_NO_MOUSE		3
#define WINDOW_TEST_NO_KEYBOARD		4
#define WINDOW_TEST_NOT_SHOWN		5
#define WINDOW_TEST_NO_CLOCK		6
#define WINDOW_TEST_NO_FONT			7
#define WINDOW_TEST_NO_INPUT		8
#define WINDOW_TEST_NOT_TYPED		9
#define WINDOW_TEST_NO_THEME		10
#define WINDOW_TEST_NO_VIEW			11
#define WINDOW_TEST_NOT_HELD		13			//The console hadn't the keyboard,
#define WINDOW_TEST_NOT_LENT		14			//didn't lend it,
#define WINDOW_TEST_NOT_BACK		15			//or didn't take it back.
#define WINDOW_TEST_LEND			0x4C45		//TestHCP65KernalWindow's argument for the console's keyboard.
#define WINDOW_TEST_NO_SCREEN		16			//The program couldn't take the screen,
#define WINDOW_TEST_NOT_UART		17			//the console's input didn't fall back to the UART Board,
#define WINDOW_TEST_UART_HELD		18			//or kept the UART's port once it had the keyboard again.
#define WINDOW_TEST_GUARD			0x4755		//TestHCP65KernalWindow's argument for the console's keyboard taken again.
#define WINDOW_TEST_NOT_CHANGED		12
#define WINDOW_TEST_VIEW			0x5657		//TestHCP65KernalWindow's argument for the view.
#define WINDOW_TEST_VIEW_WIDTH		128
#define WINDOW_TEST_VIEW_HEIGHT		96
#define WINDOW_TEST_FRAME_FIRST		VIDEO_WINDOW_COLOUR(TC_Accent)		//The window palette's entries for the theme's accent
#define WINDOW_TEST_FRAME_SECOND	VIDEO_WINDOW_COLOUR(TC_Warning)	//and its warning colour.
#define WINDOW_TEST_CHANGE_X		200
#define WINDOW_TEST_PART_X			225			//The frame is all the first colour again, but only this part of it is shown.
#define WINDOW_TEST_PART_LEFT		16
#define WINDOW_TEST_PART_TOP		32
#define WINDOW_TEST_PART_RIGHT		80
#define WINDOW_TEST_PART_BOTTOM		64
#define WINDOW_TEST_TEXT			0x5458		//TestHCP65KernalWindow's argument for the label and the text field.
#define WINDOW_TEST_FILES			0x4649		//TestHCP65KernalWindow's argument for the files hard to read.
#define WINDOW_TEST_MANY_FONT		"\\Input\\Many.font65"		//TestWinHCP65WriteManyGlyphsFont's,
#define WINDOW_TEST_MANY_GLYPHS		2200							//of TEST_WIN_HCP65_MANY_GLYPHS glyphs.
#define WINDOW_TEST_LONG_THEME		"\\Input\\Long.theme"			//The Jewel dark theme's file and WINDOW_TEST_LONG_BYTES more.
#define WINDOW_TEST_LONG_BYTES		70000
#define WINDOW_TEST_MANY_WRONG		19			//The many glyphs' font wasn't read whole,
#define WINDOW_TEST_LONG_READ		20			//or the long theme was read.
#define WINDOW_TEST_FONT			"\\Input\\Inter14.font65"		//TestWindowLib's Inter 14, written by the test for the card.
#define WINDOW_TEST_THEME			"\\Input\\JewelDark.theme"		//The Jewel dark theme's images, made by the test for the card.
#define WINDOW_TEST_FIELD			"abc"
#define WINDOW_TEST_TYPED			"abca"
#define WINDOW_TEST_STAGE_FONT		1			//KernalPutValue as each part of the start begins, for the test to time.
#define WINDOW_TEST_STAGE_THEME		2
#define WINDOW_TEST_STAGE_COMPONENTS	3
#define WINDOW_TEST_STAGE_INPUT		4
#define WINDOW_TEST_STAGE_DEVICES	5
#define WINDOW_TEST_STAGE_SHOW		6
#define WINDOW_TEST_STAGES			(WINDOW_TEST_STAGE_SHOW + 1)


#endif // __WINDOW_TEST_H__

