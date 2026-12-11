#ifndef __WIN_HCP65_CANVAS_H__
#define __WIN_HCP65_CANVAS_H__
#include "StandardLib/Pointer.h"
#include "SupportLib/Image.h"
#include "SupportLib/ImageDraw.h"
#include "WindowLib/NativeCanvas.h"


#define WIN_HCP65_PIXEL_MOST	8		//A pixel's bytes at most.


//Design page: Docs/hcp65/design/windows.md
//A canvas on the HCP65: an image of the canvas's format, as the reference canvas's is (CWinRefCanvas), so text, cels
//and maps are drawn by SupportLib as everywhere.  What a window is mostly made of isn't: a box is its colour's pixel
//written once and copied along its first row, then the row copied down, and an opaque canvas drawn on another is
//copied a row at a time, both by the Graphics or Blitter Board when the kernal gives them the copy
//(CWinHCP65Screen::Copy).  The window's canvas becomes the screen's pixels when it is presented (CWinHCP65Window).
class CWinHCP65Canvas : public CNativeCanvas
{
CONSTRUCTABLE(CWinHCP65Canvas);
protected:
	CImage*			mpcImage;		//The canvas holds the image (SetImage); this is just quick to get at.
	CImageDraw		mcDraw;
	ARGB32			msLastColour;
	bool			mbLastColour;	//mauiPixel is msLastColour's.
	uint8			mauiPixel[WIN_HCP65_PIXEL_MOST];	//msLastColour as the image holds a pixel of it.
	size			muiStride;		//A pixel's bytes.

public:
	void			Init(CCanvas* pcCanvas, CNativeWindowFactory* pcWindowFactory);
	void			Kill(void);

	bool			CreateNativeCanvas(void) override;

	void			CopyCanvas(CNativeCanvas* pcSourceCanvas) override;
	Ptr<CImage>		GetNativeImage(void) const;

	void			DrawBox(CInt32Rect* pcRectangle, bool bFilled, ARGB32 sColour) override;
	void			DrawPixel(int iX, int iY, ARGB32 sColour) override;
	void			DrawCanvas(int iX, int iY, CNativeCanvas* pcSource, CInt32Rect* pcClip) override;
	void			DrawImage(int iX, int iY, Ptr<CImage> pSourceImage) override;

protected:
	bool			SetColour(ARGB32 sColour);
	uint8*			Pixel(int32 x, int32 y);
	void			FillRow(int32 x, int32 y, int32 iCount);
};


#endif // __WIN_HCP65_CANVAS_H__

