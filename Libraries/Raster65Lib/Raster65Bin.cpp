#include <string.h>
#include "Raster65.h"


//The bin's: the division of the screen it makes (Raster65.h), and what it makes it from.  A triangle drawn is its number
//and its first and last rows.  What a triangle's rows cost is kept as how much more a row's are than the row before's, so
//that a triangle changes two of them however many rows it has.  A row's sum is what all the rows before it cost, and its
//crossing is the set-ups, again, of the triangles that a band starting there would share with the one before.  Costs are
//RASTER65_COST_*'s.
SRaster65Bands	gsRaster65Bands;
uint16			gauiRaster65RowReciprocals[RASTER65_HEIGHT + 1];
static uint16	gauiRaster65Drawn[RASTER65_MAX_TRIANGLES];
static uint8	gauiRaster65DrawnFirst[RASTER65_MAX_TRIANGLES];
static uint8	gauiRaster65DrawnLast[RASTER65_MAX_TRIANGLES];
static uint16	gauiRaster65RowStarted[RASTER65_HEIGHT + 1];	//The triangles whose first row it is,
static uint16	gauiRaster65RowEnded[RASTER65_HEIGHT + 1];		//and whose last was the row before.
static uint32	gauiRaster65RowSteps[RASTER65_HEIGHT + 1];
static uint32	gauiRaster65RowSums[RASTER65_HEIGHT + 1];
static uint32	gauiRaster65RowCrossings[RASTER65_HEIGHT + 1];


//////////////////////////////////////////////////////////////////////////
//
// What a triangle's pixels are multiplied by for what each of its rows has
// of their cost, for how many rows it has: with 12 bits of fraction.
//
//////////////////////////////////////////////////////////////////////////
void Raster65MakeRowReciprocals(void)
{
	uint16	i;

	gauiRaster65RowReciprocals[0] = 0;
	for (i = 1; i <= RASTER65_HEIGHT; i++)
	{
		gauiRaster65RowReciprocals[i] = (uint16)((4096 * RASTER65_COST_PIXEL) / i);
	}
}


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
// covers a row's centre.  Its set-up is charged to its first row, and to
// each of its rows the row and an even share of its pixels, which are its
// area (the cross product is twice that, in subpixels).  The rows and
// columns they cover go in gsRaster65Bands: its first and last edges, and
// uiLeft and uiRight, a column more each way, as the band's steps across a
// span are rounded.  Returns how many.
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
	uint16				uiPixels;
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
		uiPixels = (uint16)((uint32)(-iArea) >> 9);
		uiCost = (uint16)(RASTER65_COST_ROW + (((uint32)uiPixels * gauiRaster65RowReciprocals[iLast + 1 - iFirst]) >> 12));
		gauiRaster65RowStarted[iFirst]++;
		gauiRaster65RowEnded[iLast + 1]++;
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
// The sum and the crossing of each row covered, and of the row after the
// last.
//
//////////////////////////////////////////////////////////////////////////
static void Raster65CostRows(void)
{
	uint16	uiRow;
	uint16	uiEnd;
	uint16	uiStrips;
	uint16	uiCrossing;
	uint32	uiRowCost;
	uint32	uiSum;

	uiStrips = (uint16)((gsRaster65Bands.uiRight + RASTER65_CLEAR_COLUMNS - 1) / RASTER65_CLEAR_COLUMNS - gsRaster65Bands.uiLeft / RASTER65_CLEAR_COLUMNS);
	uiRowCost = (uint32)uiStrips * RASTER65_COST_CLEAR;
	uiEnd = gsRaster65Bands.auiRows[RASTER65_BANDS];
	uiSum = 0;
	uiCrossing = 0;
	for (uiRow = gsRaster65Bands.auiRows[0]; uiRow <= uiEnd; uiRow++)
	{
		uiCrossing -= gauiRaster65RowEnded[uiRow];
		gauiRaster65RowCrossings[uiRow] = (uint32)uiCrossing * RASTER65_COST_TRIANGLE;
		gauiRaster65RowSums[uiRow] = uiSum;
		uiCrossing += gauiRaster65RowStarted[uiRow];
		uiRowCost += gauiRaster65RowSteps[uiRow];
		uiSum += uiRowCost + (uint32)gauiRaster65RowStarted[uiRow] * RASTER65_COST_TRIANGLE;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The row to end a band at that starts at uiTop, so that it costs as much
// as each of the uiAfter bands after it, which end at uiEnd: the bands
// after it are taken to be shared evenly, each with as many triangles
// crossing its start as cross this one's end.  It is the edge of a row
// nearest to that, that leaves none with more than RASTER65_BAND_ROWS.
//
// In sums, with the middle of the row that might be the next band's first
// (twice it is the row's sum and the next's):
//   uiAfter * (middle - top + top's crossing) >= end - middle + uiAfter * row's crossing.
//
//////////////////////////////////////////////////////////////////////////
static uint16 Raster65FindEdge(uint16 uiTop, uint16 uiEnd, uint16 uiAfter)
{
	uint16	uiRow;
	uint16	uiMost;
	uint16	uiTwice;
	uint32	uiMiddle;
	uint32	uiShare;

	uiMost = (uint16)(uiTop + RASTER65_BAND_ROWS);
	uiMost = (uiMost < uiEnd) ? uiMost : uiEnd;
	uiRow = (uint16)(uiAfter * RASTER65_BAND_ROWS);
	uiRow = (uiRow + uiTop < uiEnd) ? (uint16)(uiEnd - uiRow) : uiTop;

	uiTwice = (uint16)(uiAfter * 2);
	uiShare = gauiRaster65RowSums[uiEnd] * 2 + gauiRaster65RowSums[uiTop] * uiTwice;
	for (; uiRow < uiMost; uiRow++)
	{
		uiMiddle = gauiRaster65RowSums[uiRow] + gauiRaster65RowSums[uiRow + 1];
		if (uiMiddle * (uiAfter + 1) + gauiRaster65RowCrossings[uiTop] * uiTwice >= uiShare + gauiRaster65RowCrossings[uiRow] * uiTwice)
		{
			break;
		}
	}
	return uiRow;
}


//////////////////////////////////////////////////////////////////////////
//
// The rows covered divided so that each band costs about as much.  When
// the last has as many rows as it can, what is left isn't shared as the
// first's end took it to be: the first two share it.
//
//////////////////////////////////////////////////////////////////////////
static void Raster65DivideRows(void)
{
	uint16*	puiRows;

	Raster65CostRows();
	puiRows = gsRaster65Bands.auiRows;
	puiRows[1] = Raster65FindEdge(puiRows[0], puiRows[3], 2);
	puiRows[2] = Raster65FindEdge(puiRows[1], puiRows[3], 1);
	if (puiRows[3] - puiRows[2] == RASTER65_BAND_ROWS)
	{
		puiRows[1] = Raster65FindEdge(puiRows[0], puiRows[2], 1);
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

	memset(gauiRaster65RowStarted, 0, sizeof(gauiRaster65RowStarted));
	memset(gauiRaster65RowEnded, 0, sizeof(gauiRaster65RowEnded));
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
