#include <string.h>
#include "Raster65.h"


//The bin's: the division of the screen it makes (Raster65.h), and what it makes it from.  A triangle drawn is its number
//and its first and last rows; a row's costs are RASTER65_COST_*'s, those of the triangles' rows kept as how much more a
//row's are than the row before's, so that a triangle changes two of them however many rows it has.
SRaster65Bands	gsRaster65Bands;
static uint16	gauiRaster65Drawn[RASTER65_MAX_TRIANGLES];
static uint8	gauiRaster65DrawnFirst[RASTER65_MAX_TRIANGLES];
static uint8	gauiRaster65DrawnLast[RASTER65_MAX_TRIANGLES];
static uint16	gauiRaster65RowTriangles[RASTER65_HEIGHT];		//The triangles whose set-up the row is charged.
static uint32	gauiRaster65RowSteps[RASTER65_HEIGHT + 1];
static uint32	gauiRaster65RowCosts[RASTER65_HEIGHT];


//////////////////////////////////////////////////////////////////////////
//
// Whether a corner is one a band can draw: on the screen, not too near
// and in front of the eye.  A triangle with a corner that isn't is left
// out, not clipped.
//
//////////////////////////////////////////////////////////////////////////
static bool Raster65Drawable(SRaster65Vertex* psVertex)
{
	return (psVertex->x >= 0) && (psVertex->x < RASTER65_WIDTH * RASTER65_SUBPIXELS) &&
		   (psVertex->y >= 0) && (psVertex->y < RASTER65_HEIGHT * RASTER65_SUBPIXELS) &&
		   (psVertex->z >= RASTER65_NEAREST) && (psVertex->z <= RASTER65_FARTHEST);
}


//////////////////////////////////////////////////////////////////////////
//
// The triangles drawn, in order: each that faces the eye (the cross product
// of its edges negative, with y down), has every corner drawable and
// covers a row's centre.  Its set-up is charged to its middle row, and to
// each of its rows the row and half its width of pixels: what a triangle as
// wide has on average.  The rows and columns they cover go in
// gsRaster65Bands: its first and last edges, and uiLeft and uiRight, a
// column more each way, as the band's steps across a span are rounded.
// Returns how many.
//
//////////////////////////////////////////////////////////////////////////
static uint16 Raster65FindDrawn(void)
{
	uint16*				puiTriangle;
	SRaster65Vertex*	psA;
	SRaster65Vertex*	psB;
	SRaster65Vertex*	psC;
	uint16				i;
	uint16				uiDrawn;
	uint16				uiCost;
	int32				iArea;
	int16				iMin;
	int16				iMax;
	int16				iFirst;
	int16				iLast;
	int16				iTop;
	int16				iEnd;
	int16				iLeft;
	int16				iRight;

	uiDrawn = 0;
	iTop = RASTER65_HEIGHT;
	iEnd = 0;
	iLeft = RASTER65_WIDTH * RASTER65_SUBPIXELS;
	iRight = 0;
	puiTriangle = gauiRaster65Triangles;
	for (i = 0; i < guiRaster65NumTriangles; i++)
	{
		psA = &gasRaster65Screen[puiTriangle[0]];
		psB = &gasRaster65Screen[puiTriangle[1]];
		psC = &gasRaster65Screen[puiTriangle[2]];
		puiTriangle += 3;
		if (!Raster65Drawable(psA) || !Raster65Drawable(psB) || !Raster65Drawable(psC))
		{
			continue;
		}
		iArea = (int32)(int16)(psB->x - psA->x) * (int16)(psC->y - psA->y) - (int32)(int16)(psC->x - psA->x) * (int16)(psB->y - psA->y);
		if (iArea >= 0)
		{
			continue;
		}
		iMin = psA->y;
		iMax = psA->y;
		if (psB->y < iMin) iMin = psB->y;
		if (psB->y > iMax) iMax = psB->y;
		if (psC->y < iMin) iMin = psC->y;
		if (psC->y > iMax) iMax = psC->y;
		iFirst = Raster65FirstCentre(iMin);
		iLast = (int16)(Raster65FirstCentre(iMax) - 1);
		if (iLast < iFirst)
		{
			continue;
		}

		gauiRaster65Drawn[uiDrawn] = i;
		gauiRaster65DrawnFirst[uiDrawn] = (uint8)iFirst;
		gauiRaster65DrawnLast[uiDrawn] = (uint8)iLast;
		uiDrawn++;
		if (iFirst < iTop) iTop = iFirst;
		if (iLast >= iEnd) iEnd = (int16)(iLast + 1);

		iMin = psA->x;
		iMax = psA->x;
		if (psB->x < iMin) iMin = psB->x;
		if (psB->x > iMax) iMax = psB->x;
		if (psC->x < iMin) iMin = psC->x;
		if (psC->x > iMax) iMax = psC->x;
		if (iMin < iLeft) iLeft = iMin;
		if (iMax > iRight) iRight = iMax;
		uiCost = (uint16)(RASTER65_COST_ROW + (((uint16)(iMax - iMin) * RASTER65_COST_PIXEL) >> 5));
		gauiRaster65RowTriangles[(uint16)(iFirst + iLast) >> 1]++;
		gauiRaster65RowSteps[iFirst] += uiCost;
		gauiRaster65RowSteps[iLast + 1] -= uiCost;
	}

	if (uiDrawn == 0)
	{
		iTop = 0;
		iLeft = 0;
		iRight = 0;
	}
	else
	{
		iLeft = (int16)(Raster65FirstCentre(iLeft) - 1);
		iLeft = (iLeft > 0) ? iLeft : 0;
		iRight = (int16)(Raster65FirstCentre(iRight) + 1);
		iRight = (iRight < RASTER65_WIDTH) ? iRight : RASTER65_WIDTH;
	}
	gsRaster65Bands.auiRows[0] = (uint16)iTop;
	gsRaster65Bands.auiRows[RASTER65_BANDS] = (uint16)iEnd;
	gsRaster65Bands.uiLeft = (uint16)iLeft;
	gsRaster65Bands.uiRight = (uint16)iRight;
	return uiDrawn;
}


//////////////////////////////////////////////////////////////////////////
//
// The rows covered divided so that each band's cost about as much: a band
// ends at the first row by which its share of the whole has been reached,
// but none has more than RASTER65_BAND_ROWS.
//
//////////////////////////////////////////////////////////////////////////
static void Raster65DivideRows(void)
{
	uint16	uiRow;
	uint16	uiEnd;
	uint16	uiBand;
	uint16	uiLeast;
	uint16	uiMost;
	uint32	uiRowCost;
	uint32	uiCost;
	uint32	uiTotal;

	uiEnd = gsRaster65Bands.auiRows[RASTER65_BANDS];
	uiTotal = 0;
	uiRowCost = RASTER65_COST_CLEAR;
	for (uiRow = gsRaster65Bands.auiRows[0]; uiRow < uiEnd; uiRow++)
	{
		uiRowCost += gauiRaster65RowSteps[uiRow];
		uiCost = uiRowCost;
		if (gauiRaster65RowTriangles[uiRow] != 0)
		{
			uiCost += (uint32)gauiRaster65RowTriangles[uiRow] * RASTER65_COST_TRIANGLE;
		}
		gauiRaster65RowCosts[uiRow] = uiCost;
		uiTotal += uiCost;
	}

	uiCost = 0;
	uiRow = gsRaster65Bands.auiRows[0];
	for (uiBand = 1; uiBand < RASTER65_BANDS; uiBand++)
	{
		uiMost = (uint16)(uiRow + RASTER65_BAND_ROWS);
		uiLeast = ((RASTER65_BANDS - uiBand) * RASTER65_BAND_ROWS < uiEnd) ? (uint16)(uiEnd - (RASTER65_BANDS - uiBand) * RASTER65_BAND_ROWS) : 0;
		while ((uiRow < uiEnd) && (uiRow < uiMost) && ((uiRow < uiLeast) || (uiCost * RASTER65_BANDS < uiTotal * uiBand)))
		{
			uiCost += gauiRaster65RowCosts[uiRow];
			uiRow++;
		}
		gsRaster65Bands.auiRows[uiBand] = uiRow;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The triangles drawn, the screen divided for them, and each band's list:
// those with rows in it, in order.
//
//////////////////////////////////////////////////////////////////////////
void Raster65Bin(void)
{
	uint16*	puiList;
	uint16	uiDrawn;
	uint16	uiBand;
	uint16	uiTop;
	uint16	uiEnd;
	uint16	uiCount;
	uint16	i;

	memset(gauiRaster65RowTriangles, 0, sizeof(gauiRaster65RowTriangles));
	memset(gauiRaster65RowSteps, 0, sizeof(gauiRaster65RowSteps));
	uiDrawn = Raster65FindDrawn();
	Raster65DivideRows();

	puiList = gauiRaster65BandTriangles;
	for (uiBand = 0; uiBand < RASTER65_BANDS; uiBand++)
	{
		uiTop = gsRaster65Bands.auiRows[uiBand];
		uiEnd = gsRaster65Bands.auiRows[uiBand + 1];
		uiCount = 0;
		for (i = 0; i < uiDrawn; i++)
		{
			if ((gauiRaster65DrawnFirst[i] < uiEnd) && (gauiRaster65DrawnLast[i] >= uiTop))
			{
				*puiList = gauiRaster65Drawn[i];
				puiList++;
				uiCount++;
			}
		}
		gsRaster65Bands.auiCounts[uiBand] = uiCount;
	}
}
