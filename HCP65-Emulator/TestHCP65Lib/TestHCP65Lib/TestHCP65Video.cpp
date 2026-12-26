#include "HCP65Lib/HCP65Video.h"
#include "User/HCP65VideoBoard.h"
#include "TestLib/Assert.h"
#include "TestHCP65Machine.h"


//////////////////////////////////////////////////////////////////////////
//
// The Video Board in socket 16 of an HCP65 at 25.175MHz, its pixel clock
// 25.175MHz too, so a cycle is a pixel clock.  A small mode: a line of 40
// clocks, the first 16 shown, and a frame of 7 lines, the first 4 shown.
// The interrupt at the start of vertical blank; the frame drawn from the
// row table, the indices, the palette numbers and the palettes; the
// pattern; the counters; the main bus windows with Palette Write and
// Memory Frame; and reset.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65VideoBoard(void)
{
	CHCP65				cHCP65;
	CHCP65VideoBoard	cVideo;
	uint32				auiFrame[16 * 4];
	uint32				uiWidth;
	uint32				uiHeight;
	uint8*				puiIndices;
	uint8*				puiPalettes;
	int					x;
	int					y;
	int					i;
	bool				bSame;

	cHCP65.Init(25175000);
	cVideo.Init();
	AssertFalse(cHCP65.SetDevice(3, &cVideo));
	AssertTrue(cHCP65.SetDevice(16, &cVideo));
	cVideo.SetHeldInReset(false);
	AssertInt(0x1A, cVideo.Read(0));		//The device ROM's magic, $C0DAFE1A.
	AssertInt(0xFF, cVideo.Read(0x800));
	AssertInt(0xFF, cVideo.Read(0x414));
	AssertLong(25175000, (int64)CHCP65VideoBoard::GetClockRate(2));

	//The timing, in 8 pixels and lines (a line less than the one each is at); the pattern advances every clock.
	cVideo.Write(0x400 + HCP65_VIDEO_H_FRONT_PORCH, 2);
	cVideo.Write(0x400 + HCP65_VIDEO_H_SYNC, 3);
	cVideo.Write(0x400 + HCP65_VIDEO_H_BACK_PORCH, 4);
	cVideo.Write(0x400 + HCP65_VIDEO_H_END, 5);
	cVideo.Write(0x400 + HCP65_VIDEO_V_FRONT_PORCH, 3);
	cVideo.Write(0x400 + HCP65_VIDEO_V_FRONT_PORCH + 1, 0);
	cVideo.Write(0x400 + HCP65_VIDEO_V_SYNC, 4);
	cVideo.Write(0x400 + HCP65_VIDEO_V_BACK_PORCH, 5);
	cVideo.Write(0x400 + HCP65_VIDEO_V_END, 6);
	cVideo.Write(0x420 + HCP65_VIDEO_PATTERN_LOW, 0x0F);
	cVideo.Write(0x7E0 + HCP65_VIDEO_PATTERN_HIGH, 0xFF);
	AssertInt(40, (int)cVideo.GetLineLength());
	AssertInt(16, (int)cVideo.GetActiveWidth());
	AssertInt(7, (int)cVideo.GetFrameLines());
	AssertInt(4, (int)cVideo.GetActiveLines());

	//Row r starts at 16r.  Frame 1 (shown while Memory Frame is 0) has index a & $FF at a; palette 0 is red = index,
	//green $10 and blue $20.
	for (y = 0; y < 4; y++)
	{
		cVideo.Write(HCP65_VIDEO_ROW_TABLE + 4 * y, (uint8)(16 * y));
		cVideo.Write(HCP65_VIDEO_ROW_TABLE + 4 * y + 1, 0);
		cVideo.Write(HCP65_VIDEO_ROW_TABLE + 4 * y + 2, 0);
	}
	AssertInt(48, cVideo.Read(HCP65_VIDEO_ROW_TABLE + 12));
	puiIndices = cVideo.GetChip(1, 0);
	for (i = 0; i < 64; i++)
	{
		puiIndices[i] = (uint8)i;
	}
	for (i = 0; i < 256; i++)
	{
		cVideo.Write(HCP65_VIDEO_RED + i, (uint8)i);
		cVideo.Write(HCP65_VIDEO_GREEN + i, 0x10);
		cVideo.Write(HCP65_VIDEO_BLUE + i, 0x20);
	}

	//The clock starts at cycle 0.  Vertical blank, line 4, starts at 4 x 40: the interrupt is set then.
	cVideo.Write(0x400 + HCP65_VIDEO_SIGNAL_DELAY, 0);
	cVideo.Write(0x400 + HCP65_VIDEO_FLAGS, HCP65_VIDEO_FLAG_ENABLE | HCP65_VIDEO_FLAG_INTERRUPT);
	cVideo.Write(0x400 + HCP65_VIDEO_CLOCK_SELECT, HCP65_VIDEO_CLOCK_ENABLE | 2);
	AssertLong(160, (int64)cVideo.NextEvent());
	cVideo.CatchUp(159);
	AssertFalse(cVideo.IsInterrupting());
	AssertInt(3, cVideo.Read(0x400 + HCP65_VIDEO_V_FRONT_PORCH));
	AssertInt(0, (int)cVideo.GetShownRAMAccesses());
	AssertInt(48, cVideo.Read(HCP65_VIDEO_ROW_TABLE + 12));
	cVideo.Write(HCP65_VIDEO_GREEN + 5, 0x10);
	AssertInt(2, (int)cVideo.GetShownRAMAccesses());
	cVideo.CatchUp(160);
	AssertTrue(cVideo.IsInterrupting());
	AssertInt(0xC0, cVideo.Read(0x400 + HCP65_VIDEO_FLAGS));
	AssertInt(4, cVideo.Read(0x400 + HCP65_VIDEO_V_FRONT_PORCH));
	AssertInt(48, cVideo.Read(HCP65_VIDEO_ROW_TABLE + 12));
	AssertInt(2, (int)cVideo.GetShownRAMAccesses());	//Not in the blank.
	AssertLong((int64)HCP65_NEVER, (int64)cVideo.NextEvent());
	AssertFalse(cVideo.IsSignal());

	//The frame ends at 7 x 40.  Clear Interrupt: the next is a frame on.
	cVideo.CatchUp(280);
	AssertLong(1, (int64)cVideo.NumFrames());
	AssertTrue(cVideo.IsSignal());
	cVideo.Write(0x400 + HCP65_VIDEO_CLEAR_INTERRUPT, 0);
	AssertFalse(cVideo.IsInterrupting());
	AssertLong(440, (int64)cVideo.NextEvent());
	AssertTrue(cVideo.GetFrame(auiFrame, 16, 4, &uiWidth, &uiHeight));
	AssertInt(16, (int)uiWidth);
	AssertInt(4, (int)uiHeight);
	bSame = true;
	for (y = 0; y < 4; y++)
	{
		for (x = 0; x < 16; x++)
		{
			bSame &= auiFrame[y * 16 + x] == (0xFF001020 | ((uint32)(16 * y + x) << 16));
		}
	}
	AssertTrue(bSame);

	//Five clocks into the line: H counts from 1, and the address has moved on 5.
	cVideo.CatchUp(285);
	AssertInt(6, cVideo.Read(0x400 + HCP65_VIDEO_H_FRONT_PORCH));
	AssertInt(0, cVideo.Read(0x400 + HCP65_VIDEO_H_SYNC));
	AssertInt(5, cVideo.Read(0x400 + HCP65_VIDEO_ADDRESS_LOW));
	AssertInt(0, cVideo.Read(0x400 + HCP65_VIDEO_ADDRESS_HIGH));
	AssertInt(0, cVideo.Read(0x400 + HCP65_VIDEO_ADDRESS_BANK));

	//A pattern of every other clock shows each pixel twice.  Pixel 1's palette number is 1 (D7 is ignored), whose red for
	//index 1 is $77 and green and blue 0.
	AssertInt(1, (int)cVideo.GetPixelRepeat());
	cVideo.Write(0x400 + HCP65_VIDEO_PATTERN_LOW, 0x0A);
	cVideo.Write(0x400 + HCP65_VIDEO_PATTERN_HIGH, 0xAA);
	AssertInt(2, (int)cVideo.GetPixelRepeat());
	cVideo.GetChip(1, 1)[1] = 0x81;
	cVideo.Write(HCP65_VIDEO_RED + 0x101, 0x77);
	cVideo.CatchUp(560);
	AssertTrue(cVideo.GetFrame(auiFrame, 16, 4, &uiWidth, &uiHeight));
	AssertInt((int)0xFF001020, (int)auiFrame[0]);
	AssertInt((int)0xFF001020, (int)auiFrame[1]);
	AssertInt((int)0xFF770000, (int)auiFrame[2]);
	AssertInt((int)0xFF770000, (int)auiFrame[3]);
	AssertInt((int)0xFF021020, (int)auiFrame[4]);
	AssertInt((int)0xFF171020, (int)auiFrame[16 + 15]);

	//The main bus: socket Z (16) in window 1, so window A is $400000-$5FFFFF and window B $600000-$7FFFFF.  With Palette
	//Write set, a write to window A writes the Palette Byte into window B too.
	cHCP65.Write(0x108001, 0x40);
	cVideo.Write(0x400 + HCP65_VIDEO_PALETTE_BYTE, 5);
	cVideo.Write(0x400 + HCP65_VIDEO_FLAGS, HCP65_VIDEO_FLAG_ENABLE | HCP65_VIDEO_FLAG_PALETTE_WRITE);
	cHCP65.Write(0x400010, 0x33);
	AssertInt(0x33, cVideo.GetChip(0, 0)[0x10]);
	AssertInt(5, cVideo.GetChip(0, 1)[0x10]);
	cVideo.Write(0x400 + HCP65_VIDEO_FLAGS, HCP65_VIDEO_FLAG_ENABLE);
	cHCP65.Write(0x400011, 0x44);
	AssertInt(0x44, cVideo.GetChip(0, 0)[0x11]);
	AssertInt(0, cVideo.GetChip(0, 1)[0x11]);
	cHCP65.Write(0x600012, 9);
	AssertInt(9, cVideo.GetChip(0, 1)[0x12]);
	AssertInt(0x33, cHCP65.Read(0x400010));

	//Memory Frame: the processor has frame 1 and frame 0 is shown.
	cVideo.Write(0x400 + HCP65_VIDEO_FLAGS, HCP65_VIDEO_FLAG_ENABLE | HCP65_VIDEO_FLAG_MEMORY_FRAME);
	AssertInt(0x10, cHCP65.Read(0x400010));
	AssertInt(0x81, cHCP65.Read(0x600001));
	puiPalettes = cVideo.GetChip(1, 1);
	AssertInt(0x81, puiPalettes[1]);

	//Reset stops the clock and turns the output off.
	cVideo.Reset();
	AssertFalse(cVideo.IsSignal());
	AssertFalse(cVideo.GetFrame(auiFrame, 16, 4, &uiWidth, &uiHeight));
	AssertInt(0, (int)uiWidth);
	AssertLong((int64)HCP65_NEVER, (int64)cVideo.NextEvent());

	cHCP65.Kill();
	cVideo.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// What a direct pixel of these levels shows as, in a frame's form.
//
//////////////////////////////////////////////////////////////////////////
static uint32 DirectColour(uint32 uiRed, uint32 uiGreen, uint32 uiBlue)
{
	return 0xFF000000 | ((uint32)VIDEO_DIRECT_LEVEL(uiRed, VIDEO_DIRECT_REDS) << 16)
		| ((uint32)VIDEO_DIRECT_LEVEL(uiGreen, VIDEO_DIRECT_GREENS) << 8) | (uint32)VIDEO_DIRECT_LEVEL(uiBlue, VIDEO_DIRECT_BLUES);
}


//////////////////////////////////////////////////////////////////////////
//
// Direct colour and a picture at half the signal's size, set by hand: the
// same small mode, of 16 clocks by 4 lines shown.  The pattern moves the
// address on every other clock and the row table has each row twice, so the
// picture is 8 by 2, each pixel shown as four.  Palettes 16 to 127 hold the
// ramp, 32 reds by 32 greens by 28 blues: a pixel's palette number and
// index are a 16 bit word, red in bits 0 to 4, green in 5 to 9 and blue + 4
// in 10 to 14.  Palettes 0 to 15 stay palettes: a frame with both kinds of
// pixel.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65VideoDirectColour(void)
{
	static const uint16	auiPixels[2][8] =
	{
		{ 0x0003, VIDEO_DIRECT_PIXEL(31, 0, 0), VIDEO_DIRECT_PIXEL(0, 31, 0), VIDEO_DIRECT_PIXEL(0, 0, 27), VIDEO_DIRECT_PIXEL(31, 31, 27), VIDEO_DIRECT_PIXEL(0, 0, 0), VIDEO_DIRECT_PIXEL(5, 17, 9), 0x0F80 },
		{ VIDEO_DIRECT_PIXEL(1, 0, 0), VIDEO_DIRECT_PIXEL(0, 1, 0), VIDEO_DIRECT_PIXEL(0, 0, 1), VIDEO_DIRECT_PIXEL(30, 8, 26), VIDEO_DIRECT_PIXEL(31, 7, 0), VIDEO_DIRECT_RGB(255, 255, 255), VIDEO_DIRECT_RGB(128, 64, 200), 0x0000 }
	};
	CHCP65				cHCP65;
	CHCP65VideoBoard	cVideo;
	uint32				auiFrame[16 * 4];
	uint32				auiExpected[2][8];
	uint32				uiWidth;
	uint32				uiHeight;
	uint8*				puiIndices;
	uint8*				puiPalettes;
	uint32				uiPixel;
	uint32				uiEntry;
	int					x;
	int					y;
	bool				bSame;

	//The layout: 112 palettes of 256 are the 28,672 colours, the first direct pixel is palette 16's entry 0 and the last
	//palette 127's entry 255; a pixel's levels come back from it.
	AssertInt(28672, VIDEO_DIRECT_COLOURS);
	AssertInt(VIDEO_DIRECT_REDS * VIDEO_DIRECT_GREENS * VIDEO_DIRECT_BLUES, VIDEO_DIRECT_COLOURS);
	AssertInt(0x1000, VIDEO_DIRECT_PIXEL(0, 0, 0));
	AssertInt(0x7FFF, VIDEO_DIRECT_PIXEL(31, 31, 27));
	AssertInt(VIDEO_DIRECT_FIRST_PALETTE, VIDEO_DIRECT_PIXEL(0, 0, 0) >> 8);
	AssertInt(VIDEO_BOARD_NUM_PALETTES - 1, VIDEO_DIRECT_PIXEL(31, 31, 27) >> 8);
	AssertInt(5, VIDEO_DIRECT_RED(VIDEO_DIRECT_PIXEL(5, 17, 9)));
	AssertInt(17, VIDEO_DIRECT_GREEN(VIDEO_DIRECT_PIXEL(5, 17, 9)));
	AssertInt(9, VIDEO_DIRECT_BLUE(VIDEO_DIRECT_PIXEL(5, 17, 9)));
	AssertInt(VIDEO_DIRECT_PIXEL(31, 31, 27), VIDEO_DIRECT_RGB(255, 255, 255));
	AssertInt(VIDEO_DIRECT_PIXEL(16, 8, 21), VIDEO_DIRECT_RGB(128, 64, 200));
	AssertInt(0, VIDEO_DIRECT_LEVEL(0, VIDEO_DIRECT_REDS));
	AssertInt(255, VIDEO_DIRECT_LEVEL(31, VIDEO_DIRECT_REDS));
	AssertInt(255, VIDEO_DIRECT_LEVEL(27, VIDEO_DIRECT_BLUES));
	AssertInt(132, VIDEO_DIRECT_LEVEL(16, VIDEO_DIRECT_GREENS));
	AssertInt(85, VIDEO_DIRECT_LEVEL(9, VIDEO_DIRECT_BLUES));

	cHCP65.Init(25175000);
	cVideo.Init();
	AssertTrue(cHCP65.SetDevice(16, &cVideo));
	cVideo.SetHeldInReset(false);

	cVideo.Write(0x400 + HCP65_VIDEO_H_FRONT_PORCH, 2);
	cVideo.Write(0x400 + HCP65_VIDEO_H_SYNC, 3);
	cVideo.Write(0x400 + HCP65_VIDEO_H_BACK_PORCH, 4);
	cVideo.Write(0x400 + HCP65_VIDEO_H_END, 5);
	cVideo.Write(0x400 + HCP65_VIDEO_V_FRONT_PORCH, 3);
	cVideo.Write(0x400 + HCP65_VIDEO_V_FRONT_PORCH + 1, 0);
	cVideo.Write(0x400 + HCP65_VIDEO_V_SYNC, 4);
	cVideo.Write(0x400 + HCP65_VIDEO_V_BACK_PORCH, 5);
	cVideo.Write(0x400 + HCP65_VIDEO_V_END, 6);

	//Each pixel twice across: the address moves on at every other clock.  Each row twice down: lines 0 and 1 start at
	//0, lines 2 and 3 at 8.
	cVideo.Write(0x400 + HCP65_VIDEO_PATTERN_LOW, 0x0A);
	cVideo.Write(0x400 + HCP65_VIDEO_PATTERN_HIGH, 0xAA);
	for (y = 0; y < 4; y++)
	{
		cVideo.Write(HCP65_VIDEO_ROW_TABLE + 4 * y, (uint8)(8 * (y / 2)));
		cVideo.Write(HCP65_VIDEO_ROW_TABLE + 4 * y + 1, 0);
		cVideo.Write(HCP65_VIDEO_ROW_TABLE + 4 * y + 2, 0);
	}

	//The ramp: the entry of a direct pixel's palette number and index is its levels' colour.
	for (uiPixel = VIDEO_DIRECT_PIXEL(0, 0, 0); uiPixel <= VIDEO_DIRECT_PIXEL(31, 31, 27); uiPixel++)
	{
		cVideo.Write(HCP65_VIDEO_RED + uiPixel, VIDEO_DIRECT_LEVEL(VIDEO_DIRECT_RED(uiPixel), VIDEO_DIRECT_REDS));
		cVideo.Write(HCP65_VIDEO_GREEN + uiPixel, VIDEO_DIRECT_LEVEL(VIDEO_DIRECT_GREEN(uiPixel), VIDEO_DIRECT_GREENS));
		cVideo.Write(HCP65_VIDEO_BLUE + uiPixel, VIDEO_DIRECT_LEVEL(VIDEO_DIRECT_BLUE(uiPixel), VIDEO_DIRECT_BLUES));
	}
	AssertInt(0, cVideo.Read(HCP65_VIDEO_RED + 0x1000));
	AssertInt(255, cVideo.Read(HCP65_VIDEO_RED + 0x7FFF));
	AssertInt(255, cVideo.Read(HCP65_VIDEO_BLUE + 0x7FFF));
	AssertInt(0, cVideo.Read(HCP65_VIDEO_RED + 0x0FFF));		//Palette 15's last entry is as it was.

	//Palettes 0 and 15 are palettes: three of their entries.
	cVideo.Write(HCP65_VIDEO_RED + 0x0000, 0x10);
	cVideo.Write(HCP65_VIDEO_GREEN + 0x0000, 0x20);
	cVideo.Write(HCP65_VIDEO_BLUE + 0x0000, 0x30);
	cVideo.Write(HCP65_VIDEO_RED + 0x0003, 0xC0);
	cVideo.Write(HCP65_VIDEO_GREEN + 0x0003, 0x80);
	cVideo.Write(HCP65_VIDEO_BLUE + 0x0003, 0x40);
	cVideo.Write(HCP65_VIDEO_RED + 0x0F80, 0x11);
	cVideo.Write(HCP65_VIDEO_GREEN + 0x0F80, 0x22);
	cVideo.Write(HCP65_VIDEO_BLUE + 0x0F80, 0x33);

	//The picture, in the frame shown: a pixel's index is its word's low byte and its palette number the high.
	puiIndices = cVideo.GetChip(1, 0);
	puiPalettes = cVideo.GetChip(1, 1);
	for (y = 0; y < 2; y++)
	{
		for (x = 0; x < 8; x++)
		{
			puiIndices[8 * y + x] = (uint8)auiPixels[y][x];
			puiPalettes[8 * y + x] = (uint8)(auiPixels[y][x] >> 8);
			if (auiPixels[y][x] >= VIDEO_DIRECT_PIXEL(0, 0, 0))
			{
				auiExpected[y][x] = DirectColour(VIDEO_DIRECT_RED(auiPixels[y][x]), VIDEO_DIRECT_GREEN(auiPixels[y][x]), VIDEO_DIRECT_BLUE(auiPixels[y][x]));
			}
		}
	}
	auiExpected[0][0] = 0xFFC08040;
	auiExpected[0][7] = 0xFF112233;
	auiExpected[1][7] = 0xFF102030;
	AssertInt((int)0xFFFF0000, (int)auiExpected[0][1]);
	AssertInt((int)0xFF00FF00, (int)auiExpected[0][2]);
	AssertInt((int)0xFF0000FF, (int)auiExpected[0][3]);
	AssertInt((int)0xFFFFFFFF, (int)auiExpected[0][4]);
	AssertInt((int)0xFF000000, (int)auiExpected[0][5]);
	AssertInt((int)0xFF298C55, (int)auiExpected[0][6]);
	AssertInt((int)0xFF080000, (int)auiExpected[1][0]);

	cVideo.Write(0x400 + HCP65_VIDEO_SIGNAL_DELAY, 0);
	cVideo.Write(0x400 + HCP65_VIDEO_FLAGS, HCP65_VIDEO_FLAG_ENABLE);
	cVideo.Write(0x400 + HCP65_VIDEO_CLOCK_SELECT, HCP65_VIDEO_CLOCK_ENABLE | 2);
	cVideo.CatchUp(280);
	AssertLong(1, (int64)cVideo.NumFrames());
	AssertTrue(cVideo.GetFrame(auiFrame, 16, 4, &uiWidth, &uiHeight));
	AssertInt(16, (int)uiWidth);
	AssertInt(4, (int)uiHeight);
	bSame = true;
	for (y = 0; y < 4; y++)
	{
		for (x = 0; x < 16; x++)
		{
			bSame &= auiFrame[y * 16 + x] == auiExpected[y / 2][x / 2];
		}
	}
	AssertTrue(bSame);
	AssertInt((int)0xFFC08040, (int)auiFrame[0]);
	AssertInt((int)0xFFFF0000, (int)auiFrame[16 + 3]);
	AssertInt((int)0xFF102030, (int)auiFrame[3 * 16 + 15]);

	//No two entries of the ramp are the same colour: each channel's levels rise.
	bSame = true;
	for (uiEntry = 1; uiEntry < VIDEO_DIRECT_REDS; uiEntry++)
	{
		bSame &= VIDEO_DIRECT_LEVEL(uiEntry, VIDEO_DIRECT_REDS) > VIDEO_DIRECT_LEVEL(uiEntry - 1, VIDEO_DIRECT_REDS);
		bSame &= VIDEO_DIRECT_LEVEL(uiEntry, VIDEO_DIRECT_GREENS) > VIDEO_DIRECT_LEVEL(uiEntry - 1, VIDEO_DIRECT_GREENS);
	}
	for (uiEntry = 1; uiEntry < VIDEO_DIRECT_BLUES; uiEntry++)
	{
		bSame &= VIDEO_DIRECT_LEVEL(uiEntry, VIDEO_DIRECT_BLUES) > VIDEO_DIRECT_LEVEL(uiEntry - 1, VIDEO_DIRECT_BLUES);
	}
	AssertTrue(bSame);

	cHCP65.Kill();
	cVideo.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65Video(void)
{
	BeginTests();

	TestHCP65VideoBoard();
	TestHCP65VideoDirectColour();

	TestStatistics();
}
