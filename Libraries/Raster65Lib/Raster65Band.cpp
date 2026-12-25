#include <string.h>
#include "Raster65.h"


//The band's tables, the pixel coprocessor's (Raster65.h).
uint16	gauiRaster65Depth[RASTER65_BAND_PIXELS];
uint8	gauiRaster65BandIndices[RASTER65_BAND_PIXELS];
uint8	gauiRaster65BandPalettes[RASTER65_BAND_PIXELS];
uint8	gauiRaster65TextureRed[RASTER65_TEXELS];
uint8	gauiRaster65TextureGreen[RASTER65_TEXELS];
uint8	gauiRaster65TextureBlue[RASTER65_TEXELS];
uint16	gauiRaster65Reciprocals[RASTER65_RECIPROCALS];
uint16	gauiRaster65StepReciprocals[RASTER65_RECIPROCALS];
uint16	gauiRaster65LightRed[RASTER65_LIGHT_ENTRIES];
uint16	gauiRaster65LightGreen[RASTER65_LIGHT_ENTRIES];
uint16	gauiRaster65LightBlue[RASTER65_LIGHT_ENTRIES];
int16	giRaster65BandRowTop;
uint16	guiRaster65BandRows;
uint16	guiRaster65BandLeft;
uint16	guiRaster65BandRight;
uint16	guiRaster65BandCount;
uint16	guiRaster65BandListOffset;
SRaster65Clear	gsRaster65Clear;


//////////////////////////////////////////////////////////////////////////
//
// How much more one depth, texture position or light is than another.  They
// are unsigned, so the difference is cut to a signed 16 bits, as the W65C816's
// 16 bit int leaves it: a PC's int would keep more of it.
//
//////////////////////////////////////////////////////////////////////////
static int16 Raster65Difference(uint16 uiTo, uint16 uiFrom)
{
	return (int16)(uiTo - uiFrom);
}


//////////////////////////////////////////////////////////////////////////
//
// A value part of the way from one to another: uiFraction of 65536.
//
//////////////////////////////////////////////////////////////////////////
static int16 Raster65Part(int16 iFrom, int16 iTo, uint16 uiFraction)
{
	return (int16)(iFrom + (int16)(((int32)(int16)(iTo - iFrom) * (int32)uiFraction) >> 16));
}


//////////////////////////////////////////////////////////////////////////
//
// Raster65Part with the top 8 bits of the fraction.
//
//////////////////////////////////////////////////////////////////////////
static int16 Raster65Part8(int16 iFrom, int16 iTo, uint16 uiFraction)
{
	return (int16)(iFrom + (int16)(((int32)(int16)(iTo - iFrom) * (int32)(uiFraction >> 8)) >> 8));
}


//////////////////////////////////////////////////////////////////////////
//
// How far along an edge a row's centre is: 0 to 65535 of 65536.
//
//////////////////////////////////////////////////////////////////////////
static uint16 Raster65Along(int16 iCentre, int16 iStart, uint16 uiReciprocal)
{
	uint32	uiAlong;

	uiAlong = (uint32)(uint16)(iCentre - iStart) * uiReciprocal;
	if (uiAlong > 65535)
	{
		uiAlong = 65535;
	}
	return (uint16)uiAlong;
}


//////////////////////////////////////////////////////////////////////////
//
// A span's pixels: each nearer than the band's depth there takes the
// texel at its UV, lit at its level: the colour's low byte in the
// indices' plane and its high byte in the palette numbers'.
//
//////////////////////////////////////////////////////////////////////////
static void Raster65Span(uint16 uiPixel, int16 iCount, int16 iDirection, int32 iZ, int32 iZAcross, uint16 uiU, uint16 uiV, uint16 uiS, int16 iUAcross, int16 iVAcross, int16 iSAcross)
{
	uint16	uiDepth;
	uint16	uiTexel;
	uint16	uiLevel;
	uint16	uiColour;

	for (; iCount > 0; iCount--)
	{
		uiDepth = (uint16)(iZ >> 16);
		if (uiDepth < gauiRaster65Depth[uiPixel])
		{
			gauiRaster65Depth[uiPixel] = uiDepth;
			uiTexel = (uint16)((uiV & 0xFF00) | (uiU >> 8));
			uiLevel = (uint16)((uiS >> 6) & 0x03E0);
			uiColour = (uint16)(gauiRaster65LightRed[uiLevel + gauiRaster65TextureRed[uiTexel]] |
								gauiRaster65LightGreen[uiLevel + gauiRaster65TextureGreen[uiTexel]] |
								gauiRaster65LightBlue[uiLevel + gauiRaster65TextureBlue[uiTexel]]);
			gauiRaster65BandIndices[uiPixel] = (uint8)uiColour;
			gauiRaster65BandPalettes[uiPixel] = (uint8)(uiColour >> 8);
		}
		uiPixel = (uint16)(uiPixel + iDirection);
		iZ += iZAcross;
		uiU = (uint16)(uiU + iUAcross);
		uiV = (uint16)(uiV + iVAcross);
		uiS = (uint16)(uiS + iSAcross);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Where the depths were last cleared is where the last band was drawn:
// the only colours that aren't black, as they all were to start with.
//
//////////////////////////////////////////////////////////////////////////
void Raster65FindClear(void)
{
	uint16	uiLeft;
	uint16	uiStrips;
	uint16	uiLast;
	uint16	uiLastEnd;
	uint16	uiEnd;

	uiLeft = (uint16)(guiRaster65BandLeft / RASTER65_CLEAR_COLUMNS);
	uiEnd = (uint16)((guiRaster65BandRight + RASTER65_CLEAR_COLUMNS - 1) / RASTER65_CLEAR_COLUMNS);
	uiStrips = (uint16)(uiEnd - uiLeft);
	uiLast = (uint16)(gsRaster65Clear.uiDepthLeft / RASTER65_CLEAR_COLUMNS);
	uiLastEnd = (uint16)(uiLast + gsRaster65Clear.uiDepthStrips);

	gsRaster65Clear.uiColourRows = (guiRaster65BandRows > gsRaster65Clear.uiDepthRows) ? guiRaster65BandRows : gsRaster65Clear.uiDepthRows;
	gsRaster65Clear.uiDepthLeft = (uint16)(uiLeft * RASTER65_CLEAR_COLUMNS);
	gsRaster65Clear.uiDepthStrips = uiStrips;
	gsRaster65Clear.uiDepthRows = guiRaster65BandRows;
	if (uiLastEnd != uiLast)
	{
		uiEnd = ((uiStrips == 0) || (uiLastEnd > uiEnd)) ? uiLastEnd : uiEnd;
		uiLeft = ((uiStrips == 0) || (uiLast < uiLeft)) ? uiLast : uiLeft;
	}
	gsRaster65Clear.uiColourLeft = (uint16)(uiLeft * RASTER65_CLEAR_COLUMNS);
	gsRaster65Clear.uiColourStrips = (uint16)(uiEnd - uiLeft);
}


//////////////////////////////////////////////////////////////////////////
//
// What Raster65FindClear found: the depths as far as can be, and the
// colours black.
//
//////////////////////////////////////////////////////////////////////////
void Raster65ClearBand(void)
{
	uint16	uiRow;
	uint16	uiPixel;
	size	uiPixels;

	uiPixel = gsRaster65Clear.uiDepthLeft;
	uiPixels = (size)gsRaster65Clear.uiDepthStrips * RASTER65_CLEAR_COLUMNS;
	for (uiRow = 0; uiRow < gsRaster65Clear.uiDepthRows; uiRow++)
	{
		memset(&gauiRaster65Depth[uiPixel], 0xFF, uiPixels * sizeof(uint16));
		uiPixel = (uint16)(uiPixel + RASTER65_WIDTH);
	}

	uiPixel = gsRaster65Clear.uiColourLeft;
	uiPixels = (size)gsRaster65Clear.uiColourStrips * RASTER65_CLEAR_COLUMNS;
	for (uiRow = 0; uiRow < gsRaster65Clear.uiColourRows; uiRow++)
	{
		memset(&gauiRaster65BandIndices[uiPixel], 0, uiPixels);
		memset(&gauiRaster65BandPalettes[uiPixel], 0, uiPixels);
		uiPixel = (uint16)(uiPixel + RASTER65_WIDTH);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A band's triangles, set up and filled, as Raster65Band.asm does it.
// The long edge (top to bottom) carries x, depth, UV and light down the
// rows, and a span is drawn from it towards the other edge, so the steps
// across are the same whichever side it is.  A step is one multiply by a
// reciprocal of 16 over the distance; the long edge's values level with
// the middle corner are found with an 8 bit fraction; a triangle whose
// first row is within a row of its top corner starts with that corner's
// depth, UV and light.  The band is cleared already.
//
//////////////////////////////////////////////////////////////////////////
//noinspection DuplicatedCode: the drawing loop, whose edges are worked out in it so that it calls nothing.
void Raster65Band(void)
{
	uint16*				puiList;
	uint16*				puiTriangle;
	SRaster65Vertex*	psTop;
	SRaster65Vertex*	psMiddle;
	SRaster65Vertex*	psBottom;
	SRaster65Vertex*	psSwap;
	SRaster65Vertex*	psFrom;
	SRaster65Vertex*	psTo;
	uint16				uiTriangle;
	int16				iRowTop;
	int16				iRowEnd;
	int16				iFirst;
	int16				iLast;
	int16				iRow;
	int16				iHalfLast;
	int16				iCentre;
	int16				iDY;
	int16				iWidth;
	int16				iDirection;
	uint16				uiReciprocal;
	uint16				uiAlong;
	uint16				uiAcross;
	uint16				uiStep;
	int32				iLongX;
	int32				iLongXStep;
	int32				iShortX;
	int32				iShortXStep;
	int32				iZ;
	int32				iZStep;
	int32				iZAcross;
	uint16				uiU;
	uint16				uiV;
	uint16				uiS;
	int16				iUStep;
	int16				iVStep;
	int16				iSStep;
	int16				iUAcross;
	int16				iVAcross;
	int16				iSAcross;
	int16				iColumn;
	int16				iEnd;
	int16				iCount;
	uint16				uiRowPixel;
	uint16				uiHalf;

	iRowTop = giRaster65BandRowTop;
	iRowEnd = (int16)(iRowTop + guiRaster65BandRows - 1);
	puiList = &gauiRaster65BandTriangles[guiRaster65BandListOffset / sizeof(uint16)];
	for (uiTriangle = 0; uiTriangle < guiRaster65BandCount; uiTriangle++)
	{
		puiTriangle = &gauiRaster65Triangles[puiList[uiTriangle] * 3];
		psTop = &gasRaster65Screen[puiTriangle[0]];
		psMiddle = &gasRaster65Screen[puiTriangle[1]];
		psBottom = &gasRaster65Screen[puiTriangle[2]];
		if (psMiddle->y < psTop->y) { psSwap = psTop; psTop = psMiddle; psMiddle = psSwap; }
		if (psBottom->y < psTop->y) { psSwap = psTop; psTop = psBottom; psBottom = psSwap; }
		if (psBottom->y < psMiddle->y) { psSwap = psMiddle; psMiddle = psBottom; psBottom = psSwap; }

		iFirst = Raster65FirstCentre(psTop->y);
		iLast = (int16)(Raster65FirstCentre(psBottom->y) - 1);
		if (iFirst < iRowTop) iFirst = iRowTop;
		if (iLast > iRowEnd) iLast = iRowEnd;
		if (iLast < iFirst)
		{
			continue;
		}

		//Across: from the long edge, level with the middle corner, to the middle corner.
		iDY = (int16)(psBottom->y - psTop->y);
		uiReciprocal = gauiRaster65Reciprocals[iDY];
		uiAlong = Raster65Along(psMiddle->y, psTop->y, uiReciprocal);
		iWidth = (int16)(psMiddle->x - Raster65Part(psTop->x, psBottom->x, uiAlong));
		iDirection = 1;
		if (iWidth < 0)
		{
			iWidth = (int16)-iWidth;
			iDirection = -1;
		}
		if (iWidth >= 16)
		{
			uiAcross = gauiRaster65StepReciprocals[iWidth];
			iZAcross = (int32)Raster65Difference(psMiddle->z, (uint16)Raster65Part8((int16)psTop->z, (int16)psBottom->z, uiAlong)) * (int32)uiAcross;
			iUAcross = (int16)(((int32)Raster65Difference(psMiddle->u, (uint16)Raster65Part8((int16)psTop->u, (int16)psBottom->u, uiAlong)) * (int32)uiAcross) >> 16);
			iVAcross = (int16)(((int32)Raster65Difference(psMiddle->v, (uint16)Raster65Part8((int16)psTop->v, (int16)psBottom->v, uiAlong)) * (int32)uiAcross) >> 16);
			iSAcross = (int16)(((int32)Raster65Difference(psMiddle->s, (uint16)Raster65Part8((int16)psTop->s, (int16)psBottom->s, uiAlong)) * (int32)uiAcross) >> 16);
		}
		else
		{
			iZAcross = 0;
			iUAcross = 0;
			iVAcross = 0;
			iSAcross = 0;
		}

		//Down the long edge, from the first row's centre.
		iCentre = (int16)((iFirst << 4) + 8);
		uiAlong = Raster65Along(iCentre, psTop->y, uiReciprocal);
		iLongX = (int32)Raster65Part(psTop->x, psBottom->x, uiAlong) << 16;
		if ((uint16)(iCentre - psTop->y) <= 16)
		{
			iZ = (int32)psTop->z << 16;
			uiU = psTop->u;
			uiV = psTop->v;
			uiS = psTop->s;
		}
		else
		{
			iZ = (int32)(uint16)Raster65Part((int16)psTop->z, (int16)psBottom->z, uiAlong) << 16;
			uiU = (uint16)Raster65Part((int16)psTop->u, (int16)psBottom->u, uiAlong);
			uiV = (uint16)Raster65Part((int16)psTop->v, (int16)psBottom->v, uiAlong);
			uiS = (uint16)Raster65Part((int16)psTop->s, (int16)psBottom->s, uiAlong);
		}
		if (iDY >= 16)
		{
			uiStep = gauiRaster65StepReciprocals[iDY];
			iLongXStep = (int32)(psBottom->x - psTop->x) * (int32)uiStep;
			iZStep = (int32)Raster65Difference(psBottom->z, psTop->z) * (int32)uiStep;
			iUStep = (int16)(((int32)Raster65Difference(psBottom->u, psTop->u) * (int32)uiStep) >> 16);
			iVStep = (int16)(((int32)Raster65Difference(psBottom->v, psTop->v) * (int32)uiStep) >> 16);
			iSStep = (int16)(((int32)Raster65Difference(psBottom->s, psTop->s) * (int32)uiStep) >> 16);
		}
		else
		{
			iLongXStep = 0;
			iZStep = 0;
			iUStep = 0;
			iVStep = 0;
			iSStep = 0;
		}

		iRow = iFirst;
		uiRowPixel = (uint16)((iFirst - iRowTop) * RASTER65_WIDTH);
		for (uiHalf = 0; uiHalf < 2; uiHalf++)
		{
			//The other edge: top to middle, then middle to bottom.
			if (uiHalf == 0)
			{
				psFrom = psTop;
				psTo = psMiddle;
			}
			else
			{
				psFrom = psMiddle;
				psTo = psBottom;
			}
			iHalfLast = (int16)(Raster65FirstCentre(psTo->y) - 1);
			if (iHalfLast > iLast) iHalfLast = iLast;
			if (iHalfLast < iRow)
			{
				continue;
			}
			iDY = (int16)(psTo->y - psFrom->y);
			uiReciprocal = gauiRaster65Reciprocals[iDY];
			iCentre = (int16)((iRow << 4) + 8);
			iShortX = (int32)Raster65Part(psFrom->x, psTo->x, Raster65Along(iCentre, psFrom->y, uiReciprocal)) << 16;
			iShortXStep = (iDY >= 16) ? ((int32)(psTo->x - psFrom->x) * (int32)gauiRaster65StepReciprocals[iDY]) : 0;

			for (; iRow <= iHalfLast; iRow++)
			{
				if (iDirection > 0)
				{
					iColumn = Raster65FirstCentre((int16)(iLongX >> 16));
					iEnd = (int16)(Raster65FirstCentre((int16)(iShortX >> 16)) - 1);
					iCount = (int16)(iEnd - iColumn + 1);
				}
				else
				{
					iColumn = (int16)(Raster65FirstCentre((int16)(iLongX >> 16)) - 1);
					iEnd = Raster65FirstCentre((int16)(iShortX >> 16));
					iCount = (int16)(iColumn - iEnd + 1);
				}
				if (iCount > 0)
				{
					Raster65Span((uint16)(uiRowPixel + iColumn), iCount, iDirection, iZ, iZAcross, uiU, uiV, uiS, iUAcross, iVAcross, iSAcross);
				}
				uiRowPixel += RASTER65_WIDTH;
				iLongX += iLongXStep;
				iShortX += iShortXStep;
				iZ += iZStep;
				uiU = (uint16)(uiU + iUStep);
				uiV = (uint16)(uiV + iVStep);
				uiS = (uint16)(uiS + iSStep);
			}
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The band's reciprocals: of a height in subpixels, 65536 over it, and of
// a step, 16 times that; and the light tables, a level (0 to 31) by a
// texel's 5 bit channel giving the channel lit, in its place in a direct
// colour pixel: red in bits 0 to 4, green 5 to 9, blue (28 levels) plus 4
// in 10 to 14.
//
//////////////////////////////////////////////////////////////////////////
void Raster65MakePixelTables(void)
{
	uint32	uiReciprocal;
	uint16	uiLevel;
	uint16	uiChannel;
	uint16	uiLit;
	uint16	uiBlue;
	uint16	i;

	gauiRaster65Reciprocals[0] = 0;
	gauiRaster65StepReciprocals[0] = 0;
	for (i = 1; i < RASTER65_RECIPROCALS; i++)
	{
		uiReciprocal = 65536UL / i;
		gauiRaster65Reciprocals[i] = (uint16)((uiReciprocal > 65535) ? 65535 : uiReciprocal);
		uiReciprocal = (65536UL * 16) / i;
		gauiRaster65StepReciprocals[i] = (uint16)((uiReciprocal > 65535) ? 65535 : uiReciprocal);
	}

	for (uiLevel = 0; uiLevel < RASTER65_LIGHT_LEVELS; uiLevel++)
	{
		for (uiChannel = 0; uiChannel < 32; uiChannel++)
		{
			uiLit = (uint16)((uiChannel * uiLevel * 2 + 31) / 62);
			uiBlue = (uint16)((uiChannel * uiLevel * 27 * 2 + 961) / (961 * 2));
			gauiRaster65LightRed[uiLevel * 32 + uiChannel] = uiLit;
			gauiRaster65LightGreen[uiLevel * 32 + uiChannel] = (uint16)(uiLit << 5);
			gauiRaster65LightBlue[uiLevel * 32 + uiChannel] = (uint16)((uiBlue + 4) << 10);
		}
	}
}
