#ifndef __WIN_HCP65_CANVAS_H__
#define __WIN_HCP65_CANVAS_H__
#include "StandardLib/Pointer.h"
#include "SupportLib/Image.h"
#include "SupportLib/ImageCel.h"
#include "SupportLib/Maps.h"
#include "WindowLib/NativeCanvas.h"


#define WIN_HCP65_PIXEL_MOST	2		//A pixel's bytes at most.
#define WIN_HCP65_INDEX_CHANNEL	CHANNEL(IP_Palette0, CT_Index)	//A canvas's entries.


class CWinHCP65WindowFactory;
class CWinHCP65Colours;


bool	WinHCP65ByteChannel(CImage* pcImage, size iChannel, size* puiOffset);
bool	WinHCP65ColourChannels(CImage* pcImage, size* puiRed, size* puiGreen, size* puiBlue);


//Design page: Docs/hcp65/design/windows.md
//A canvas on the HCP65: an image of a byte a pixel, each an entry of the window palette (CWinHCP65Colours::Index), so
//that the window's canvas is drawn on the screen as it is, by the boards, with nothing converted
//(CWinHCP65WindowFactory::Present).  Its image isn't of the format the canvas says (red, green and blue): everything
//drawn on it is drawn here, in entries.
//
//A transparent canvas (a label's, an icon's) has a second byte a pixel, how much of the pixel its entry covers: 0
//where nothing is drawn, WIN_HCP65_COVERED where the entry is all of it, and between at a smooth edge, whose colour
//can't be known until the canvas is drawn on what is behind it.  Drawn on an opaque canvas, a covered pixel is its
//entry, and a partly covered one the entry between it and the one under it (CWinHCP65Colours::Edge).
//
//A box is its entry written once and copied along its first row, then the row copied down, and an opaque canvas drawn
//on another is copied a row at a time, both by the Graphics or Blitter Board when the kernal gives them the copy
//(CWinHCP65Screen::Copy).  A cel is drawn from its image's pixels: entries as they are if it is a palette image (0
//isn't drawn), else each colour's entry and its opacity as coverage.  Maps (text) are drawn by SupportLib's cel
//blitters straight onto the canvas through the text blitter (CWinHCP65TextBlitter), a band of the factory's text
//viewport at a time; maps it can't draw go into the factory's scratch image in colours, a band at a time, each band
//then drawn as a cel is (DrawMapsInColours).
class CWinHCP65Canvas : public CNativeCanvas
{
CONSTRUCTABLE(CWinHCP65Canvas);
friend class CWinHCP65TextBlitter;
protected:
	CWinHCP65WindowFactory*	mpcFactory;
	CWinHCP65Colours*		mpcColours;
	CImage*					mpcImage;		//The canvas holds the image (SetImage); this is just quick to get at.
	uint8					mauiPixel[WIN_HCP65_PIXEL_MOST];	//The colour's pixel (SetColour): its entry, then its coverage.
	size					muiStride;		//A pixel's bytes: 1, or 2 with coverage.
	size					muiIndexAt;		//Where in a pixel its entry is,
	size					muiCoverageAt;	//and its coverage.
	uint16					mauiScreenImages[2];	//The kernal's handles to the image: every entry drawn, and 0 not drawn,
	bool					mabScreenImages[2];		//if it has them.

public:
	void			Init(CCanvas* pcCanvas, CWinHCP65WindowFactory* pcWindowFactory);
	void			Kill(void);

	bool			CreateNativeCanvas(void) override;
	void			CopyCanvas(CNativeCanvas* pcSourceCanvas) override;
	bool			GetScreenImage(uint16* puiImage, bool bTransparent);
	bool			IsEmpty(CInt32Rect* pcArea);
	Ptr<CImage>		ReadPixels(CInt32Rect* pcArea) override;

	void			DrawBox(CInt32Rect* pcRectangle, bool bFilled, ARGB32 sColour) override;
	void			DrawHole(CInt32Rect* pcRectangle);
	void			DrawPixel(int iX, int iY, ARGB32 sColour) override;
	void			DrawCanvas(int iX, int iY, CNativeCanvas* pcSource, CInt32Rect* pcClip) override;
	bool			DrawCel(int iX, int iY, Ptr<CImageCel> pSource, CInt32Rect* pcClip) override;
	bool			DrawCel(int iX, int iY, int iWidth, int iHeight, Ptr<CImageCel> pSource, CInt32Rect* pcClip) override;
	bool			DrawMaps(Ptr<CMaps> pMaps, CInt32Rect* pcClip) override;
	void			DrawImage(int iX, int iY, Ptr<CImage> pSourceImage) override;

protected:
	bool			SetColour(ARGB32 sColour);
	void			FillBox(CInt32Rect* pcRectangle, bool bFilled);
	uint8*			Pixel(int32 x, int32 y);
	void			FillRow(int32 x, int32 y, int32 iCount);
	void			Put(uint8* puiDest, uint8 uiIndex, uint8 uiCoverage);
	bool			DrawMapsInColours(Ptr<CMaps> pMaps, CInt32Rect* pcArea);
	bool			BlitMapsInBands(Ptr<CMaps> pMaps, CInt32Rect* pcArea, int32 iBandWidth, int32 iBandHeight, CImageBlitterDestination* pcDestination, CImage* pcScratch);
	bool			DrawPixels(CImage* pcSource, CInt32Rect* pcSourceRect, int32 iX, int32 iY, int32 iWidth, int32 iHeight, CInt32Rect* pcClip, bool bPremultiplied);
};


#endif // __WIN_HCP65_CANVAS_H__

