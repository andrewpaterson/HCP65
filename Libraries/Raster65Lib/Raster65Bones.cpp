#include "Raster65Mesh.h"
#include "Raster65.h"


//////////////////////////////////////////////////////////////////////////
//
// A matrix byte, 128 for 0, from a sum of products with 21 bits of
// fraction: the nearest whole number, kept between -127 and 127.
//
//////////////////////////////////////////////////////////////////////////
static uint16 Raster65MatrixByte(int32 iSum)
{
	int16	iByte;

	iByte = (int16)((int16)((iSum + 0x100000L) >> 16) >> 5);
	if (iByte < -127)
	{
		iByte = -127;
	}
	if (iByte > 127)
	{
		iByte = 127;
	}
	return (uint16)(iByte + 128);
}


//////////////////////////////////////////////////////////////////////////
//
// A pose's baked bones seen by the view, as the vertex stage's words (see
// gauiRaster65Bones).  The view turns a bone about the vertical (x and z)
// and then looks along it: a row of the matrix is x right, y up and the
// depth away from the eye.  The light is turned into each bone's own
// space, so a normal as it was bound is lit as the bone has turned it.
// Every product is of two 16 bit numbers.
//
//////////////////////////////////////////////////////////////////////////
void Raster65BoneWords(SRaster65BakedBone* pasBones, uint16 uiNumBones, SRaster65View* psView, uint16* puiBones, uint16* puiFlags)
{
	SRaster65BakedBone*	psBone;
	int16				iCos;
	int16				iSin;
	int16				iAcross;
	int16				iTowards;
	uint16				uiBone;
	uint16				c;
	uint16				uiByte;
	uint16				uiRightSum;
	uint16				uiUpSum;
	uint16				uiAwaySum;
	uint16				uiLightSum;

	iCos = psView->iCos;
	iSin = psView->iSin;
	psBone = pasBones;
	for (uiBone = 0; uiBone < uiNumBones; uiBone++)
	{
		uiRightSum = 0;
		uiUpSum = 0;
		uiAwaySum = 0;
		uiLightSum = 0;
		for (c = 0; c < 3; c++)
		{
			iAcross = psBone->aiAcross[c];
			iTowards = psBone->aiTowards[c];

			uiByte = Raster65MatrixByte((int32)iCos * iAcross + (int32)iSin * iTowards);
			puiBones[c] = (uint16)(uiByte << 9);
			puiFlags[c] = (uint16)((uiByte >= 128) ? 0x8000 : 0);
			uiRightSum = (uint16)(uiRightSum + uiByte);

			uiByte = (uint16)(psBone->aiUp[c] + 128);
			puiBones[3 + c] = (uint16)(uiByte << 9);
			puiFlags[3 + c] = (uint16)((uiByte >= 128) ? 0x8000 : 0);
			uiUpSum = (uint16)(uiUpSum + uiByte);

			uiByte = Raster65MatrixByte((int32)iSin * iAcross - (int32)iCos * iTowards);
			puiBones[6 + c] = (uint16)(uiByte << 9);
			puiFlags[6 + c] = (uint16)((uiByte >= 128) ? 0x8000 : 0);
			uiAwaySum = (uint16)(uiAwaySum + uiByte);

			uiByte = Raster65MatrixByte((int32)psBone->aiTurn[c] * psView->aiLight[0] + (int32)psBone->aiTurn[3 + c] * psView->aiLight[1] +
				(int32)psBone->aiTurn[6 + c] * psView->aiLight[2]);
			puiBones[12 + c] = (uint16)(uiByte << 1);
			uiLightSum = (uint16)(uiLightSum + uiByte);
		}
		puiFlags[9] = (uint16)(49152U - 128U * uiRightSum);
		puiFlags[10] = (uint16)(49152U - 128U * uiUpSum);
		puiFlags[11] = (uint16)(49152U - 128U * uiAwaySum);

		puiBones[9] = (uint16)(((int32)iCos * psBone->aiCentre[0] + (int32)iSin * psBone->aiCentre[2]) >> 14);
		puiBones[10] = (uint16)psBone->aiCentre[1];
		puiBones[11] = (uint16)(psView->iDistance - (int16)(((int32)iCos * psBone->aiCentre[2] - (int32)iSin * psBone->aiCentre[0]) >> 14));

		puiBones[15] = (uint16)(24576U - 64U * uiLightSum);
		puiFlags[12] = 0;
		puiFlags[13] = 0;
		puiFlags[14] = 0;
		puiFlags[15] = 0;

		psBone++;
		puiBones += RASTER65_BONE_WORDS;
		puiFlags += RASTER65_BONE_WORDS;
	}
}
