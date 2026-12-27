#ifndef __VIDEO_BOARD_H__
#define __VIDEO_BOARD_H__
#include "KernalDriver.h"
#include "KernalMemory.h"
#include "User/HCP65User.h"
#include "User/HCP65VideoBoard.h"


//The board's registers, from its first ($400 in the slot).
#define VIDEO_FLAGS						0x00
#define VIDEO_CLEAR_INTERRUPT			0x01
#define VIDEO_CLOCK_SELECT				0x05
#define VIDEO_HORIZONTAL				0x06	//Front Porch Start, Sync Start, Back Porch Start, Back Porch End: in 8 pixels.
#define VIDEO_PATTERN_LOW				0x0A
#define VIDEO_PATTERN_HIGH				0x0B
#define VIDEO_VERTICAL					0x0C	//The same four, low then high byte each.
#define VIDEO_PALETTE_BYTE				0x16
#define VIDEO_SIGNAL_DELAY				0x17

#define VIDEO_FLAG_VSYNC_NEGATIVE		0x01
#define VIDEO_FLAG_HSYNC_NEGATIVE		0x02
#define VIDEO_FLAG_MEMORY_FRAME			0x04	//0: the processor has frame 0 and frame 1 is shown.
#define VIDEO_FLAG_PALETTE_WRITE		0x08
#define VIDEO_FLAG_ENABLE				0x40
#define VIDEO_FLAG_INTERRUPT			0x80

#define VIDEO_CLOCK_ENABLE				0x08
#define VIDEO_DELAY_PICTURE				0x02	//Sync and blank as late as the pixels are, whatever the pixel clock is.
#define VIDEO_DELAY_OFF					0x80

//The board's device RAM, from the slot's first address.
#define VIDEO_ROW_TABLE					0x04000
#define VIDEO_PALETTES					0x08000

#define VIDEO_WINDOW_SIZE				0x400000	//A main memory window: chip A (the indices), then chip B (the palette numbers).

//Text.
#define VIDEO_TEXT_CELL_WIDTH			8
#define VIDEO_TEXT_CELL_HEIGHT			16
#define VIDEO_TEXT_ROW_CYCLES			256			//A little more than VideoWriteRows takes to write a row of cells' lines.
#define VIDEO_TEXT_SCROLL_CYCLES		1000		//The 590 from looking at the line to the first write, and a timer's interrupt on the way.
#define VIDEO_TEXT_SPARE_LINES			4			//Lines of the blank its interrupt has to come in.
#define VIDEO_TEXT_LATE_PENDING			512			//Cells owed to the other frame at which text waits for a scroll that missed a blank.
#define VIDEO_TEXT_MAX_COLUMNS			128			//1024x768's.
#define VIDEO_TEXT_MAX_ROWS				48
#define VIDEO_TEXT_MAX_CELLS			(VIDEO_TEXT_MAX_COLUMNS * VIDEO_TEXT_MAX_ROWS)
#define VIDEO_TEXT_MAX_PENDING			1024		//Cells owed to the other frame before it is all drawn again.
#define VIDEO_TEXT_GLYPHS				256
#define VIDEO_TEXT_PIXEL				0xFF		//The palette entry that is a cell's foreground: what a glyph's pixels are.
#define VIDEO_TEXT_NO_CLEAR				0xFF		//mauiRowClears: the row isn't owed a clear.
#define VIDEO_CLEAR_SIZE				1024		//gpuiVideoClear: the widest mode's line.

//Fills (VideoBoardBlit.cpp).
#define VIDEO_FIXED_COUNT				KERNAL_GRAPHICS_ZEROS		//The most bytes in one of a fill's copies: gpuiVideoFill's bytes.
#define VIDEO_TEXT_DEFAULT_COLOUR		0x07		//Light grey on black.
#define VIDEO_TEXT_BLINK_FRAMES			16			//The cursor's blink: about a quarter of a second on, then off.
#define VIDEO_TEXT_FLIP_TICKS			16			//The longest a mode change waits for a vertical blank (KERNAL_TICKS_PER_SECOND).
#define VIDEO_TEXT_CHUNK				64			//Characters WriteText takes from the process at a time.
#define VIDEO_POINTER_ARROW_WIDTH		8			//The pointer drawn when a program has given no image.
#define VIDEO_POINTER_ARROW_HEIGHT		12
#define VIDEO_POINTER_STRIDE_SHIFT		4			//mpuiPointerImage's rows are VIDEO_POINTER_MOST apart.
#define VIDEO_POINTER_MOVE_CYCLES		2500		//A move's cycles, about (PointerFits),
#define VIDEO_POINTER_PIXEL_CYCLES		77			//and its cycles for each pixel of the image
#define VIDEO_POINTER_ROW_CYCLES		200			//and each row.
#define VIDEO_POINTER_SPARE_LINES		2			//Lines of the blank kept back over the move's.
#define VIDEO_POINTER_IMAGE_SIZE		(VIDEO_POINTER_MOST * VIDEO_POINTER_MOST)
#define VIDEO_POINTER_UNDER_SIZE		(2 * VIDEO_POINTER_MOST * VIDEO_POINTER_MOST)


//A mode's timing: in 8 pixels across and lines down, each Front Porch Start (the signal's width or height), Sync Start,
//Back Porch Start and Back Porch End (the whole).
struct SVideoMode
{
	uint8	uiClockSelect;
	uint8	uiSyncFlags;
	uint8	uiRepeat;			//How many times each pixel is shown across, and each row down: 1 or 2.
	uint8	auiHorizontal[4];
	uint16	auiVertical[4];
};


extern uint32	gauiVideoLineCycles[VIDEO_NUM_MODES];	//VideoBoard.cpp's: the MPU's cycles in a line of each mode.


//Where the pointer is drawn in a frame (VideoBoardPointer.cpp): what of it is in the picture, and which of the driver's
//two buffers holds what was under it.
struct SVideoPointerDrawn
{
	uint32	uiFirst;		//The window's offset of its first pixel in the picture.
	uint16	uiStride;		//The mode's width when it was drawn.
	uint8	uiWidth;		//How much of it is in the picture, across (0 for none)
	uint8	uiHeight;		//and down.
	int16	iLeft;			//The image's top left, to see whether it has moved.
	int16	iTop;
	uint8	uiUnder;		//Its buffer in mapuiPointerUnder.
	bool	bIn;			//It is in the frame.
};


//What the driver's assembly (VideoBoardRender.asm) works on with the driver: the one board's.
//
//Text.  A cell's physical row is its row moved down by the scroll, muiTop (the row table shows physical row muiTop
//first); a cell is its physical row (D8-D15) and column (D0-D7).  What each cell is (gauiVideoChars, gauiVideoCellColours,
//at gauiVideoRowCells[row] + column) is drawn in the frame being drawn, and what the other frame is owed is kept to
//draw in it once the frames have flipped (mbFlipped): rows to clear (mauiRowClears, the colour), then cells
//(gauiVideoPending, or all of them).
//
//The font is an SFT container of 256 transparent images of 8 by 16 (User/HCP65SFT.h), which SetTextMode checks:
//gauiVideoGlyphs is where each one's runs start in it, 0 for one without a pixel.  A glyph's runs draw only its pixels,
//so a cell is cleared before its glyph is drawn.
extern "C"
{
	extern uint8	guiVideoFlags;			//What Flags was last written.
	extern uint16	guiVideoWidth;			//The pixels in a line of the mode set (muiWidth), for the assembly: text's and the blits'.
	extern uint32	guiVideoPalette;		//The Palette Byte register's address.
	extern uint8*	gpuiVideoFont;			//VIDEO_FONT_SIZE bytes of the kernal's main memory heap in one bank, NULL if there were none.
	extern uint8*	gpuiVideoClear;			//VIDEO_CLEAR_SIZE zeros there too: the line a Blitter Board clears a row with.  NULL if there were none.
	extern uint8*	gpuiVideoFill;			//VIDEO_FIXED_COUNT bytes there: what a fill is copied from.  NULL if there were none.
	extern uint8*	gpuiVideoOffsets;		//The scaled blits' offsets there (KernalShareOffsets').  NULL if there were none.
	extern uint16	guiVideoColumns;
	extern uint16	guiVideoRows;
	extern uint8	guiVideoTextColour;
	extern uint16	guiVideoCursor;			//Its physical cell, VIDEO_CURSOR_NONE if none.
	extern uint16	guiVideoPending;
	extern uint8	gbVideoPendingAll;
	extern uint16	gauiVideoRowCells[VIDEO_TEXT_MAX_ROWS + 1];	//Each row's first cell in gauiVideoChars: row x columns.
	extern uint32	gauiVideoRowAddress[VIDEO_TEXT_MAX_ROWS + 1];	//Each row's first pixel's address in the window.
	extern uint8	gauiVideoChars[VIDEO_TEXT_MAX_CELLS];
	extern uint8	gauiVideoCellColours[VIDEO_TEXT_MAX_CELLS];
	extern uint16	gauiVideoPending[VIDEO_TEXT_MAX_PENDING];
	extern uint16	gauiVideoGlyphs[VIDEO_TEXT_GLYPHS];

	extern uint16	guiVideoCell;			//VideoRenderCell's cell; VideoWriteCells' first, then the one after its last.
	extern uint32	guiVideoSource;			//VideoWriteCells' characters' address,
	extern uint16	guiVideoCount;			//how many,
	extern uint16	guiVideoDrew;			//and whether any was drawn.
	extern uint32	guiVideoFillAddress;	//VideoFillZero: the first byte
	extern uint16	guiVideoFillGroups;		//and how many sixteens of them.
	extern uint16	guiVideoFillLines;		//VideoClearLines: how many lines from guiVideoFillAddress.
	extern uint32	guiVideoRowTable;		//VideoWriteRows: the row table's address,
	extern uint16	guiVideoRowFirst;		//the first row's first pixel in a frame, in 256s,
	extern uint16	guiVideoRowStep;		//how far on the next row's is,
	extern uint16	guiVideoRowEnd;			//and just past the last row's,
	extern uint16	gauiVideoRowLines[VIDEO_TEXT_CELL_HEIGHT];	//and each line of a row's first pixel, in whole 256s from the row's.
	extern uint8*	gpuiVideoBlitCode;		//VideoBlitRuns (VideoBoardBlit.asm): the image's first code (the kernal's pointer),
	extern uint16	guiVideoBlitEnd;		//just past its bytes in the same bank,
	extern uint16	guiVideoBlitWidth;		//its size,
	extern uint16	guiVideoBlitHeight;
	extern uint8*	gpuiVideoBlitRow;		//where its top left goes,
	extern uint16	guiVideoBlitResult;		//and 0 if it was all drawn, 1 if a run wasn't in it.
	extern uint8*	gpuiVideoSpanSource;	//VideoBlitSpans (VideoBoardBlit.asm): the first row's pixel at the spans' left,
	extern uint16	guiVideoSpanSourceStride;	//a row's pixels,
	extern uint8*	gpuiVideoSpanDest;		//where the pixel goes,
	extern uint16*	gpuiVideoSpans;			//the first row's span,
	extern uint16	guiVideoSpanRows;		//how many rows,
	extern uint16	guiVideoSpanLeast;		//and what the spans are cut to.
	extern uint16	guiVideoSpanMost;
	extern uint8*	gpuiVideoPointerFrame;	//VideoPointerPut and VideoPointerRestore (VideoBoardPointer.asm): the pointer's first pixel in the frame,
	extern uint8*	gpuiVideoPointerUnder;	//where what is under it is kept,
	extern uint8*	gpuiVideoPointerImage;	//its image's first pixel (rows VIDEO_POINTER_MOST apart),
	extern uint16	guiVideoPointerRows;	//its rows,
	extern uint16	guiVideoPointerAcross;	//their pixels,
	extern uint16	guiVideoPointerStride;	//a line of the mode's,
	extern uint16	guiVideoPointerPalette;	//and the palette number it is drawn with.

	void	VideoRenderCell(void);
	void	VideoRenderPending(void);
	void	VideoRenderAll(void);
	void	VideoWriteCells(void);
	void	VideoBlitRuns(void);
	void	VideoBlitSpans(void);
	void	VideoFillZero(void);
	void	VideoClearLines(void);
	void	VideoWriteRows(void);
	void	VideoPointerPut(void);
	void	VideoPointerRestore(void);
}


//The HCP65 Video Board's driver: its units are the board's memories (VIDEO_BOARD_PIXELS ...) and its text
//(VIDEO_BOARD_TEXT, VIDEO_BOARD_FONT: VideoBoardText.cpp), and a program has the whole board.  The pixels and their
//palette numbers are the board's main memory window (the frame the processor has); the palettes and the row table its
//device RAM.  Direct colour (HCP65VideoBoard.h) is a ramp it loads into palettes 16 to 127, and it keeps who holds each palette for
//the kernal's screen (the kernal's own room is short: Docs/hcp65/design/kernal.md).  A blit draws an SFT image, or an image the kernal has a handle to, on the pixels (VideoBoardBlit.cpp).  The interrupt (trusted: only the board and the driver's own memory) is
//vertical blank's: it counts them and makes a flip asked for since the last.  Without a window from the kernal (it gives a private board
//window 3, 2 or 1, never 0, whose pixels kernel mode can't reach) the pixels can't be reached: their reads and writes
//fail.
class CKernalVideoBoard : public CKernalDriver
{
protected:
	uint8			muiMode;		//VIDEO_MODE_*, 0xFF if none.
	uint16			muiWidth;
	uint16			muiHeight;
	volatile bool	mbFlip;			//A flip is due at the next vertical blank.
	volatile uint32	muiVBlanks;
	uint32			muiWindow;		//The main memory window's first address, 0 if it can't be reached.
	bool			mbDirect;		//Direct colour: palettes 16 to 127 hold the ramp.
	uint8			mauiHolders[VIDEO_BOARD_NUM_PALETTES];	//Who holds each palette (VIDEO_BOARD_REQUEST_PALETTE), VIDEO_PALETTE_FREE if nobody.

	//Text (the cells themselves are the globals above).
	bool			mbText;
	uint16			muiTop;
	uint16			muiScrollLines;	//The lines of the vertical blank that writing the row table takes.
	volatile bool	mbLateFlip;		//A scroll has missed a blank, and isn't shown yet.
	uint16			muiShownTop;	//The row table's.
	uint8			muiBlink;
	volatile bool	mbFlipped;
	uint32			mauiRowPixels[VIDEO_TEXT_MAX_ROWS + 1];	//Each row's first pixel in a frame: row x 16 x width.
	uint8			mauiRowClears[VIDEO_TEXT_MAX_ROWS];
	uint16			muiFontSize;	//The bytes of the font written.

	//The offsets in gpuiVideoOffsets (WriteOffsets): a row of muiOffsetsDrawn from one of muiOffsetsSource, its
	//muiOffsetsCount pixels from muiOffsetsFirst.
	volatile uint8*	mpuiOffsetsBoard;	//MPU0's Graphics Board's registers when they were worked out, NULL if none.
	uint16			muiOffsetsSource;
	uint16			muiOffsetsDrawn;
	uint16			muiOffsetsFirst;
	uint16			muiOffsetsCount;
	bool			mbOffsetsMirror;

	//The pointer (HCP65VideoBoard.h; VideoBoardPointer.cpp).  msPointerShown is it in the frame shown and
	//msPointerDrawn in the frame the processor has; a flip swaps them, and their buffers.
	SVideoPointerDrawn	msPointerShown;
	SVideoPointerDrawn	msPointerDrawn;
	volatile int16*		mpiPointerPlace;	//The place, x then y, NULL for none (VIDEO_BOARD_SET_POINTER_PLACE).
	bool				mbPointerOn;
	bool				mbPointerRedraw;	//The image or its hot spot changed: drawn again at the next blank.
	uint8				muiPointerWidth;
	uint8				muiPointerHeight;
	uint8				muiPointerSpotX;
	uint8				muiPointerSpotY;
	uint8				muiPointerPalette;
	uint16				muiBlankFirst;		//The mode's first line of the blank, and its lines in all (a line counter's).
	uint16				muiLines;
	uint16				muiPointerLines;	//The blank's lines a move needs (PointerFits).
	uint16				muiPointerTook;		//The lines the last move took, and the most (VIDEO_BOARD_GET_POINTER_LINES).
	uint16				muiPointerMost;
	uint8*				mpuiPointerImage;	//In the kernal's main memory (read only while the bus is free), NULL if there was none: a row
	uint8*				mapuiPointerUnder[2];	//each VIDEO_POINTER_MOST, 0 not drawn; and two of what was under it, a row's indices then its palette numbers.

public:
	uint16	Init(SKernalDevice* psDevice, uint16 uiSlot) override;
	void	Kill(void) override;

	uint16	NumUnits(void) const override;
	void	Interrupt(void) override;

	uint16	Read(uint16 uiUnit, uint32 uiOffset, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone) override;
	uint16	Write(uint16 uiUnit, uint32 uiOffset, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone) override;
	uint16	Control(uint16 uiUnit, uint16 uiCode, uint32 uiValue, uint32* puiResult) override;
	uint16	Wait(uint16 uiUnit, uint32 uiValue, uint16 uiTicks) override;
	uint16	Blit(uint16 uiUnit, const SKernalBlit* psBlit) override;
	uint16	BlitImage(uint16 uiUnit, const SKernalBlit* psBlit, const SKernalImage* psImage) override;

protected:
	bool	IsWaitOver(uint16 uiUnit, uint32 uiValue) override;

	uint8*	UnitMemory(uint16 uiUnit, uint32 uiOffset, uint32 uiLength);
	void	SetMode(uint8 uiMode);
	void	LoadRamp(void);
	void	LoadWindowPalette(void);
	void	FreePalettes(void);
	uint16	RequestPalette(uint8 uiHolder, uint32* puiResult);
	uint16	SetDirect(uint8 uiValue);
	void	Off(void);
	void	WriteFlags(uint8 uiFlags);

	void	InitPointer(void);
	bool	PointerFits(uint16 uiWidth, uint16 uiHeight, uint16* puiLines);
	uint16	SetPointerImage(const SKernalImage* psImage);
	void	SetPointerArrow(void);
	void	PointerBlank(bool bFlipped);
	void	PointerFlip(void);
	void	PointerTakeOut(void);
	void	PointerForget(void);
	bool	PointerPlace(int16* piLeft, int16* piTop);
	bool	PointerHasBlank(uint16* puiLine);
	bool	HasScrollBlank(void);
	void	WaitLateFlip(uint16 uiPending);
	uint16	PointerLine(void);
	void	PointerPut(SVideoPointerDrawn* psDrawn, int16 iLeft, int16 iTop);
	void	PointerRestore(SVideoPointerDrawn* psDrawn);

	bool	SetTextMode(uint8 uiMode);
	void	SetTextPalette(uint8 uiPalette, uint8 uiBackground, uint8 uiForeground);
	void	ClearTextFrame(void);
	bool	ReadFont(void);
	void	WriteTextRows(uint16 uiTop);
	uint16	PhysicalCell(uint32 uiCell);
	uint16	PhysicalRow(uint16 uiRow);
	void	RenderRowClear(uint16 uiRow, uint8 uiColour);
	void	CatchUp(void);
	void	DrawCell(uint16 uiCell);
	void	ClearRow(uint16 uiRow);
	uint16	BlitStart(uint16 uiUnit, const SKernalBlit* psBlit, int32* paiClip);
	uint16	BlitFlat(const SKernalBlit* psBlit, uint32 uiPixels, uint16 uiWidth, uint16 uiHeight, const int32* paiClip, uint16 uiTransparent);
	uint16	BlitTransparent(const SKernalBlit* psBlit, uint16 uiWidth, uint16 uiHeight, const int32* paiClip);
	uint16	BlitTransparentWhole(const SKernalBlit* psBlit, const uint8* puiImage, uint16 uiWidth, uint16 uiHeight);
	uint16	BlitOpaqueSpans(const SKernalBlit* psBlit, uint16 uiWidth, uint16 uiHeight, int32 iRight, int32 iY, uint16 uiRow, uint32 uiSource, uint8* puiDest, uint16* puiSpans, int32 iBottom);
	uint16	BlitBoardRows(uint32 uiPixel, uint32 uiSource, uint16 uiWidth, uint16 uiCount, uint16 uiRows, uint16 uiTransparent);
	bool	BlitPixels(uint32 uiPixel, uint32 uiUserAddress, uint32 uiLength, uint16 uiTransparent);
	uint16	BlitScaled(const SKernalBlit* psBlit, const SKernalImage* psImage, const int32* paiClip);
	bool	BlitScaledRow(const SKernalImage* psImage, uint32 uiRowOffset, const SKernalCopyRows* psRows, uint16 uiFirst, uint16 uiDrawn, bool bMirror);
	uint16	WriteOffsets(uint16 uiSource, uint16 uiDrawn, bool bMirror, uint16 uiFirst, uint16 uiCount);
	uint16	BlitFill(const SKernalBlit* psBlit, const int32* paiClip);
	uint16	BlitMemory(const SKernalBlit* psBlit);
	void	StartFill(uint8 uiValue, uint32 uiLength);
	void	Fill(uint8* puiDest, uint32 uiLength);
	uint8*	FillLines(uint8* puiDest, uint16 uiStride, uint16 uiCount, uint16 uiRows);
	void	FillRows(uint8* puiDest, uint8 uiValue, uint16 uiCount, uint16 uiRows);

	uint16	WriteText(uint32 uiCell, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone);
	uint16	ScrollText(uint32 uiLines);
	uint16	ClearText(void);
	void	SetCursorCell(uint16 uiCell);
	void	TextBlank(bool bFlipped);
};


#define VIDEO_BOARD_MAX_BOARDS			1		//Video boards it drives.


extern "C" CKernalDriver*	KernalCreateDriver(uint16 uiIndex);


#endif // __VIDEO_BOARD_H__
