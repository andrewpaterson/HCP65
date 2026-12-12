#include "Raster65.h"


//Both coprocessors' tables (Raster65.h).
SRaster65Vertex	gasRaster65Screen[RASTER65_MAX_VERTICES];
uint16			gauiRaster65Triangles[RASTER65_MAX_TRIANGLES * 3];
uint16			guiRaster65NumTriangles;
uint16			gauiRaster65BandTriangles[RASTER65_BANDS * RASTER65_MAX_TRIANGLES];
uint16			gauiRaster65BandCounts[RASTER65_BANDS];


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
// Each triangle that faces the eye (the cross product of its edges
// negative, with y down), has every corner drawable and covers a row's
// centre goes in the list of each band it has rows in.
//
//////////////////////////////////////////////////////////////////////////
void Raster65Bin(void)
{
	uint16*				puiTriangle;
	SRaster65Vertex*	psA;
	SRaster65Vertex*	psB;
	SRaster65Vertex*	psC;
	uint16				i;
	int32				iArea;
	int16				iMin;
	int16				iMax;
	int16				iFirst;
	int16				iLast;
	uint16				uiBand;
	uint16				uiLastBand;

	for (uiBand = 0; uiBand < RASTER65_BANDS; uiBand++)
	{
		gauiRaster65BandCounts[uiBand] = 0;
	}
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
		iFirst = (int16)((iMin + 7) >> 4);
		iLast = (int16)(((iMax + 7) >> 4) - 1);
		if (iLast >= iFirst)
		{
			uiBand = (uint16)iFirst / RASTER65_BAND_ROWS;
			uiLastBand = (uint16)iLast / RASTER65_BAND_ROWS;
			for (; uiBand <= uiLastBand; uiBand++)
			{
				gauiRaster65BandTriangles[uiBand * RASTER65_MAX_TRIANGLES + gauiRaster65BandCounts[uiBand]] = i;
				gauiRaster65BandCounts[uiBand]++;
			}
		}
	}
}
