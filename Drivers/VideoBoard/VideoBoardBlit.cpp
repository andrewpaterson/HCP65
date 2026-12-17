#include <string.h>
#include "KernalProcess.h"
#include "UserLib/HCP65SFT.h"
#include "VideoBoard.h"


//The clip rectangle: what is drawn is from its left and top to just before its right and bottom.
#define VIDEO_CLIP_LEFT		0
#define VIDEO_CLIP_TOP		1
#define VIDEO_CLIP_RIGHT	2
#define VIDEO_CLIP_BOTTOM	3

#define VIDEO_BLIT_MOST		KERNAL_MAIN_COPY_MOST		//The most bytes in one of a blit's copies.
#define VIDEO_CODES_READ	64			//A run-coded image's codes read at a time from a low bank.


extern "C"
{
	uint8*	gpuiVideoBlitCode;
	uint16	guiVideoBlitEnd;
	uint16	guiVideoBlitWidth;
	uint16	guiVideoBlitHeight;
	uint8*	gpuiVideoBlitRow;
	uint16	guiVideoBlitResult;
	uint8*	gpuiVideoSpanSource;
	uint16	guiVideoSpanSourceStride;
	uint8*	gpuiVideoSpanDest;
	uint16*	gpuiVideoSpans;
	uint16	guiVideoSpanRows;
	uint16	guiVideoSpanLeast;
	uint16	guiVideoSpanMost;
}


//////////////////////////////////////////////////////////////////////////
//
// The blit: an SFT image in the running process's memory drawn on the
// frame being drawn, where the mode's picture and the blit's clip
// rectangle have it.  Each pixel written gets the palette number set
// (VIDEO_BOARD_SET_PALETTE), as any pixel write does.  The program flips
// the frames to show it.  A fill and a copy in the process's memory are
// blits too (BlitFill, BlitMemory).
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::Blit(uint16 uiUnit, const SKernalBlit* psBlit)
{
	SSFTImage	sImage;
	int32		aiClip[4];
	uint16		uiResult;

	uiResult = BlitStart(uiUnit, psBlit, aiClip);
	if (uiResult != KERNAL_DRIVER_SUCCESS)
	{
		return uiResult;
	}
	if (psBlit->uiFlags & KERNAL_BLIT_MEMORY)
	{
		uiResult = BlitMemory(psBlit);
		KernalFinishCopies();
		return uiResult;
	}
	if (psBlit->uiFlags & KERNAL_BLIT_FILL)
	{
		uiResult = BlitFill(psBlit, aiClip);
		KernalFinishCopies();
		return uiResult;
	}
	if ((psBlit->uiSize < sizeof(SSFTImage)) || !KernalCopyFromUser((uint8*)&sImage, psBlit->uiImage, sizeof(SSFTImage)) ||
		(sImage.uiMagic != SFT_MAGIC) || (sImage.uiVersion != SFT_VERSION))
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}

	if (sImage.uiType == SFT_TYPE_OPAQUE)
	{
		if (psBlit->uiSize - sizeof(SSFTImage) < (uint32)sImage.uiWidth * sImage.uiHeight)
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		uiResult = BlitFlat(psBlit, psBlit->uiImage + sizeof(SSFTImage), sImage.uiWidth, sImage.uiHeight, aiClip, KERNAL_COPY_OPAQUE);
		KernalFinishCopies();
		return uiResult;
	}
	if (sImage.uiType == SFT_TYPE_TRANSPARENT)
	{
		uiResult = BlitTransparent(psBlit, sImage.uiWidth, sImage.uiHeight, aiClip);
		KernalFinishCopies();
		return uiResult;
	}
	return KERNAL_DRIVER_BAD_ARGUMENT;
}


//////////////////////////////////////////////////////////////////////////
//
// An image the kernal has a handle to: its rows as an opaque SFT image's
// are drawn, a transparent one's without its 0s (and without spans);
// scaled or mirrored, by the Graphics Board (BlitScaled).  A direct
// colour image is two planes: its first is drawn on the pixels with no
// palette number written, and its second, which follows it, on the
// palette numbers, the half of the window after the pixels.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::BlitImage(uint16 uiUnit, const SKernalBlit* psBlit, const SKernalImage* psImage)
{
	int32		aiClip[4];
	uint16		uiResult;
	uint8		uiFlags;

	uiResult = BlitStart(uiUnit, psBlit, aiClip);
	if (uiResult != KERNAL_DRIVER_SUCCESS)
	{
		return uiResult;
	}
	if (psImage->uiFlags & KERNAL_IMAGE_DIRECT)
	{
		if ((psImage->uiFlags & KERNAL_IMAGE_TRANSPARENT) || (psBlit->uiFlags & (KERNAL_BLIT_SCALED | KERNAL_BLIT_MIRROR_X | KERNAL_BLIT_MIRROR_Y)))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		uiFlags = guiVideoFlags;
		WriteFlags((uint8)(uiFlags & ~VIDEO_FLAG_PALETTE_WRITE));
		uiResult = BlitFlat(psBlit, psImage->uiPixels, psImage->uiWidth, psImage->uiHeight, aiClip, KERNAL_COPY_OPAQUE);
		if (uiResult == KERNAL_DRIVER_SUCCESS)
		{
			muiWindow += VIDEO_BOARD_FRAME_SIZE;
			uiResult = BlitFlat(psBlit, psImage->uiPixels + (uint32)psImage->uiWidth * psImage->uiHeight, psImage->uiWidth, psImage->uiHeight, aiClip, KERNAL_COPY_OPAQUE);
			muiWindow -= VIDEO_BOARD_FRAME_SIZE;
		}
		KernalFinishCopies();		//The Flags say where what they write goes.
		WriteFlags(uiFlags);
		return uiResult;
	}
	if (psBlit->uiFlags & (KERNAL_BLIT_SCALED | KERNAL_BLIT_MIRROR_X | KERNAL_BLIT_MIRROR_Y))
	{
		uiResult = BlitScaled(psBlit, psImage, aiClip);
		KernalFinishCopies();
		return uiResult;
	}
	uiResult = BlitFlat(psBlit, psImage->uiPixels, psImage->uiWidth, psImage->uiHeight, aiClip,
						(psImage->uiFlags & KERNAL_IMAGE_TRANSPARENT) ? SFT_PIXEL_TRANSPARENT : KERNAL_COPY_OPAQUE);
	KernalFinishCopies();
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a blit can be drawn on uiUnit, and its clip rectangle in
// paiClip: the picture's, and with KERNAL_BLIT_CLIP the blit's inside it.
// The pointer is taken out of the frame first.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::BlitStart(uint16 uiUnit, const SKernalBlit* psBlit, int32* paiClip)
{
	if (uiUnit != VIDEO_BOARD_PIXELS)
	{
		return KERNAL_DRIVER_NOT_SUPPORTED;
	}
	if (!muiWindow || (muiMode == 0xFF))
	{
		return KERNAL_DRIVER_FAILED;
	}
	PointerTakeOut();

	paiClip[VIDEO_CLIP_LEFT] = 0;
	paiClip[VIDEO_CLIP_TOP] = 0;
	paiClip[VIDEO_CLIP_RIGHT] = muiWidth;
	paiClip[VIDEO_CLIP_BOTTOM] = muiHeight;
	if (psBlit->uiFlags & KERNAL_BLIT_CLIP)
	{
		if (psBlit->iClipLeft > paiClip[VIDEO_CLIP_LEFT])
		{
			paiClip[VIDEO_CLIP_LEFT] = psBlit->iClipLeft;
		}
		if (psBlit->iClipTop > paiClip[VIDEO_CLIP_TOP])
		{
			paiClip[VIDEO_CLIP_TOP] = psBlit->iClipTop;
		}
		if (psBlit->iClipRight < paiClip[VIDEO_CLIP_RIGHT])
		{
			paiClip[VIDEO_CLIP_RIGHT] = psBlit->iClipRight;
		}
		if (psBlit->iClipBottom < paiClip[VIDEO_CLIP_BOTTOM])
		{
			paiClip[VIDEO_CLIP_BOTTOM] = psBlit->iClipBottom;
		}
	}
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// A flat image (an opaque SFT image's rows, or an image the kernal has a
// handle to) of uiWidth by uiHeight whose first pixel is the process's
// uiPixels: the part of each of its rows that is inside the clip
// rectangle, without those that are uiTransparent unless it is
// KERNAL_COPY_OPAQUE.  Spans are only for an opaque one.  A row that
// crosses from one of the process's banks to the next (which needn't be
// next to it in main memory) is a copy from each.  Whole rows of an image
// as wide as the picture follow one another in both, so they are one run
// of pixels, not a copy a row.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::BlitFlat(const SKernalBlit* psBlit, uint32 uiPixels, uint16 uiWidth, uint16 uiHeight, const int32* paiClip, uint16 uiTransparent)
{
	uint16*	puiSpans;
	uint16	auiSpan[2];
	uint32	uiSpansInBank;
	uint32	uiSpanRows;
	int32	iSpanLeft;
	int32	iSpanRight;
	int32	iLeft;
	int32	iRight;
	int32	iY;
	uint32	uiSource;
	uint32	uiPixel;
	uint16	uiRow;
	uint16	uiCount;
	uint8*	puiSource;
	uint8*	puiDest;
	uint32	uiInBank;
	int32	iRows;

	iLeft = (psBlit->iX > paiClip[VIDEO_CLIP_LEFT]) ? psBlit->iX : paiClip[VIDEO_CLIP_LEFT];
	iRight = ((int32)psBlit->iX + uiWidth < paiClip[VIDEO_CLIP_RIGHT]) ? (int32)psBlit->iX + uiWidth : paiClip[VIDEO_CLIP_RIGHT];
	if (iLeft >= iRight)
	{
		return KERNAL_DRIVER_SUCCESS;
	}

	//The first row inside the rectangle, then each after it a row's pixels on.
	iY = psBlit->iY;
	uiRow = 0;
	if (iY < paiClip[VIDEO_CLIP_TOP])
	{
		if (paiClip[VIDEO_CLIP_TOP] - iY >= (int32)uiHeight)
		{
			return KERNAL_DRIVER_SUCCESS;
		}
		uiRow = (uint16)(paiClip[VIDEO_CLIP_TOP] - iY);
		iY = paiClip[VIDEO_CLIP_TOP];
	}
	uiSource = uiPixels + (uint32)uiRow * uiWidth + (uint32)(iLeft - psBlit->iX);
	uiPixel = (uint32)iY * muiWidth + (uint32)iLeft;

	//With spans, each row only from its span's left to its right (inside the clip rectangle's, so inside the picture).
	//They are read straight if they are all in one bank of the process's.
	puiSpans = NULL;
	uiSpanRows = 0;
	if (((psBlit->uiFlags & (KERNAL_BLIT_CLIP | KERNAL_BLIT_SPANS)) == (KERNAL_BLIT_CLIP | KERNAL_BLIT_SPANS)) && (uiTransparent == KERNAL_COPY_OPAQUE))
	{
		if (psBlit->iClipBottom <= psBlit->iClipTop)
		{
			return KERNAL_DRIVER_SUCCESS;
		}
		uiSpanRows = (uint32)(psBlit->iClipBottom - psBlit->iClipTop);
		puiSpans = (uint16*)KernalUserPointer(psBlit->uiSpans, &uiSpansInBank);
		if (puiSpans && (uiSpansInBank < uiSpanRows * 2 * sizeof(uint16)))
		{
			puiSpans = NULL;
		}
		if (!puiSpans && !KernalCopyFromUser((uint8*)auiSpan, psBlit->uiSpans, 2 * sizeof(uint16)))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
	}

	uiCount = (uint16)(iRight - iLeft);
	if (uiSpanRows == 0)
	{
		iRows = (int32)uiHeight - uiRow;
		if (iRows > paiClip[VIDEO_CLIP_BOTTOM] - iY)
		{
			iRows = paiClip[VIDEO_CLIP_BOTTOM] - iY;
		}
		if (iRows <= 0)
		{
			return KERNAL_DRIVER_SUCCESS;
		}
		if ((uiCount == uiWidth) && (uiCount == muiWidth))
		{
			return BlitPixels(uiPixel, uiSource, (uint32)iRows * uiCount, uiTransparent) ? KERNAL_DRIVER_SUCCESS : KERNAL_DRIVER_BAD_ARGUMENT;
		}
		if (KernalHasCopyBoard())
		{
			return BlitBoardRows(uiPixel, uiSource, uiWidth, uiCount, (uint16)iRows, uiTransparent);
		}
	}

	//A row is copied straight from the kernal's pointer to it while it is all in the bank the pointer is in, and the
	//pointer is found again only when a row isn't.
	puiDest = (uint8*)(muiWindow + uiPixel);
	if (puiSpans && !gpuiKernalBlitter && (iLeft == psBlit->iClipLeft) && KernalUserPointer(uiSource, NULL))
	{
		return BlitOpaqueSpans(psBlit, uiWidth, uiHeight, iRight, iY, uiRow, uiSource, puiDest, puiSpans,
							   ((int32)psBlit->iY + uiHeight < paiClip[VIDEO_CLIP_BOTTOM]) ? (int32)psBlit->iY + uiHeight : paiClip[VIDEO_CLIP_BOTTOM]);
	}
	puiSource = KernalUserPointer(uiSource, &uiInBank);
	for (; (uiRow < uiHeight) && (iY < paiClip[VIDEO_CLIP_BOTTOM]); uiRow++, iY++)
	{
		if (uiSpanRows > 0)
		{
			if ((uint32)(iY - psBlit->iClipTop) < uiSpanRows)
			{
				if (puiSpans)
				{
					auiSpan[0] = puiSpans[(iY - psBlit->iClipTop) * 2];
					auiSpan[1] = puiSpans[(iY - psBlit->iClipTop) * 2 + 1];
				}
				else if (!KernalCopyFromUser((uint8*)auiSpan, psBlit->uiSpans + (uint32)(iY - psBlit->iClipTop) * 2 * sizeof(uint16), 2 * sizeof(uint16)))
				{
					return KERNAL_DRIVER_BAD_ARGUMENT;
				}
				iSpanLeft = (int32)psBlit->iClipLeft + auiSpan[0];
				iSpanRight = (int32)psBlit->iClipLeft + auiSpan[1];
				if (iSpanLeft < iLeft)
				{
					iSpanLeft = iLeft;
				}
				if (iSpanRight > iRight)
				{
					iSpanRight = iRight;
				}
				if (iSpanLeft < iSpanRight)
				{
					if (puiSource && (uiInBank >= (uint32)(iSpanRight - iLeft)))
					{
						KernalMainCopy(puiDest + (iSpanLeft - iLeft), puiSource + (iSpanLeft - iLeft), (uint16)(iSpanRight - iSpanLeft), uiTransparent);
					}
					else if (!BlitPixels(uiPixel + (uint32)(iSpanLeft - iLeft), uiSource + (uint32)(iSpanLeft - iLeft), (uint32)(iSpanRight - iSpanLeft), uiTransparent))
					{
						return KERNAL_DRIVER_BAD_ARGUMENT;
					}
				}
			}
		}
		else if (puiSource && (uiInBank >= uiCount))
		{
			KernalMainCopy(puiDest, puiSource, uiCount, uiTransparent);
		}
		else if (!BlitPixels(uiPixel, uiSource, uiCount, uiTransparent))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		uiSource += uiWidth;
		uiPixel += muiWidth;
		puiDest += muiWidth;
		if (puiSource && (uiInBank > uiWidth))
		{
			puiSource += uiWidth;
			uiInBank -= uiWidth;
		}
		else
		{
			puiSource = KernalUserPointer(uiSource, &uiInBank);
		}
	}
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// BlitFlat's without spans and with a Blitter Board, whichever processor's:
// uiRows rows of uiCount pixels from the process's uiSource, uiWidth apart,
// to the frame being drawn's from uiPixel.  KernalShareRows draws those that
// are all in one of the process's banks; a row that crosses into the next, or is in a low
// bank, is drawn here.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::BlitBoardRows(uint32 uiPixel, uint32 uiSource, uint16 uiWidth, uint16 uiCount, uint16 uiRows, uint16 uiTransparent)
{
	SKernalCopyRows	sRows;
	uint8*			puiSource;

	sRows.puiDest = (uint8*)(muiWindow + uiPixel);
	sRows.uiDestStride = muiWidth;
	sRows.uiSourceStride = uiWidth;
	sRows.uiRows = uiRows;
	sRows.uiCount = uiCount;
	sRows.uiTransparent = uiTransparent;
	sRows.uiStart = 0;
	for (;;)
	{
		puiSource = KernalUserPointer(uiSource, NULL);
		if (puiSource)
		{
			sRows.puiSource = puiSource;
			KernalShareRows(&sRows);
			if (sRows.uiRows == 0)
			{
				return KERNAL_DRIVER_SUCCESS;
			}
			if (sRows.puiSource != puiSource)
			{
				//The next row may be all in the next bank.
				uiSource += (uint32)(sRows.puiSource - puiSource);
				continue;
			}
		}
		if (!BlitPixels((uint32)sRows.puiDest - muiWindow, uiSource, uiCount, uiTransparent))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		sRows.uiRows--;
		if (sRows.uiRows == 0)
		{
			return KERNAL_DRIVER_SUCCESS;
		}
		sRows.puiDest += muiWidth;
		uiSource += uiWidth;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// BlitFlat's with spans that are all in one bank (puiSpans, the
// kernal's pointer to them), no Blitter Board and the clip rectangle's
// left inside the image: from screen row iY (the image's uiRow, whose
// pixel at the clip's left is the process's uiSource and goes to puiDest)
// to iBottom.  The rows are drawn by VideoBlitSpans a bank of the image's
// at a time, each its span cut to the image's and the clip's right
// (iRight).  A row that runs past its bank is drawn here.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::BlitOpaqueSpans(const SKernalBlit* psBlit, uint16 uiWidth, uint16 uiHeight, int32 iRight, int32 iY, uint16 uiRow, uint32 uiSource, uint8* puiDest, uint16* puiSpans, int32 iBottom)
{
	uint8*	puiSource;
	uint32	uiInBank;
	uint32	uiRows;
	uint32	uiLeft;
	uint16	uiMost;
	uint16*	puiSpan;

	uiMost = (uint16)(iRight - psBlit->iClipLeft);
	puiSpan = puiSpans + (iY - psBlit->iClipTop) * 2;
	while (iY < iBottom)
	{
		puiSource = KernalUserPointer(uiSource, &uiInBank);
		if (puiSource && (uiInBank >= uiMost))
		{
			//Every row that is all in this bank.
			uiRows = (uiInBank - uiMost) / uiWidth + 1;
			uiLeft = (uint32)(iBottom - iY);
			if (uiRows > uiLeft)
			{
				uiRows = uiLeft;
			}
			gpuiVideoSpanSource = puiSource;
			guiVideoSpanSourceStride = uiWidth;
			gpuiVideoSpanDest = puiDest;
			gpuiVideoSpans = puiSpan;
			guiVideoSpanRows = (uint16)uiRows;
			guiVideoSpanLeast = 0;
			guiVideoSpanMost = uiMost;
			VideoBlitSpans();
		}
		else
		{
			//A row past the bank's end (or in a low bank), a copy for each bank its span is in.
			uiRows = 1;
			if ((puiSpan[1] > puiSpan[0]) && (puiSpan[0] < uiMost))
			{
				if (!BlitPixels((uint32)(puiDest - (uint8*)muiWindow) + puiSpan[0], uiSource + puiSpan[0], (uint32)(((puiSpan[1] < uiMost) ? puiSpan[1] : uiMost) - puiSpan[0]), KERNAL_COPY_OPAQUE))
				{
					return KERNAL_DRIVER_BAD_ARGUMENT;
				}
			}
		}
		iY += (int32)uiRows;
		uiSource += uiRows * uiWidth;
		puiDest += uiRows * muiWidth;
		puiSpan += uiRows * 2;
	}
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// A transparent image: the part of each of its runs that is inside the
// clip rectangle (of a mixed run, the pixels that aren't transparent).  A run that isn't in the image (past its right, its
// last row or its size) is KERNAL_DRIVER_BAD_ARGUMENT.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::BlitTransparent(const SKernalBlit* psBlit, uint16 uiWidth, uint16 uiHeight, const int32* paiClip)
{
	uint8*	puiCode;
	uint8	auiCodes[VIDEO_CODES_READ];
	uint32	uiCodesStart;
	uint32	uiCodesLength;
	uint8	uiCode;
	uint16	uiCount;
	bool	bMixed;
	uint32	uiOffset;
	uint32	uiX;
	uint32	uiRow;
	int32	iY;
	int32	iRowPixel;
	int32	iLeft;
	int32	iRight;
	uint32	uiInBank;

	//All of it in one bank of the process's and all of it inside the clip rectangle: read straight from the kernal's
	//pointer to it, with nothing to cut off.
	if ((psBlit->iX >= paiClip[VIDEO_CLIP_LEFT]) && ((int32)psBlit->iX + uiWidth <= paiClip[VIDEO_CLIP_RIGHT]) &&
		(psBlit->iY >= paiClip[VIDEO_CLIP_TOP]) && ((int32)psBlit->iY + uiHeight <= paiClip[VIDEO_CLIP_BOTTOM]))
	{
		puiCode = KernalUserPointer(psBlit->uiImage, &uiInBank);
		if (puiCode && (uiInBank >= psBlit->uiSize))
		{
			return BlitTransparentWhole(psBlit, puiCode, uiWidth, uiHeight);
		}
	}

	uiOffset = sizeof(SSFTImage);
	uiCodesStart = 0;
	uiCodesLength = 0;
	uiX = 0;
	uiRow = 0;
	iY = psBlit->iY;
	iRowPixel = iY * (int32)muiWidth;
	for (;;)
	{
		if (uiOffset >= psBlit->uiSize)
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		puiCode = KernalUserPointer(psBlit->uiImage + uiOffset, NULL);
		if (puiCode)
		{
			uiCode = *puiCode;
		}
		else
		{
			//In a low bank: the codes are read VIDEO_CODES_READ at a time (the pixels' copies use the bounce buffer).
			if (uiOffset - uiCodesStart >= uiCodesLength)
			{
				uiCodesLength = psBlit->uiSize - uiOffset;
				uiCodesLength = (uiCodesLength < VIDEO_CODES_READ) ? uiCodesLength : VIDEO_CODES_READ;
				if (!KernalCopyFromUser(auiCodes, psBlit->uiImage + uiOffset, uiCodesLength))
				{
					return KERNAL_DRIVER_BAD_ARGUMENT;
				}
				uiCodesStart = uiOffset;
			}
			uiCode = auiCodes[uiOffset - uiCodesStart];
		}
		uiOffset++;
		if (uiCode == SFT_RUN_END)
		{
			return KERNAL_DRIVER_SUCCESS;
		}

		bMixed = (uiCode >= SFT_RUN_MIXED);
		if (bMixed)
		{
			uiCode = (uint8)((uiCode & SFT_RUN_MIXED_MASK) + 1);
		}
		else if (uiCode >= SFT_RUN_SKIP)
		{
			uiCount = (uint16)((uiCode & SFT_RUN_COUNT_MASK) + 1);
			if (uiCode >= SFT_RUN_ROWS)
			{
				uiCount = (uint16)((uiCode & SFT_RUN_ROWS_MASK) + 1);
				uiRow += uiCount;
				iY += uiCount;
				uiX = 0;
				for (; uiCount > 0; uiCount--)
				{
					iRowPixel += muiWidth;
				}
			}
			else
			{
				uiX += uiCount;
			}
			continue;
		}

		//A run of uiCode pixels, all of them drawn or (a mixed run) those that aren't SFT_PIXEL_TRANSPARENT.
		if ((uiRow >= uiHeight) || (uiX + uiCode > uiWidth) || (psBlit->uiSize - uiOffset < uiCode))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		if ((iY >= paiClip[VIDEO_CLIP_TOP]) && (iY < paiClip[VIDEO_CLIP_BOTTOM]))
		{
			iLeft = psBlit->iX + (int32)uiX;
			iRight = iLeft + uiCode;
			if (iRight > paiClip[VIDEO_CLIP_RIGHT])
			{
				iRight = paiClip[VIDEO_CLIP_RIGHT];
			}
			if (iLeft < paiClip[VIDEO_CLIP_LEFT])
			{
				iLeft = paiClip[VIDEO_CLIP_LEFT];
			}
			if (iLeft < iRight)
			{
				if (!BlitPixels((uint32)(iRowPixel + iLeft), psBlit->uiImage + uiOffset + (uint32)(iLeft - psBlit->iX - (int32)uiX), (uint32)(iRight - iLeft),
						bMixed ? SFT_PIXEL_TRANSPARENT : KERNAL_COPY_OPAQUE))
				{
					return KERNAL_DRIVER_BAD_ARGUMENT;
				}
			}
		}
		uiOffset += uiCode;
		uiX += uiCode;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// BlitTransparent's for an image that is all in one bank, at puiImage
// (the kernal's pointer to it), and all inside the clip rectangle: its
// codes read straight, each run one copy to its row.  The same checks:
// a run that isn't in the image is KERNAL_DRIVER_BAD_ARGUMENT.  Without a
// Blitter Board (whose copies are quicker for the longer runs) and with
// the image's bytes ending before its bank does, VideoBlitRuns draws it.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::BlitTransparentWhole(const SKernalBlit* psBlit, const uint8* puiImage, uint16 uiWidth, uint16 uiHeight)
{
	const uint8*	puiCode;
	const uint8*	puiEnd;
	uint8*			puiRow;
	uint8			uiCode;
	uint16			uiCount;
	uint16			uiX;
	uint16			uiRow;

	puiCode = puiImage + sizeof(SSFTImage);
	puiEnd = puiImage + psBlit->uiSize;
	puiRow = (uint8*)(muiWindow + (uint32)psBlit->iY * muiWidth + (uint32)psBlit->iX);
	if (!gpuiKernalBlitter && (((uint32)puiImage & 0xFFFF) + psBlit->uiSize < 0x10000))
	{
		gpuiVideoBlitCode = (uint8*)puiCode;
		guiVideoBlitEnd = (uint16)((uint32)puiEnd & 0xFFFF);
		guiVideoBlitWidth = uiWidth;
		guiVideoBlitHeight = uiHeight;
		gpuiVideoBlitRow = puiRow;
		VideoBlitRuns();
		return (guiVideoBlitResult == 0) ? KERNAL_DRIVER_SUCCESS : KERNAL_DRIVER_BAD_ARGUMENT;
	}
	uiX = 0;
	uiRow = 0;
	while (puiCode < puiEnd)
	{
		uiCode = *puiCode++;
		if (uiCode == SFT_RUN_END)
		{
			return KERNAL_DRIVER_SUCCESS;
		}
		if (uiCode >= SFT_RUN_MIXED)
		{
			uiCount = (uint16)((uiCode & SFT_RUN_MIXED_MASK) + 1);
		}
		else if (uiCode >= SFT_RUN_ROWS)
		{
			uiCount = (uint16)((uiCode & SFT_RUN_ROWS_MASK) + 1);
			uiRow = (uint16)(uiRow + uiCount);
			uiX = 0;
			for (; uiCount > 0; uiCount--)
			{
				puiRow += muiWidth;
			}
			continue;
		}
		else if (uiCode >= SFT_RUN_SKIP)
		{
			uiX = (uint16)(uiX + (uiCode & SFT_RUN_COUNT_MASK) + 1);
			continue;
		}
		else
		{
			uiCount = uiCode;
		}

		//A run of uiCount pixels, all of them drawn or (a mixed run) those that aren't SFT_PIXEL_TRANSPARENT.
		if ((uiRow >= uiHeight) || (uiX + uiCount > uiWidth) || ((uint32)(puiEnd - puiCode) < uiCount))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		KernalMainCopy(puiRow + uiX, puiCode, uiCount, (uiCode >= SFT_RUN_MIXED) ? SFT_PIXEL_TRANSPARENT : KERNAL_COPY_OPAQUE);
		puiCode += uiCount;
		uiX = (uint16)(uiX + uiCount);
	}
	return KERNAL_DRIVER_BAD_ARGUMENT;
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength of the running process's bytes at uiUserAddress to the frame
// being drawn's pixels from uiPixel (which the caller has inside the
// picture), without those that are uiTransparent unless it is
// KERNAL_COPY_OPAQUE.  They are copies in main memory (KernalShareCopy:
// the Blitter Boards' if there are any, so the caller's caller finishes
// them), one for each bank of the process's that the bytes are in (a low
// bank's through the bounce buffer).  False if the process hasn't that
// memory.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalVideoBoard::BlitPixels(uint32 uiPixel, uint32 uiUserAddress, uint32 uiLength, uint16 uiTransparent)
{
	uint8*	puiSource;
	uint32	uiInBank;
	bool	bBounce;

	while (uiLength > 0)
	{
		puiSource = KernalUserPointer(uiUserAddress, &uiInBank);
		bBounce = !puiSource;
		if (bBounce)
		{
			uiInBank = 0x10000 - (uiUserAddress & 0xFFFF);
			uiInBank = (uiInBank < KERNAL_USER_BOUNCE_SIZE) ? uiInBank : KERNAL_USER_BOUNCE_SIZE;
			uiInBank = (uiInBank < uiLength) ? uiInBank : uiLength;
			puiSource = KernalUserToBounce(uiUserAddress, uiInBank);
			if (!puiSource)
			{
				return false;
			}
		}
		uiInBank = (uiInBank < uiLength) ? uiInBank : uiLength;
		if (uiInBank > VIDEO_BLIT_MOST)
		{
			uiInBank = VIDEO_BLIT_MOST;
		}
		if (bBounce)
		{
			//Made here: the buffer is filled again for the next.
			KernalMainCopy((uint8*)(muiWindow + uiPixel), puiSource, (uint16)uiInBank, uiTransparent);
		}
		else
		{
			KernalShareCopy((uint8*)(muiWindow + uiPixel), puiSource, (uint16)uiInBank, uiTransparent, uiLength > uiInBank);
		}
		uiUserAddress += uiInBank;
		uiPixel += uiInBank;
		uiLength -= uiInBank;
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// An image drawn at the blit's size (KERNAL_BLIT_SCALED, else its own)
// and mirrored as its flags say, by the Graphics Boards: each drawn row
// that is inside the clip rectangle is one copy (two where its image row
// crosses from one of the process's banks to the next), its pixels read
// through the board's offsets from the image row nearest it.  Each drawn
// pixel is the image's nearest: pixel d of n drawn from s is
// ((2d + 1) x s) / 2n.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::BlitScaled(const SKernalBlit* psBlit, const SKernalImage* psImage, const int32* paiClip)
{
	SKernalCopyRows	sRows;
	uint8*	puiBank;
	uint32	uiInBank;
	uint32	uiOffset;
	uint32	uiRemainder;
	uint32	uiStep;
	uint32	uiDenominator;
	uint32	uiPassed;
	int32	iRowStep;
	int32	iLeft;
	int32	iRight;
	int32	iTop;
	int32	iBottom;
	uint16	uiWidth;
	uint16	uiHeight;
	uint16	uiRow;
	uint16	uiRows;
	uint16	uiNow;
	uint16	uiFirst;
	bool	bMirror;

	if (!KernalHasScaledBoard())
	{
		return KERNAL_DRIVER_NOT_FOUND;
	}
	if (!gpuiVideoOffsets)
	{
		return KERNAL_DRIVER_FAILED;
	}
	uiWidth = (psBlit->uiFlags & KERNAL_BLIT_SCALED) ? psBlit->uiWidth : psImage->uiWidth;
	uiHeight = (psBlit->uiFlags & KERNAL_BLIT_SCALED) ? psBlit->uiHeight : psImage->uiHeight;
	if ((uiWidth == 0) || (uiHeight == 0) || (uiWidth > KERNAL_GRAPHICS_FREE_COUNTS) || (uiHeight >= KERNAL_GRAPHICS_COUNTS))
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	iLeft = (psBlit->iX > paiClip[VIDEO_CLIP_LEFT]) ? psBlit->iX : paiClip[VIDEO_CLIP_LEFT];
	iRight = ((int32)psBlit->iX + uiWidth < paiClip[VIDEO_CLIP_RIGHT]) ? (int32)psBlit->iX + uiWidth : paiClip[VIDEO_CLIP_RIGHT];
	iTop = (psBlit->iY > paiClip[VIDEO_CLIP_TOP]) ? psBlit->iY : paiClip[VIDEO_CLIP_TOP];
	iBottom = ((int32)psBlit->iY + uiHeight < paiClip[VIDEO_CLIP_BOTTOM]) ? (int32)psBlit->iY + uiHeight : paiClip[VIDEO_CLIP_BOTTOM];
	if ((iLeft >= iRight) || (iTop >= iBottom))
	{
		return KERNAL_DRIVER_SUCCESS;
	}
	uiFirst = (uint16)(iLeft - psBlit->iX);
	bMirror = (psBlit->uiFlags & KERNAL_BLIT_MIRROR_X) != 0;

	//The first drawn row's image row (its offset in the image, from the bottom if mirrored).  Each next one adds 2 x the
	//image's height to the numerator, the offset moving a row each time it passes the denominator: so many rows every
	//time (uiSourceStride), and one more when what is left of them passes it (uiSourceStep).
	uiDenominator = 2 * (uint32)uiHeight;
	uiStep = 2 * (uint32)psImage->uiHeight;
	uiRemainder = (2 * (uint32)(iTop - psBlit->iY) + 1) * psImage->uiHeight;
	uiRow = (uint16)(uiRemainder / uiDenominator);
	uiRemainder -= (uint32)uiRow * uiDenominator;
	if (psBlit->uiFlags & KERNAL_BLIT_MIRROR_Y)
	{
		uiOffset = (uint32)(psImage->uiHeight - 1 - uiRow) * psImage->uiWidth;
		iRowStep = -(int32)psImage->uiWidth;
	}
	else
	{
		uiOffset = (uint32)uiRow * psImage->uiWidth;
		iRowStep = psImage->uiWidth;
	}
	uiRow = (uint16)(uiStep / uiDenominator);
	sRows.uiSourceStride = (uint16)(uiRow * (uint16)iRowStep);
	sRows.uiSourceStep = (uint16)iRowStep;
	sRows.uiStep = (uint16)(uiStep - (uint32)uiRow * uiDenominator);
	sRows.uiDenominator = (uint16)uiDenominator;
	sRows.puiDest = (uint8*)(muiWindow + (uint32)iTop * muiWidth + (uint32)iLeft);
	sRows.uiDestStride = muiWidth;
	sRows.uiCount = (uint16)(iRight - iLeft);
	sRows.uiTransparent = (psImage->uiFlags & KERNAL_IMAGE_TRANSPARENT) ? SFT_PIXEL_TRANSPARENT : KERNAL_COPY_OPAQUE;
	sRows.uiStart = WriteOffsets(psImage->uiWidth, uiWidth, bMirror, uiFirst, sRows.uiCount);

	//The rows whose image rows are all in the next one's bank are drawn together; a row that crosses into the next bank
	//is drawn by itself.
	for (uiRows = (uint16)(iBottom - iTop); uiRows > 0; uiRows = (uint16)(uiRows - uiNow))
	{
		puiBank = KernalUserPointer(psImage->uiPixels + uiOffset, &uiInBank);
		if (puiBank && (uiInBank >= psImage->uiWidth))
		{
			//The image's rows from this one on (back, if it is upside down) that are in the bank, then the drawn rows
			//that aren't past them.
			uiPassed = (iRowStep < 0) ? (uint16)(psImage->uiPixels + uiOffset) : (uint16)(uiInBank - psImage->uiWidth);
			uiPassed = (uint16)uiPassed / psImage->uiWidth + (uint32)1;
			uiPassed = (uiPassed * uiDenominator - uiRemainder - 1) / uiStep + 1;
			uiNow = (uiPassed < uiRows) ? (uint16)uiPassed : uiRows;
			sRows.puiSource = puiBank;
			sRows.uiRows = uiNow;
			sRows.uiRemainder = (uint16)uiRemainder;
			KernalShareRows(&sRows);
		}
		else
		{
			uiNow = 1;
			if (!BlitScaledRow(psImage, uiOffset, &sRows, uiFirst, uiWidth, bMirror))
			{
				return KERNAL_DRIVER_BAD_ARGUMENT;
			}
			sRows.puiDest += muiWidth;
		}
		uiRemainder += (uint32)uiNow * uiStep;
		uiPassed = uiRemainder / uiDenominator;
		uiRemainder -= uiPassed * uiDenominator;
		uiOffset += uiPassed * (uint32)iRowStep;
	}
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The offset of drawn pixel uiDrawnX, of uiDrawn drawn from an image row
// of uiSource: the image pixel nearest it, counted from the row's right
// if bMirror.
//
//////////////////////////////////////////////////////////////////////////
static uint16 VideoScaledOffset(uint16 uiDrawnX, uint16 uiSource, uint16 uiDrawn, bool bMirror)
{
	uint16	uiX;

	uiX = (uint16)(((2 * (uint32)uiDrawnX + 1) * uiSource) / (2 * (uint32)uiDrawn));
	return bMirror ? (uint16)(uiSource - 1 - uiX) : uiX;
}


//////////////////////////////////////////////////////////////////////////
//
// uiCount bytes to puiDest by a Graphics Board, through the offsets from
// count uiStart.
//
//////////////////////////////////////////////////////////////////////////
static void VideoScaledCopy(uint8* puiDest, const uint8* puiSource, uint16 uiStart, uint16 uiCount, uint16 uiTransparent)
{
	SKernalCopyRows	sRow;

	if (uiCount == 0)
	{
		return;
	}
	memset(&sRow, 0, sizeof(SKernalCopyRows));
	sRow.puiDest = puiDest;
	sRow.puiSource = puiSource;
	sRow.uiRows = 1;
	sRow.uiCount = uiCount;
	sRow.uiTransparent = uiTransparent;
	sRow.uiStart = uiStart;
	KernalShareRows(&sRow);
}


//////////////////////////////////////////////////////////////////////////
//
// One of BlitScaled's rows (psRows', to its destination), whose first
// pixel is the drawn row's uiFirst, of uiDrawn, from the image's row at
// uiRowOffset: one that isn't all in one bank.  A row that
// crosses into the process's next bank (which needn't be next to it in
// main memory) is two copies: the pixels whose offsets are in the first
// bank, and those in the next, whose source is put so that it plus their
// offsets is there.  A row with any of it in a low bank is copied whole
// into the bounce buffer first (if it fits: KERNAL_USER_BOUNCE_SIZE), once
// the row before has been copied from it.  False if the process hasn't the
// row's memory.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalVideoBoard::BlitScaledRow(const SKernalImage* psImage, uint32 uiRowOffset, const SKernalCopyRows* psRows, uint16 uiFirst, uint16 uiDrawn, bool bMirror)
{
	uint8*	puiSource;
	uint8*	puiNext;
	uint32	uiAddress;
	uint32	uiInBank;
	uint16	uiLow;
	uint16	uiHigh;
	uint16	uiMiddle;
	bool	bFirstNext;

	uiAddress = psImage->uiPixels + uiRowOffset;
	puiSource = KernalUserPointer(uiAddress, &uiInBank);
	puiNext = (puiSource && (uiInBank < psImage->uiWidth)) ? KernalUserPointer(uiAddress + uiInBank, NULL) : NULL;
	if (!puiSource || ((uiInBank < psImage->uiWidth) && !puiNext))
	{
		if (!gpuiKernalGraphics)
		{
			KernalFinishCopies();
		}
		puiSource = (psImage->uiWidth <= KERNAL_USER_BOUNCE_SIZE) ? KernalUserToBounce(uiAddress, psImage->uiWidth) : NULL;
		if (!puiSource)
		{
			return false;
		}
		uiInBank = psImage->uiWidth;
	}
	if (uiInBank >= psImage->uiWidth)
	{
		VideoScaledCopy(psRows->puiDest, puiSource, psRows->uiStart, psRows->uiCount, psRows->uiTransparent);
		return true;
	}

	puiNext -= uiInBank;

	//The offsets go one way across the row, so the pixels whose offsets are in the next bank are all at one end: the
	//first pixel that isn't in the same bank as uiFirst's, counted from it.
	bFirstNext = VideoScaledOffset(uiFirst, psImage->uiWidth, uiDrawn, bMirror) >= uiInBank;
	uiLow = 0;
	uiHigh = psRows->uiCount;
	while (uiLow < uiHigh)
	{
		uiMiddle = (uint16)(uiLow + (uiHigh - uiLow) / 2);
		if ((VideoScaledOffset((uint16)(uiFirst + uiMiddle), psImage->uiWidth, uiDrawn, bMirror) >= uiInBank) == bFirstNext)
		{
			uiLow = (uint16)(uiMiddle + 1);
		}
		else
		{
			uiHigh = uiMiddle;
		}
	}
	VideoScaledCopy(psRows->puiDest, bFirstNext ? puiNext : puiSource, psRows->uiStart, uiLow, psRows->uiTransparent);
	VideoScaledCopy(psRows->puiDest + uiLow, bFirstNext ? puiSource : puiNext, (uint16)(psRows->uiStart + uiLow), (uint16)(psRows->uiCount - uiLow), psRows->uiTransparent);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The Graphics Boards' offsets for uiCount pixels from uiFirst of a row
// of uiDrawn drawn from one of uiSource (VideoScaledOffset's, stepped
// without dividing), unless they are those there already; and the first
// one's count.  A row that isn't too wide has all its offsets there, so
// that drawing another part of it needs no more.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::WriteOffsets(uint16 uiSource, uint16 uiDrawn, bool bMirror, uint16 uiFirst, uint16 uiCount)
{
	uint8*	puiLow;
	uint8*	puiHigh;
	uint32	uiNumerator;
	uint32	uiDenominator;
	uint16	uiStart;
	uint16	uiWhole;
	uint16	uiStep;
	uint16	uiLeft;
	uint16	uiX;
	uint16	i;

	uiStart = KERNAL_GRAPHICS_FREE_START;
	if (uiDrawn <= KERNAL_SHARE_OFFSETS_MOST)
	{
		uiStart = (uint16)(uiStart + uiFirst);
		uiFirst = 0;
		uiCount = uiDrawn;
	}
	if ((mpuiOffsetsBoard == gpuiKernalGraphics) && (muiOffsetsSource == uiSource) && (muiOffsetsDrawn == uiDrawn) && (mbOffsetsMirror == bMirror) &&
		(muiOffsetsFirst == uiFirst) && (muiOffsetsCount == uiCount))
	{
		return uiStart;
	}

	//uiLeft is what is still to be added for the next image pixel: each drawn pixel takes uiStep from it and passes
	//uiWhole of them.
	uiDenominator = 2 * (uint32)uiDrawn;
	uiNumerator = (2 * (uint32)uiFirst + 1) * uiSource;
	uiX = (uint16)(uiNumerator / uiDenominator);
	uiLeft = (uint16)(uiDenominator - (uiNumerator - (uint32)uiX * uiDenominator));
	uiWhole = (uint16)(2 * (uint32)uiSource / uiDenominator);
	uiStep = (uint16)(2 * (uint32)uiSource - (uint32)uiWhole * uiDenominator);
	if (bMirror)
	{
		uiX = (uint16)(uiSource - 1 - uiX);
	}
	puiLow = gpuiVideoOffsets;
	puiHigh = gpuiVideoOffsets + KERNAL_SHARE_OFFSETS_MOST;
	for (i = uiCount; i > 0; i--)
	{
		*puiLow++ = (uint8)uiX;
		*puiHigh++ = (uint8)(uiX >> 8);
		uiX = bMirror ? (uint16)(uiX - uiWhole) : (uint16)(uiX + uiWhole);
		if (uiStep >= uiLeft)
		{
			uiLeft = (uint16)(uiLeft + (uint16)uiDenominator);
			uiX = bMirror ? (uint16)(uiX - 1) : (uint16)(uiX + 1);
		}
		uiLeft = (uint16)(uiLeft - uiStep);
	}
	KernalShareOffsets(gpuiVideoOffsets, uiCount);
	mpuiOffsetsBoard = gpuiKernalGraphics;
	muiOffsetsSource = uiSource;
	muiOffsetsDrawn = uiDrawn;
	muiOffsetsFirst = uiFirst;
	muiOffsetsCount = uiCount;
	mbOffsetsMirror = bMirror;
	return uiStart;
}


//////////////////////////////////////////////////////////////////////////
//
// Fills of uiValue, uiLength bytes at most in one, are to come (Fill,
// FillRows): gpuiVideoFill is a line of the value, once the copies of the
// last value are done.  A Graphics Board of MPU0's makes it from its first
// byte, through the offsets its driver made all 0.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::StartFill(uint8 uiValue, uint32 uiLength)
{
	SKernalCopyRows	sRow;
	uint16			uiCount;

	KernalFinishCopies();
	uiCount = (uiLength < VIDEO_FIXED_COUNT) ? (uint16)uiLength : VIDEO_FIXED_COUNT;
	if (gpuiKernalGraphics && (uiCount > 0))
	{
		gpuiVideoFill[0] = uiValue;
		memset(&sRow, 0, sizeof(SKernalCopyRows));
		sRow.puiDest = gpuiVideoFill;
		sRow.puiSource = gpuiVideoFill;
		sRow.uiRows = 1;
		sRow.uiCount = uiCount;
		sRow.uiTransparent = KERNAL_COPY_OPAQUE;
		sRow.uiStart = KERNAL_GRAPHICS_ZERO_START;
		KernalMainCopyRows(&sRow);
	}
	else
	{
		memset(gpuiVideoFill, uiValue, uiCount);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes of main memory from puiDest are StartFill's value: rows
// of its line and what is left over, the boards' if there are any.  The
// processor's copies don't cross a bank's end.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::Fill(uint8* puiDest, uint32 uiLength)
{
	uint32	uiInBank;
	uint16	uiCount;

	if (KernalHasCopyBoard())
	{
		puiDest = FillLines(puiDest, VIDEO_FIXED_COUNT, VIDEO_FIXED_COUNT, (uint16)(uiLength / VIDEO_FIXED_COUNT));
		FillLines(puiDest, VIDEO_FIXED_COUNT, (uint16)(uiLength % VIDEO_FIXED_COUNT), 1);
		return;
	}
	while (uiLength > 0)
	{
		uiCount = (uiLength < VIDEO_FIXED_COUNT) ? (uint16)uiLength : VIDEO_FIXED_COUNT;
		uiInBank = 0x10000 - ((uint32)puiDest & 0xFFFF);
		if (uiCount > uiInBank)
		{
			uiCount = (uint16)uiInBank;
		}
		KernalMainCopy(puiDest, gpuiVideoFill, uiCount, KERNAL_COPY_OPAQUE);
		puiDest += uiCount;
		uiLength -= uiCount;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// uiRows rows of uiCount bytes of StartFill's line from puiDest, uiStride
// apart, shared between the boards; and where the next would be.
//
//////////////////////////////////////////////////////////////////////////
uint8* CKernalVideoBoard::FillLines(uint8* puiDest, uint16 uiStride, uint16 uiCount, uint16 uiRows)
{
	SKernalCopyRows	sRows;

	if ((uiCount == 0) || (uiRows == 0))
	{
		return puiDest;
	}
	sRows.puiDest = puiDest;
	sRows.puiSource = gpuiVideoFill;
	sRows.uiDestStride = uiStride;
	sRows.uiSourceStride = 0;
	sRows.uiRows = uiRows;
	sRows.uiCount = uiCount;
	sRows.uiTransparent = KERNAL_COPY_OPAQUE;
	sRows.uiStart = 0;
	KernalShareRows(&sRows);
	return sRows.puiDest;
}


//////////////////////////////////////////////////////////////////////////
//
// uiRows rows of uiCount bytes from puiDest, a row the mode's width after
// the last, are uiValue: one run when the rows are the picture's whole
// width.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::FillRows(uint8* puiDest, uint8 uiValue, uint16 uiCount, uint16 uiRows)
{
	if (uiCount == muiWidth)
	{
		StartFill(uiValue, (uint32)uiCount * uiRows);
		Fill(puiDest, (uint32)uiCount * uiRows);
		return;
	}
	StartFill(uiValue, uiCount);
	if (KernalHasCopyBoard() && (uiCount <= VIDEO_FIXED_COUNT))
	{
		FillLines(puiDest, muiWidth, uiCount, uiRows);
		return;
	}
	for (; uiRows > 0; uiRows--)
	{
		Fill(puiDest, uiCount);
		puiDest += muiWidth;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A fill (KERNAL_BLIT_FILL): the blit's uiWidth by uiHeight pixels from
// (iX, iY) that are inside the clip rectangle are its uiImage's low byte,
// with the palette set; or with KERNAL_BLIT_DIRECT that and, their
// palette numbers, its high byte, with no palette number written by the
// board.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::BlitFill(const SKernalBlit* psBlit, const int32* paiClip)
{
	int32	iLeft;
	int32	iRight;
	int32	iTop;
	int32	iBottom;
	uint8*	puiDest;
	uint8	uiFlags;

	if (!gpuiVideoFill)
	{
		return KERNAL_DRIVER_FAILED;
	}
	iLeft = (psBlit->iX > paiClip[VIDEO_CLIP_LEFT]) ? psBlit->iX : paiClip[VIDEO_CLIP_LEFT];
	iRight = ((int32)psBlit->iX + psBlit->uiWidth < paiClip[VIDEO_CLIP_RIGHT]) ? (int32)psBlit->iX + psBlit->uiWidth : paiClip[VIDEO_CLIP_RIGHT];
	iTop = (psBlit->iY > paiClip[VIDEO_CLIP_TOP]) ? psBlit->iY : paiClip[VIDEO_CLIP_TOP];
	iBottom = ((int32)psBlit->iY + psBlit->uiHeight < paiClip[VIDEO_CLIP_BOTTOM]) ? (int32)psBlit->iY + psBlit->uiHeight : paiClip[VIDEO_CLIP_BOTTOM];
	if ((iLeft >= iRight) || (iTop >= iBottom))
	{
		return KERNAL_DRIVER_SUCCESS;
	}
	puiDest = (uint8*)(muiWindow + (uint32)iTop * muiWidth + (uint32)iLeft);
	if (!(psBlit->uiFlags & KERNAL_BLIT_DIRECT))
	{
		FillRows(puiDest, (uint8)psBlit->uiImage, (uint16)(iRight - iLeft), (uint16)(iBottom - iTop));
		return KERNAL_DRIVER_SUCCESS;
	}
	uiFlags = guiVideoFlags;
	WriteFlags((uint8)(uiFlags & ~VIDEO_FLAG_PALETTE_WRITE));
	FillRows(puiDest, (uint8)psBlit->uiImage, (uint16)(iRight - iLeft), (uint16)(iBottom - iTop));
	FillRows(puiDest + VIDEO_BOARD_FRAME_SIZE, (uint8)(psBlit->uiImage >> 8), (uint16)(iRight - iLeft), (uint16)(iBottom - iTop));
	KernalFinishCopies();
	WriteFlags(uiFlags);
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// KERNAL_BLIT_MEMORY: nothing drawn, but the blit's uiSize bytes of the
// running process's memory at uiSpans copied from its memory at uiImage,
// or with KERNAL_BLIT_FILL made uiImage's low byte.  A bank of the
// process's at a time: the boards' if there are any.  They can't reach a
// low bank.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::BlitMemory(const SKernalBlit* psBlit)
{
	uint8*	puiDest;
	uint8*	puiSource;
	uint32	uiDest;
	uint32	uiSource;
	uint32	uiLength;
	uint32	uiCount;
	uint32	uiInBank;
	bool	bFill;

	bFill = (psBlit->uiFlags & KERNAL_BLIT_FILL) != 0;
	uiDest = psBlit->uiSpans;
	uiSource = psBlit->uiImage;
	uiLength = psBlit->uiSize;
	if (bFill)
	{
		if (!gpuiVideoFill)
		{
			return KERNAL_DRIVER_FAILED;
		}
		StartFill((uint8)uiSource, uiLength);
	}
	while (uiLength > 0)
	{
		puiDest = KernalUserPointer(uiDest, &uiCount);
		if (!puiDest)
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		uiCount = (uiCount < uiLength) ? uiCount : uiLength;
		if (bFill)
		{
			Fill(puiDest, uiCount);
		}
		else
		{
			puiSource = KernalUserPointer(uiSource, &uiInBank);
			if (!puiSource)
			{
				return KERNAL_DRIVER_BAD_ARGUMENT;
			}
			uiCount = (uiCount < uiInBank) ? uiCount : uiInBank;
			uiCount = (uiCount < VIDEO_BLIT_MOST) ? uiCount : VIDEO_BLIT_MOST;
			KernalShareCopy(puiDest, puiSource, (uint16)uiCount, KERNAL_COPY_OPAQUE, uiLength > uiCount);
			uiSource += uiCount;
		}
		uiDest += uiCount;
		uiLength -= uiCount;
	}
	return KERNAL_DRIVER_SUCCESS;
}
