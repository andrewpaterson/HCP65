#include <string.h>
#include <stdlib.h>
#include "BaseLib/Logger.h"
#include "BaseLib/DiskFile.h"
#include "BaseLib/MemoryFile.h"
#include "BaseLib/FileBasic.h"
#include "SupportLib/FontDescription.h"
#include "WinHCP65Canvas.h"
#include "WinHCP65Font.h"
#include "StandardLib/Objects.h"


#define WIN_HCP65_FONT_GLYPH_NUMBERS	10
#define WIN_HCP65_FONT_GLYPH_BYTES		(1 + WIN_HCP65_FONT_KEY_MOST + 2 + WIN_HCP65_FONT_GLYPH_NUMBERS * 2)
#define WIN_HCP65_FONT_READ_MOST		0x4000	//Coverage is read so much at a time.


//////////////////////////////////////////////////////////////////////////
//
// Writes the font for the HCP65: its glyphs and its picture's opacity.
// False if it can't be written, a glyph's key is longer than
// WIN_HCP65_FONT_KEY_MOST or the picture has no opacity of a byte.
//
//////////////////////////////////////////////////////////////////////////
bool WinHCP65WriteFont(Ptr<CFont> pFont, const char* szFileName)
{
	CFileBasic					cFile;
	Ptr<CFontDescription>		pDescription;
	Ptr<CImage>					pImage;
	SIndexTreeMemoryIterator	sIterator;
	SGlyphDescription*			psGlyph;
	uint8						auiKey[WIN_HCP65_FONT_KEY_MOST + 1];
	size						uiKeyLength;
	size						uiNameLength;
	size						uiOpacity;
	size						uiStride;
	bool						bOpacity;
	bool						bResult;
	bool						bGlyph;
	size						uiGlyphs;
	uint8*						puiCoverage;
	const uint8*				puiPixel;
	lsize						uiPixels;
	lsize						i;

	if (pFont.IsNull())
	{
		return false;
	}
	pDescription = pFont->GetDescription();
	pImage = pFont->GetImage();
	uiNameLength = strlen(pDescription->GetFontName());
	if (pImage.IsNull() || (uiNameLength > WIN_HCP65_FONT_NAME_MOST))
	{
		return false;
	}

	uiOpacity = 0;
	bOpacity = WinHCP65ByteChannel(&pImage, IMAGE_OPACITY, &uiOpacity);
	if (!bOpacity)
	{
		return false;
	}

	cFile.Init(DiskFile(szFileName));
	if (!cFile.Open(EFM_Write_Create))
	{
		cFile.Kill();
		return false;
	}
	bResult = cFile.WriteData(WIN_HCP65_FONT_MAGIC, 4);
	bResult &= cFile.WriteInt8((uint8)uiNameLength);
	bResult &= cFile.WriteData(pDescription->GetFontName(), uiNameLength);
	bResult &= cFile.WriteInt16(pDescription->GetSpaceWidth());
	bResult &= cFile.WriteInt16(pDescription->GetAscent());
	bResult &= cFile.WriteInt16(pDescription->GetDescent());
	bResult &= cFile.WriteInt16((uint16)pImage->GetWidth());
	bResult &= cFile.WriteInt16((uint16)pImage->GetHeight());
	bResult &= cFile.WriteInt16((uint16)pDescription->NumGlyphs());

	uiGlyphs = 0;
	bGlyph = pDescription->StartIteration(&sIterator, auiKey, &uiKeyLength, WIN_HCP65_FONT_KEY_MOST + 1);
	while (bGlyph && bResult)
	{
		psGlyph = pDescription->GetGlyph(auiKey, uiKeyLength);
		if ((psGlyph == NULL) || (uiKeyLength > WIN_HCP65_FONT_KEY_MOST))
		{
			bResult = false;
			break;
		}
		memset(&auiKey[uiKeyLength], 0, WIN_HCP65_FONT_KEY_MOST - uiKeyLength);
		bResult &= cFile.WriteInt8((uint8)uiKeyLength);
		bResult &= cFile.WriteData(auiKey, WIN_HCP65_FONT_KEY_MOST);
		bResult &= cFile.WriteInt16(psGlyph->iStep);
		bResult &= cFile.WriteInt16((int16)psGlyph->cSubImage.mcImageRect.GetLeft());
		bResult &= cFile.WriteInt16((int16)psGlyph->cSubImage.mcImageRect.GetTop());
		bResult &= cFile.WriteInt16((int16)psGlyph->cSubImage.mcImageRect.GetWidth());
		bResult &= cFile.WriteInt16((int16)psGlyph->cSubImage.mcImageRect.GetHeight());
		bResult &= cFile.WriteInt16((int16)psGlyph->cSubImage.msOffsetTopLeft.x);
		bResult &= cFile.WriteInt16((int16)psGlyph->cSubImage.msOffsetTopLeft.y);
		bResult &= cFile.WriteInt16((int16)psGlyph->cSubImage.msOffsetBottomRight.x);
		bResult &= cFile.WriteInt16((int16)psGlyph->cSubImage.msOffsetBottomRight.y);
		bResult &= cFile.WriteInt16((int16)psGlyph->cSubImage.msAlignment.x);
		bResult &= cFile.WriteInt16((int16)psGlyph->cSubImage.msAlignment.y);
		uiGlyphs++;
		bGlyph = pDescription->Iterate(&sIterator, auiKey, &uiKeyLength, WIN_HCP65_FONT_KEY_MOST + 1);
	}
	bResult = bResult && (uiGlyphs == pDescription->NumGlyphs());

	if (bResult)
	{
		uiStride = pImage->GetPixelByteStride();
		uiPixels = (lsize)pImage->GetWidth() * pImage->GetHeight();
		puiCoverage = (uint8*)malloc((size_t)uiPixels);
		puiPixel = (const uint8*)pImage->GetData();
		for (i = 0; i < uiPixels; i++)
		{
			puiCoverage[i] = puiPixel[uiOpacity];
			puiPixel += uiStride;
		}
		bResult = cFile.WriteData(puiCoverage, uiPixels);
		free(puiCoverage);
	}
	bResult &= cFile.Close();
	cFile.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a glyph's rectangle (left, top, width, height) is inside the
// font's picture, uiWidth by uiHeight.
//
//////////////////////////////////////////////////////////////////////////
static bool WinHCP65FontRectangleInside(int16* ai, uint16 uiWidth, uint16 uiHeight)
{
	return (ai[0] >= 0) && (ai[1] >= 0) && (ai[2] >= 0) && (ai[3] >= 0) && ((int32)ai[0] + ai[2] <= (int32)uiWidth) && ((int32)ai[1] + ai[3] <= (int32)uiHeight);
}


//////////////////////////////////////////////////////////////////////////
//
// The font WinHCP65WriteFont wrote, in sColour's red, green and blue (its
// alpha is ignored: the coverage is the opacity).  NULL if the file can't
// be read or isn't one.
//
//////////////////////////////////////////////////////////////////////////
Ptr<CFont> WinHCP65ReadFont(const char* szFileName, ARGB32 sColour)
{
	CFileBasic				cDisk;
	CFileBasic				cFile;
	Ptr<CFontDescription>	pDescription;
	Ptr<CImage>				pImage;
	CSubImage				cSubImage;
	char					acMagic[4];
	char					szName[WIN_HCP65_FONT_NAME_MOST + 1];
	uint8					uiNameLength;
	int16					iSpaceWidth;
	int16					iAscent;
	int16					iDescent;
	uint16					uiWidth;
	uint16					uiHeight;
	uint16					uiGlyphs;
	uint8*					puiGlyphs;
	uint8*					puiCoverage;
	uint8*					puiPixel;
	uint8					uiRed;
	uint8					uiGreen;
	uint8					uiBlue;
	uint8					uiKeyLength;
	uint8					auiKey[WIN_HCP65_FONT_KEY_MOST];
	int16					iStep;
	int16					ai[WIN_HCP65_FONT_GLYPH_NUMBERS];
	lsize					uiGlyphBytes;
	lsize					uiPixels;
	lsize					uiDone;
	size					uiPart;
	size					i;
	bool					bResult;

	cDisk.Init(DiskFile(szFileName));
	if (!cDisk.Open(EFM_Read))
	{
		cDisk.Kill();
		gcLogger.Error2(__METHOD__, " The font's file [", szFileName, "] can't be opened.", NULL);
		return NULL;
	}

	uiNameLength = 0;
	uiWidth = 0;
	uiHeight = 0;
	uiGlyphs = 0;
	bResult = cDisk.ReadData(acMagic, 4) && (memcmp(acMagic, WIN_HCP65_FONT_MAGIC, 4) == 0);
	bResult = bResult && cDisk.ReadInt8(&uiNameLength) && cDisk.ReadData(szName, uiNameLength);
	szName[uiNameLength] = '\0';
	bResult = bResult && cDisk.ReadInt16(&iSpaceWidth) && cDisk.ReadInt16(&iAscent) && cDisk.ReadInt16(&iDescent);
	bResult = bResult && cDisk.ReadInt16(&uiWidth) && cDisk.ReadInt16(&uiHeight) && cDisk.ReadInt16(&uiGlyphs) && (uiWidth != 0) && (uiHeight != 0);

	//The glyphs all at once, then the coverage a part at a time, each byte a pixel of the font's picture: its
	//opacity, then the colour (white as SupportLib's FontReader makes one).  The glyphs' bytes can pass 64KB (past 2,114 glyphs),
	//so they are an lsize, which malloc takes as malloc32's on the W65C816.
	puiGlyphs = NULL;
	puiCoverage = NULL;
	uiGlyphBytes = (lsize)uiGlyphs * WIN_HCP65_FONT_GLYPH_BYTES;
	if (bResult)
	{
		puiGlyphs = (uint8*)malloc(uiGlyphBytes + 1);
		puiCoverage = (uint8*)malloc(WIN_HCP65_FONT_READ_MOST);
		bResult = (puiGlyphs != NULL) && (puiCoverage != NULL) && cDisk.ReadData(puiGlyphs, uiGlyphBytes);
	}
	if (bResult)
	{
		pImage = OTMalloc<CImage>(uiWidth, uiHeight, PT_uint8, IMAGE_OPACITY, IMAGE_DIFFUSE_RED, IMAGE_DIFFUSE_GREEN, IMAGE_DIFFUSE_BLUE, CHANNEL_STOP);
		bResult = pImage.IsNotNull() && (pImage->GetData() != NULL);
	}
	if (bResult)
	{
		puiPixel = (uint8*)pImage->GetData();
		uiRed = Get8BitRedColour(sColour);
		uiGreen = Get8BitGreenColour(sColour);
		uiBlue = Get8BitBlueColour(sColour);
		uiPixels = (lsize)uiWidth * uiHeight;
		for (uiDone = 0; bResult && (uiDone < uiPixels); uiDone += uiPart)
		{
			uiPart = ((uiPixels - uiDone) > WIN_HCP65_FONT_READ_MOST) ? WIN_HCP65_FONT_READ_MOST : (size)(uiPixels - uiDone);
			bResult = cDisk.ReadData(puiCoverage, uiPart);
			for (i = 0; i < uiPart; i++)
			{
				puiPixel[0] = puiCoverage[i];
				puiPixel[1] = uiRed;
				puiPixel[2] = uiGreen;
				puiPixel[3] = uiBlue;
				puiPixel += 4;
			}
		}
	}
	cDisk.Close();
	cDisk.Kill();
	if (puiCoverage)
	{
		free(puiCoverage);
	}
	if (!bResult)
	{
		if (puiGlyphs)
		{
			free(puiGlyphs);
		}
		gcLogger.Error2(__METHOD__, " The font's file [", szFileName, "] isn't a font's.", NULL);
		return NULL;
	}

	pDescription = OTMalloc<CFontDescription>(szName, iSpaceWidth, iAscent, iDescent, (int32)uiWidth, (int32)uiHeight);
	cFile.Init(MemoryFile(puiGlyphs, uiGlyphBytes));
	cFile.Open(EFM_Read);
	for (i = 0; bResult && (i < uiGlyphs); i++)
	{
		bResult = cFile.ReadInt8(&uiKeyLength) && cFile.ReadData(auiKey, WIN_HCP65_FONT_KEY_MOST) && cFile.ReadInt16(&iStep) &&
			cFile.ReadData(ai, sizeof(ai)) && (uiKeyLength <= WIN_HCP65_FONT_KEY_MOST) && WinHCP65FontRectangleInside(ai, uiWidth, uiHeight);
		if (bResult)
		{
			cSubImage.Init(ai[0], ai[1], ai[0] + ai[2], ai[1] + ai[3], ai[4], ai[5], ai[6], ai[7]);
			cSubImage.msAlignment.Init(ai[8], ai[9]);
			pDescription->PutGlyph(auiKey, uiKeyLength, &cSubImage, iStep);
		}
	}
	cFile.Close();
	cFile.Kill();
	free(puiGlyphs);
	if (!bResult)
	{
		gcLogger.Error2(__METHOD__, " The font's file [", szFileName, "] has a glyph that isn't one.", NULL);
		return NULL;
	}
	return OTMalloc<CFont>(pDescription, pImage);
}
