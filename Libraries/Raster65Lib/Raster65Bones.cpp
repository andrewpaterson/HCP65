#include "Raster65Mesh.h"


//////////////////////////////////////////////////////////////////////////
//
// A whole number kept between -127 and 127.
//
//////////////////////////////////////////////////////////////////////////
static int32 Raster65Byte(int32 i)
{
	if (i < -127)
	{
		return -127;
	}
	if (i > 127)
	{
		return 127;
	}
	return i;
}


//////////////////////////////////////////////////////////////////////////
//
// A pose's baked bones seen by the view, as the vertex stage's words (see
// gauiRaster65Bones).  The view turns a bone about the vertical (x and z)
// and then looks along it: a row of the matrix is x right, y up and the
// depth away from the eye.  The light is turned into each bone's own
// space, so a normal as it was bound is lit as the bone has turned it.
//
//////////////////////////////////////////////////////////////////////////
void Raster65BoneWords(SRaster65BakedBone* pasBones, uint16 uiNumBones, SRaster65View* psView, uint16* puiBones, uint16* puiFlags)
{
	SRaster65BakedBone*	psBone;
	int32				aiTurned[9];	//The bone turned by the turntable, with 14 bits of fraction.
	int32				aiMatrix[9];
	int32				iLight;
	int32				iSum;
	int32				iX;
	int32				iZ;
	uint16				uiBone;
	uint16				r;
	uint16				c;
	uint16				uiByte;
	uint16				uiRowSum;
	uint16				uiLightSum;

	for (uiBone = 0; uiBone < uiNumBones; uiBone++)
	{
		psBone = &pasBones[uiBone];
		for (c = 0; c < 3; c++)
		{
			aiTurned[c] = ((int32)psView->iCos * psBone->aiTurn[c] + (int32)psView->iSin * psBone->aiTurn[6 + c]) >> 14;
			aiTurned[3 + c] = psBone->aiTurn[3 + c];
			aiTurned[6 + c] = ((int32)psView->iCos * psBone->aiTurn[6 + c] - (int32)psView->iSin * psBone->aiTurn[c]) >> 14;
			aiMatrix[c] = aiTurned[c];
			aiMatrix[3 + c] = aiTurned[3 + c];
			aiMatrix[6 + c] = -aiTurned[6 + c];
		}

		for (r = 0; r < 3; r++)
		{
			uiRowSum = 0;
			for (c = 0; c < 3; c++)
			{
				uiByte = (uint16)(Raster65Byte((aiMatrix[r * 3 + c] * psBone->iScale + 0x200000L) >> 22) + 128);
				puiBones[r * 3 + c] = (uint16)(uiByte << 9);
				puiFlags[r * 3 + c] = (uint16)((uiByte >= 128) ? 0x8000 : 0);
				uiRowSum = (uint16)(uiRowSum + uiByte);
			}
			puiFlags[9 + r] = (uint16)(49152U - 128U * uiRowSum);
		}

		iX = ((int32)psView->iCos * psBone->aiCentre[0] + (int32)psView->iSin * psBone->aiCentre[2]) >> 14;
		iZ = ((int32)psView->iCos * psBone->aiCentre[2] - (int32)psView->iSin * psBone->aiCentre[0]) >> 14;
		puiBones[9] = (uint16)iX;
		puiBones[10] = (uint16)psBone->aiCentre[1];
		puiBones[11] = (uint16)(psView->iDistance - iZ);

		uiLightSum = 0;
		for (c = 0; c < 3; c++)
		{
			iSum = (aiTurned[c] * psView->aiLight[0] + aiTurned[3 + c] * psView->aiLight[1] + aiTurned[6 + c] * psView->aiLight[2]) >> 14;
			iLight = Raster65Byte((iSum * 97 + 8192) >> 14) + 128;
			puiBones[12 + c] = (uint16)(iLight << 1);
			uiLightSum = (uint16)(uiLightSum + iLight);
		}
		puiBones[15] = (uint16)(24576U - 64U * uiLightSum);
		puiFlags[12] = 0;
		puiFlags[13] = 0;
		puiFlags[14] = 0;
		puiFlags[15] = 0;

		puiBones += RASTER65_BONE_WORDS;
		puiFlags += RASTER65_BONE_WORDS;
	}
}
