#include "Raster65.h"


//The vertex stage's tables, the geometry coprocessor's (Raster65.h).
uint16	gauiRaster65Bones[RASTER65_MAX_BONES * RASTER65_BONE_WORDS];
uint16	gauiRaster65BoneFlags[RASTER65_MAX_BONES * RASTER65_BONE_WORDS];
uint16	gauiRaster65Runs[RASTER65_MAX_BONES * 2];
uint16	guiRaster65NumRuns;
uint16	gauiRaster65Items[RASTER65_MAX_ITEMS * 4];
uint16	gauiRaster65VertexA[RASTER65_MAX_VERTICES * 4];
uint16	gauiRaster65VertexB[RASTER65_MAX_VERTICES * 4];
uint16	gauiRaster65Extras[RASTER65_MAX_EXTRAS * 4];
uint16	gauiRaster65U[RASTER65_MAX_VERTICES];
uint16	gauiRaster65V[RASTER65_MAX_VERTICES];
uint16	gauiRaster65DepthReciprocals[RASTER65_DEPTH_RECIPROCALS];
uint16	guiRaster65NumVertices;
uint16	guiRaster65Ambient;
int16	giRaster65CentreX;
int16	giRaster65CentreY;
int16	gaiRaster65Out[RASTER65_MAX_ITEMS * 3];


//////////////////////////////////////////////////////////////////////////
//
// A matrix byte by an item's byte, as the assembly reads it from
// MathMult: the bone's word is the byte shifted left 9, with its top bit
// in the flag, and the item's word the byte shifted left 1.
//
//////////////////////////////////////////////////////////////////////////
static uint16 Raster65BoneProduct(uint16 uiBone, uint16 uiFlag, uint16 uiItem)
{
	uint16	uiMatrix;

	uiMatrix = (uint16)(((uiBone >> 9) & 0x7F) | ((uiFlag & 0x8000) ? 0x80 : 0));
	return (uint16)(uiMatrix * ((uiItem >> 1) & 0xFF));
}


//////////////////////////////////////////////////////////////////////////
//
// A row of an item's place: its three products, less the item's and the
// row's corrections for the bytes being kept unsigned, which leaves the
// signed sum; that shifted right 2, plus where the bone's centre is.
//
//////////////////////////////////////////////////////////////////////////
static int16 Raster65ItemRow(uint16* puiBone, uint16* puiFlags, uint16* puiItem, uint16 uiRow)
{
	uint16	uiSum;
	uint16	uiFirst;

	uiFirst = (uint16)(uiRow * 3);
	uiSum = (uint16)(Raster65BoneProduct(puiBone[uiFirst], puiFlags[uiFirst], puiItem[0]) +
					 Raster65BoneProduct(puiBone[uiFirst + 1], puiFlags[uiFirst + 1], puiItem[1]) +
					 Raster65BoneProduct(puiBone[uiFirst + 2], puiFlags[uiFirst + 2], puiItem[2]));
	uiSum = (uint16)(uiSum - puiItem[3] + puiFlags[9 + uiRow]);
	return (int16)((int16)((int16)uiSum >> 2) + (int16)puiBone[9 + uiRow]);
}


//////////////////////////////////////////////////////////////////////////
//
// How far a vertex moves towards another bone's place for it: the
// difference by the weight over 256, rounded down.
//
//////////////////////////////////////////////////////////////////////////
static int16 Raster65Towards(int16 iOther, int16 iHeaviest, uint16 uiWeight)
{
	int16	iDifference;

	iDifference = (int16)(uint16)((uint16)iOther - (uint16)iHeaviest);
	return (int16)(((int32)uiWeight * (int32)iDifference) >> 8);
}


//////////////////////////////////////////////////////////////////////////
//
// A vertex's light: its normal's bytes by the light's in its heaviest
// bone's space, corrected, none if it faces away; a 32nd of it, plus the
// ambient light, as a level to RASTER65_BRIGHTEST, with 8 bits of
// fraction.
//
//////////////////////////////////////////////////////////////////////////
static uint16 Raster65Light(uint16* puiVertexA, uint16* puiVertexB, uint16* puiBone)
{
	uint16	uiSum;
	uint16	uiLevel;
	uint16	i;

	uiSum = 0;
	for (i = 0; i < 3; i++)
	{
		uiSum = (uint16)(uiSum + ((puiVertexB[i] >> 9) & 0x7F) * ((puiBone[12 + i] >> 1) & 0xFF));
	}
	uiSum = (uint16)(uiSum - puiVertexA[3] + puiBone[15]);
	if ((int16)uiSum < 0)
	{
		uiSum = 0;
	}
	uiLevel = (uint16)((uint16)(uiSum << 3) >> 8);
	uiLevel = (uint16)(uiLevel + guiRaster65Ambient);
	if (uiLevel >= RASTER65_BRIGHTEST + 1)
	{
		uiLevel = RASTER65_BRIGHTEST;
	}
	return (uint16)(uiLevel << 8);
}


//////////////////////////////////////////////////////////////////////////
//
// A view position by a depth reciprocal: the top word of their product.
//
//////////////////////////////////////////////////////////////////////////
static int16 Raster65Project(int16 iPosition, uint16 uiReciprocal)
{
	return (int16)(((int32)iPosition * (int32)uiReciprocal) >> 16);
}


//////////////////////////////////////////////////////////////////////////
//
// The vertex stage, as Raster65Geometry.asm does it: every item by its
// bone into gaiRaster65Out, a bone's run at a time; then every vertex,
// its heaviest bone's item moved towards each other bone's by that one's
// weight, lit by its heaviest bone's light, and projected by the
// reciprocal of its depth over 16.
//
//////////////////////////////////////////////////////////////////////////
void Raster65Geometry(void)
{
	uint16*				puiBone;
	uint16*				puiFlags;
	uint16*				puiItem;
	uint16*				puiVertexA;
	uint16*				puiVertexB;
	uint16*				puiExtra;
	int16*				piOut;
	int16*				piHeaviest;
	int16*				piOther;
	SRaster65Vertex*	psScreen;
	uint16				uiRun;
	uint16				uiCount;
	uint16				uiItem;
	uint16				uiExtra;
	uint16				uiVertex;
	uint16				uiRow;
	uint16				uiReciprocal;
	int16				x;
	int16				y;
	int16				z;

	uiItem = 0;
	for (uiRun = 0; uiRun < guiRaster65NumRuns; uiRun++)
	{
		puiBone = &gauiRaster65Bones[gauiRaster65Runs[uiRun * 2] / 2];
		puiFlags = &gauiRaster65BoneFlags[gauiRaster65Runs[uiRun * 2] / 2];
		for (uiCount = gauiRaster65Runs[uiRun * 2 + 1]; uiCount > 0; uiCount--)
		{
			puiItem = &gauiRaster65Items[uiItem * 4];
			piOut = &gaiRaster65Out[uiItem * 3];
			for (uiRow = 0; uiRow < 3; uiRow++)
			{
				piOut[uiRow] = Raster65ItemRow(puiBone, puiFlags, puiItem, uiRow);
			}
			uiItem++;
		}
	}

	uiExtra = 0;
	psScreen = gasRaster65Screen;
	for (uiVertex = 0; uiVertex < guiRaster65NumVertices; uiVertex++)
	{
		puiVertexA = &gauiRaster65VertexA[uiVertex * 4];
		puiVertexB = &gauiRaster65VertexB[uiVertex * 4];
		piHeaviest = &gaiRaster65Out[puiVertexA[0] / 2];
		x = piHeaviest[0];
		y = piHeaviest[1];
		z = piHeaviest[2];
		for (uiCount = puiVertexA[1]; uiCount > 1; uiCount--)
		{
			puiExtra = &gauiRaster65Extras[uiExtra * 4];
			piOther = &gaiRaster65Out[puiExtra[0] / 2];
			x = (int16)(x + Raster65Towards(piOther[0], piHeaviest[0], (uint16)(puiExtra[1] >> 9)));
			y = (int16)(y + Raster65Towards(piOther[1], piHeaviest[1], (uint16)(puiExtra[1] >> 9)));
			z = (int16)(z + Raster65Towards(piOther[2], piHeaviest[2], (uint16)(puiExtra[1] >> 9)));
			uiExtra++;
		}
		puiBone = &gauiRaster65Bones[puiVertexA[2] / 2];

		uiReciprocal = gauiRaster65DepthReciprocals[(uint16)z >> 4];
		psScreen->x = (int16)(Raster65Project(x, uiReciprocal) + giRaster65CentreX);
		psScreen->y = (int16)(giRaster65CentreY - Raster65Project(y, uiReciprocal));
		psScreen->z = (uint16)z;
		psScreen->u = gauiRaster65U[uiVertex];
		psScreen->v = gauiRaster65V[uiVertex];
		psScreen->s = Raster65Light(puiVertexA, puiVertexB, puiBone);
		psScreen++;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// gauiRaster65DepthReciprocals: for each depth over 16, uiFocal times
// 65536 over the middle of its 16 depths, at most 65535.
//
//////////////////////////////////////////////////////////////////////////
void Raster65MakeDepthReciprocals(uint16 uiFocal)
{
	uint32	uiDepth;
	uint32	uiReciprocal;
	uint16	i;

	for (i = 0; i < RASTER65_DEPTH_RECIPROCALS; i++)
	{
		uiDepth = (uint32)i * 16 + 8;
		uiReciprocal = (((uint32)uiFocal << 16) + uiDepth / 2) / uiDepth;
		if (uiReciprocal > 65535)
		{
			uiReciprocal = 65535;
		}
		gauiRaster65DepthReciprocals[i] = (uint16)uiReciprocal;
	}
}
