#ifndef __HCP65_VIDEO_BOARD_H__
#define __HCP65_VIDEO_BOARD_H__


//The HCP65 Video Board (HCP65Lib/HCP65Video.h has the board) through its driver, \OS\Drivers\VIDEO.DRV: open it with
//KernalDeviceOpen(VIDEO_BOARD_MANUFACTURER, VIDEO_BOARD_NAME, index, unit, &handle) (HCP65User.h).  One program has the
//whole board while it has any unit open.
//
//The board has two frames: one is shown while the other is drawn.  Each pixel is a byte, an index into one of 128
//palettes of 256 colours; each pixel also has a palette number.  A mode (VIDEO_BOARD_SET_MODE) sets the timing, a
//row of pixels Width bytes long, one after another from 0, and turns the output on.  Nothing is shown until a mode is
//set.
//
//The units are the board's memories, read and written with KernalDeviceRead and KernalDeviceWrite at an offset:
//  VIDEO_BOARD_PIXELS: the frame being drawn, the pixel at (x, y) at y x Width + x.  While a palette number is set
//    (VIDEO_BOARD_SET_PALETTE, the default 0) writing a pixel also sets its palette number.
//  VIDEO_BOARD_PALETTE_NUMBERS: the frame being drawn's palette numbers, at the same offsets (D0-D6 are used).
//  VIDEO_BOARD_PALETTES: the colours: Red, then Green from VIDEO_BOARD_GREEN, then Blue from VIDEO_BOARD_BLUE, each
//    palette p's colour i at 256p + i.
//  VIDEO_BOARD_ROWS: the row table, each row's start address in its frame as 4 bytes (low, high, bank, unused).  A
//    mode sets it to one row after another; change it for scrolling, or rows shown twice.
//    Read or write it only in vertical blank (VIDEO_WAIT_VBLANK): the board reads it at the end of every line, and an
//    access at that moment starts the next line in the wrong place.  The palettes too: while either is read or written
//    the pixels being shown have the wrong colours.
//An offset or length past the end of a unit is KERNAL_DEVICE_BAD_ARGUMENT.
//
//VIDEO_BOARD_FLIP shows the frame that was being drawn, at the start of the next vertical blank, and the other one
//becomes the one drawn.  KernalDeviceWait with VIDEO_WAIT_VBLANK waits for the next vertical blank to start (the flip
//has happened by then).
//
//Text (VIDEO_BOARD_SET_TEXT_MODE) is a mode's Width / 8 by Height / 16 cells, each a character in a colour, drawn with
//the font VIDEO_BOARD_FONT had been given when the mode was set: an SFT container (HCP65SFT.h) of 256 transparent
//images of 8 by 16, of up to VIDEO_FONT_SIZE bytes, written from offset 0 (not while in text).  The colours are a VGA's sixteen (HCP65User.h's KERNAL_COLOUR_*): a cell's colour is its foreground
//(D0-D3) and background (D4-D6).
//Writing VIDEO_BOARD_TEXT at an offset (row x columns + column) puts characters there in the text colour.  The driver
//draws each cell in both frames, one at a vertical blank after the other, so what is written is shown at the next one;
//the cursor's cell blinks.  The console (the kernal's) uses it this way: a program that wants the board while the
//console has it can't open it.
#define VIDEO_BOARD_MANUFACTURER		"HCP65"
#define VIDEO_BOARD_NAME				"Video Board"

//Units.
#define VIDEO_BOARD_PIXELS				0
#define VIDEO_BOARD_PALETTE_NUMBERS		1
#define VIDEO_BOARD_PALETTES			2
#define VIDEO_BOARD_ROWS				3
#define VIDEO_BOARD_TEXT				4		//The text's cells, at row x columns + column: write only.
#define VIDEO_BOARD_FONT				5		//The text's font, an SFT container: write only.

#define VIDEO_BOARD_FRAME_SIZE			0x200000
#define VIDEO_BOARD_GREEN				0x8000		//In VIDEO_BOARD_PALETTES.
#define VIDEO_BOARD_BLUE				0x10000
#define VIDEO_BOARD_PALETTES_SIZE		0x18000
#define VIDEO_BOARD_ROWS_SIZE			0x1000		//1024 rows.
#define VIDEO_BOARD_NUM_PALETTES		128
#define VIDEO_BOARD_PALETTE_ENTRIES		((unsigned long)VIDEO_BOARD_NUM_PALETTES * 256)	//32,768: past a 16 bit int.

//Modes.
#define VIDEO_MODE_640_480				0			//60Hz, 25.175MHz.
#define VIDEO_MODE_800_600				1			//60Hz, 40MHz.
#define VIDEO_MODE_1024_768				2			//60Hz, 65MHz.
#define VIDEO_MODE_320_240				3			//640x480's signal, each pixel shown twice across and each row twice down.
#define VIDEO_NUM_MODES					4
#define VIDEO_NUM_TEXT_MODES			3			//Text has the first three.

//KernalDeviceControl codes.  The SETs return KERNAL_DEVICE_BAD_ARGUMENT for a value they don't take.
#define VIDEO_BOARD_SET_MODE			0		//VIDEO_MODE_*.  Palette 0's colours are the window palette's again.
#define VIDEO_BOARD_GET_WIDTH			1		//The mode's, 0 before one is set.
#define VIDEO_BOARD_GET_HEIGHT			2
#define VIDEO_BOARD_SET_PALETTE			3		//0 to 127: the palette number a pixel write gives the pixel.  VIDEO_PALETTE_NONE: none.
#define VIDEO_BOARD_FLIP				4		//Value ignored.
#define VIDEO_BOARD_GET_SHOWN			5		//The frame shown, 0 or 1 (the other is drawn).
#define VIDEO_BOARD_GET_VBLANKS			6		//Vertical blanks since the driver started.
#define VIDEO_BOARD_OFF					7		//Stops the picture until a mode is set again.  Every palette is free and direct colour over.
#define VIDEO_BOARD_SET_TEXT_MODE		8		//VIDEO_MODE_* under VIDEO_NUM_TEXT_MODES: text, every cell blank, no cursor.  Needs the main memory window and a font.
#define VIDEO_BOARD_GET_COLUMNS			9		//The text's, 0 when not in text.
#define VIDEO_BOARD_GET_ROWS			10
#define VIDEO_BOARD_SET_TEXT_COLOUR		11		//0 to VIDEO_TEXT_CURSOR_PALETTE - 1: what is written next.
#define VIDEO_BOARD_SCROLL_TEXT			12		//1 to the rows: the text moves up that many rows, blank ones in at the bottom.
#define VIDEO_BOARD_CLEAR_TEXT			13		//Every cell blank in the text colour, no cursor.
#define VIDEO_BOARD_SET_CURSOR			14		//The cursor's cell (row x columns + column), VIDEO_CURSOR_NONE for none.
#define VIDEO_BOARD_GET_DIRECT			15		//1 while direct colour (below) is on.
#define VIDEO_BOARD_GET_PALETTE_HOLDER	16		//Who holds the value's palette: VIDEO_PALETTE_FREE if nobody.
#define VIDEO_BOARD_REQUEST_PALETTE		17		//The lowest free palette, from 1, held for who is in the value's second byte (1 to 255).
#define VIDEO_BOARD_RELEASE_PALETTE		18		//The palette in the value's low byte, held for who is in its second byte, is free.
#define VIDEO_BOARD_SET_DIRECT			19		//The value's low byte 1: direct colour, its ramp loaded into palettes 16 to 127;
												//KERNAL_DEVICE_IN_USE while one of them is held.  0: no longer.
#define VIDEO_BOARD_SET_POINTER_PLACE	20		//The pointer (below): the address in MPU RAM of its place, x then y (int16 each), 0 for none.
#define VIDEO_BOARD_SET_POINTER_IMAGE	21		//The address of the kernal's SKernalImage of the running process (transparent, not direct, at
												//most VIDEO_POINTER_MOST by VIDEO_POINTER_MOST, and a blank of the mode holds its move), copied;
												//0 for the arrow.
#define VIDEO_BOARD_SET_POINTER_SPOT	22		//The pointer image's hot spot, the pixel at its place: x, and y in the second byte.
#define VIDEO_BOARD_SHOW_POINTER		23		//1 shows the pointer, 0 hides it.
#define VIDEO_BOARD_GET_POINTER_LINES	24		//The lines the last move of the pointer in the shown frame took, and in the high word the most.

#define VIDEO_PALETTE_NONE				0xFF
#define VIDEO_PALETTE_FREE				0			//VIDEO_BOARD_GET_PALETTE_HOLDER.
#define VIDEO_PALETTE_KERNAL			1			//Palette 0's holder: the window palette is the kernal's.
#define VIDEO_CURSOR_NONE				0xFFFF
#define VIDEO_FONT_SIZE					16384
#define VIDEO_TEXT_CURSOR_PALETTE		127		//The cursor's cell's palette (the text colours are 0 to 126).

//KernalDeviceWait's value.
#define VIDEO_WAIT_VBLANK				0

//The pointer.  The driver draws it in the frame shown, so a program never draws it: at a vertical blank, when no board
//has the main memory bus and the line the board is at leaves the blank room for it, it takes the frame shown for a
//moment (Memory Frame, which says which frame the processor has and so which is shown) and puts back what it kept from
//under the pointer, keeps what is under its new place and draws it there, then gives the frame back before the first
//line is shown.  A blank without the room is passed over, and the pointer moves at a later one.  A flip asked for
//draws it in the frame about to be shown, so it is in the picture after every flip, and a blank after the flip takes
//it out of the frame the processor has again (or the next read, write or blit there, if the blank couldn't).  Its
//image is the arrow, or a program's transparent image drawn with the image's palette (0 for KERNAL_SCREEN_NO_PALETTE):
//both planes, so it is drawn the same over direct colour.  Text has none.
//
//A move takes about 2,500 cycles, 77 a pixel of the image and 200 a row (the arrow's 11,800, measured on the
//emulator).  An image whose move the mode's blank can't hold isn't taken, and a mode whose blank
//can't hold the image's move has the arrow again: at 20MHz, in 640 by 480 and 320 by 240 (45 lines) up to 16 by 16, in
//800 by 600 (28) 10 by 10 and in 1024 by 768 (38) 11 by 11; a line's cycles follow the processor's clock, which the
//kernal measures (KernalGetClockRate).  A blank whose interrupt comes too late for the move is passed over.
#define VIDEO_POINTER_MOST				16		//The widest and tallest pointer image.


//Direct colour.  The board has no mode for it: palettes VIDEO_DIRECT_FIRST_PALETTE to 127 are loaded with a ramp, 32
//reds by 32 greens by 28 blues (28,672 colours), so that a pixel's palette number and index together are its colour.
//As a 16 bit word, the palette number its high byte and the index its low, a direct pixel is red in bits 0 to 4, green
//in bits 5 to 9 and blue + 4 in bits 10 to 14 (VIDEO_DIRECT_PIXEL).  Palettes 0 to 15 stay palettes, so a word under
//$1000 is a palette's pixel, and 0 is palette 0's entry 0.  A ramp entry's red, green or blue is its level spread over
//0 to 255 (VIDEO_DIRECT_LEVEL): the first is 0 and the last 255.
//
//VIDEO_BOARD_SET_DIRECT loads the ramp (86,016 bytes of the palettes).  A direct pixel is then written as its index, in
//VIDEO_BOARD_PIXELS with no palette number set (VIDEO_BOARD_SET_PALETTE, VIDEO_PALETTE_NONE), and its palette number, in
//VIDEO_BOARD_PALETTE_NUMBERS at the same offset.  It is any mode's (not text's, whose colours are the palettes).  Stopping
//it leaves the ramp where it is until the palettes are written again.
//
//Who holds each palette is the driver's to keep, for the kernal's screen (HCP65User.h's KernalScreenRequestPalette),
//which gives the palettes to programs: palette 0 is the kernal's; the lowest free one is given, so that 16 and up are
//held only when 1 to 15 all are; while direct colour is on only 1 to 15 are given, and it can't start while one of its
//own is held.  KERNAL_DEVICE_NO_HANDLES when none is free, KERNAL_DEVICE_BAD_HANDLE for a palette that isn't held for
//who gives it back.  Text and VIDEO_BOARD_OFF free them all and end direct colour (text's colours are the palettes).
//The palettes' memory can still be written whoever holds them.
//
//Palette 0 is the window palette, the colours windows and their components are drawn with: a mode loads it.
#define VIDEO_DIRECT_FIRST_PALETTE		16
#define VIDEO_DIRECT_NUM_PALETTES		(VIDEO_BOARD_NUM_PALETTES - VIDEO_DIRECT_FIRST_PALETTE)
#define VIDEO_DIRECT_REDS				32
#define VIDEO_DIRECT_GREENS				32
#define VIDEO_DIRECT_BLUES				28
#define VIDEO_DIRECT_COLOURS			(VIDEO_DIRECT_NUM_PALETTES * 256)		//28,672.
#define VIDEO_DIRECT_BLUE_FIRST			4		//Blue + this is the pixel's bits 10 to 14.

//A direct pixel from its levels: red and green 0 to 31, blue 0 to 27.
#define VIDEO_DIRECT_PIXEL(red, green, blue)	((uint16)((((blue) + VIDEO_DIRECT_BLUE_FIRST) << 10) | ((green) << 5) | (red)))
//And from a colour's red, green and blue of 0 to 255, each the nearest level below.
#define VIDEO_DIRECT_RGB(red, green, blue)		VIDEO_DIRECT_PIXEL((red) >> 3, (green) >> 3, ((blue) * VIDEO_DIRECT_BLUES) >> 8)
//A direct pixel's levels.
#define VIDEO_DIRECT_RED(pixel)			((pixel) & 0x1F)
#define VIDEO_DIRECT_GREEN(pixel)		(((pixel) >> 5) & 0x1F)
#define VIDEO_DIRECT_BLUE(pixel)		((((pixel) >> 10) & 0x1F) - VIDEO_DIRECT_BLUE_FIRST)
//What a level of so many shows as, 0 to 255.
#define VIDEO_DIRECT_LEVEL(level, levels)	((uint8)((((level) * 255) + (((levels) - 1) / 2)) / ((levels) - 1)))


//The window palette, palette 0, which VIDEO_BOARD_SET_MODE loads and no program changes: what windows and their
//components are drawn in.  Entry 0 is black.  Entries 1 to 63 are a window theme's colours, WindowLib's EThemeColour
//(WindowLib/ThemeColour.h) in its order, so a colour's entry is VIDEO_WINDOW_COLOUR(TC_Panel): the Jewel dark theme's
//(WindowLib/JewelTheme.cpp).  The rest are for the edges of text, which are smooth: a pair is a text colour on a
//background, and has the VIDEO_WINDOW_BETWEEN colours between the two, evenly spaced, nearest the background first.
//VIDEO_WINDOW_EDGE(pair, level) is one's entry, level 1 to VIDEO_WINDOW_BETWEEN; with the background and the text
//themselves an edge has VIDEO_WINDOW_LEVELS.  VIDEO_WINDOW_PAIRS is the pairs, each { text, background }, for a table
//(it names EThemeColour's): text on a pair that isn't among them is drawn with hard edges (WinHCP65Lib's
//CWinHCP65Colours::Edge).
#define VIDEO_WINDOW_NUM_COLOURS		63
#define VIDEO_WINDOW_NUM_PAIRS			32
#define VIDEO_WINDOW_LEVELS				8
#define VIDEO_WINDOW_BETWEEN			(VIDEO_WINDOW_LEVELS - 2)
#define VIDEO_WINDOW_FIRST_EDGE			(1 + VIDEO_WINDOW_NUM_COLOURS)
#define VIDEO_WINDOW_COLOUR(colour)		((uint8)(1 + (colour)))
#define VIDEO_WINDOW_EDGE(pair, level)	((uint8)(VIDEO_WINDOW_FIRST_EDGE + (pair) * VIDEO_WINDOW_BETWEEN + ((level) - 1)))
#define VIDEO_WINDOW_PAIRS \
	{ TC_Text, TC_Panel }, \
	{ TC_Text, TC_Editor }, \
	{ TC_Text, TC_MenuBar }, \
	{ TC_Text, TC_ListHover }, \
	{ TC_Text, TC_TextSelection }, \
	{ TC_Text, TC_CaretLine }, \
	{ TC_Text, TC_SearchMatch }, \
	{ TC_BrightText, TC_Accent }, \
	{ TC_BrightText, TC_AccentHover }, \
	{ TC_BrightText, TC_Panel }, \
	{ TC_BrightText, TC_Editor }, \
	{ TC_BrightText, TC_TextSelection }, \
	{ TC_DimText, TC_Panel }, \
	{ TC_DimText, TC_Editor }, \
	{ TC_DimText, TC_MenuBar }, \
	{ TC_DimText, TC_ListHover }, \
	{ TC_DimText, TC_TextSelection }, \
	{ TC_DimText, TC_CaretLine }, \
	{ TC_LineNumberActive, TC_Editor }, \
	{ TC_Icon, TC_Panel }, \
	{ TC_Icon, TC_Editor }, \
	{ TC_Icon, TC_MenuBar }, \
	{ TC_Icon, TC_ListHover }, \
	{ TC_Icon, TC_TextSelection }, \
	{ TC_Failure, TC_Panel }, \
	{ TC_Failure, TC_Editor }, \
	{ TC_Success, TC_Panel }, \
	{ TC_Success, TC_Editor }, \
	{ TC_Warning, TC_Panel }, \
	{ TC_Warning, TC_Editor }, \
	{ TC_Accent, TC_Panel }, \
	{ TC_Accent, TC_Editor },


#endif // __HCP65_VIDEO_BOARD_H__

