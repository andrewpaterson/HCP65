#include <math.h>
#include <string.h>
#include "BaseLib/ArrayInt.h"
#include "SupportLib/ConnectionAnimation.h"
#include "SupportLib/ImageAccessorCreator.h"
#include "SupportLib/ImageResampler.h"
#include "SupportLib/Instance.h"
#include "SupportLib/Material.h"
#include "SupportLib/Mesh.h"
#include "RenderLib/CookedMesh.h"
#include "Raster65Mesh.h"
#include "Raster65.h"


#define RASTER65_SMALLEST_STEP		1e-6f
#define RASTER65_LIGHT_X			0.35f
#define RASTER65_LIGHT_Y			0.55f
#define RASTER65_LIGHT_Z			0.76f

//How much of making a mesh's tables (CRaster65Mesh::Make) is done after each of its steps, of WORK_PROGRESS_WHOLE, as
//the small Goober's go on the HCP65; the triangles and the texture are the rest.
#define RASTER65_MAKE_TURNTABLE		2900
#define RASTER65_MAKE_COOKED		5050
#define RASTER65_MAKE_WEIGHTS		5400
#define RASTER65_MAKE_BONES			5700
#define RASTER65_MAKE_ITEMS			7350
#define RASTER65_MAKE_VERTICES		9350


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CRaster65Mesh::Init(void)
{
	mauiRuns.Init();
	mauiItems.Init();
	mauiVertexA.Init();
	mauiVertexB.Init();
	mauiExtras.Init();
	mauiU.Init();
	mauiV.Init();
	mauiTriangles.Init();
	mauiTextureRed.Init();
	mauiTextureGreen.Init();
	mauiTextureBlue.Init();
	masBones.Init();
	muiNumMatrices = 0;
	memset(&msTurntable, 0, sizeof(msTurntable));
	muiClamped = 0;
	mszError.Init();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CRaster65Mesh::Kill(void)
{
	mszError.Kill();
	masBones.Kill();
	mauiTextureBlue.Kill();
	mauiTextureGreen.Kill();
	mauiTextureRed.Kill();
	mauiTriangles.Kill();
	mauiV.Kill();
	mauiU.Kill();
	mauiExtras.Kill();
	mauiVertexB.Kill();
	mauiVertexA.Kill();
	mauiItems.Kill();
	mauiRuns.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
size CRaster65Mesh::NumVertices(void) { return mauiU.NumElements(); }
size CRaster65Mesh::NumTriangles(void) { return mauiTriangles.NumElements() / 3; }
size CRaster65Mesh::NumBones(void) { return masBones.NumElements(); }
size CRaster65Mesh::NumItems(void) { return mauiItems.NumElements() / 4; }


//////////////////////////////////////////////////////////////////////////
//
// A float rounded to the nearest whole number, kept between iLowest and
// iHighest.
//
//////////////////////////////////////////////////////////////////////////
static int32 Raster65Round(float32 f, int32 iLowest, int32 iHighest)
{
	if (f <= (float32)iLowest)
	{
		return iLowest;
	}
	if (f >= (float32)iHighest)
	{
		return iHighest;
	}
	return (int32)floorf(f + 0.5f);
}


//////////////////////////////////////////////////////////////////////////
//
// The turntable for the mesh where it's posed now: it turns about the
// middle of its bounds, which fit nine tenths of the screen's height and
// width, however it's turned, with its nearest point at the distance
// they're measured at; its farthest point is RASTER65_TURNTABLE_DEPTH
// view units from the eye.  fFieldOfView is across the screen, in
// radians.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Mesh::MakeTurntable(CInstanceMesh* pcInstanceMesh, float32 fFieldOfView)
{
	CArrayFloat32Vec3	asPositions;
	SFloat32Vec3		sMin;
	SFloat32Vec3		sMax;
	SFloat32Vec3		sSize;
	float32				fRadius;
	float32				fHalfHeight;
	float32				fFocal;
	float32				fDistance;
	bool				bPosed;

	asPositions.Init();
	bPosed = pcInstanceMesh->Pose(&asPositions) && (asPositions.NumElements() > 0);
	if (!bPosed)
	{
		asPositions.Kill();
		mszError.Append("The mesh can't be posed.");
		return false;
	}
	Float32Vec3MinMax(&sMin, &sMax, asPositions.GetData(), sizeof(SFloat32Vec3), asPositions.NumElements());
	asPositions.Kill();

	Float32Vec3Lerp(&msTurntable.sCentre, &sMin, &sMax, 0.5f);
	Float32Vec3Subtract(&sSize, &sMax, &sMin);
	fHalfHeight = sSize.y * 0.5f;
	fRadius = sqrtf(sSize.x * sSize.x + sSize.z * sSize.z) * 0.5f;
	if (fRadius <= 0.0f)
	{
		fRadius = 1.0f;
	}
	fFocal = ((float32)RASTER65_WIDTH * 0.5f) / tanf(fFieldOfView * 0.5f);
	fDistance = fHalfHeight * fFocal / ((float32)RASTER65_HEIGHT * 0.45f);
	if (fDistance < fRadius * fFocal / ((float32)RASTER65_WIDTH * 0.45f))
	{
		fDistance = fRadius * fFocal / ((float32)RASTER65_WIDTH * 0.45f);
	}
	fDistance += fRadius;
	msTurntable.fScale = (float32)RASTER65_TURNTABLE_DEPTH / (fDistance + fRadius);
	msTurntable.iDistance = (int16)Raster65Round(fDistance * msTurntable.fScale, 0, 32767);
	msTurntable.uiFocal = (uint16)Raster65Round(fFocal * RASTER65_SUBPIXELS, 1, 65535);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The byte offset in a pixel of the image's channel iChannel, if it is a
// whole byte (uint8, not reversed), else -1.
//
//////////////////////////////////////////////////////////////////////////
static int32 Raster65ByteChannel(CChannels* pcChannels, size iChannel)
{
	CArrayChannelOffset*	pacChannels;
	CChannel*				pcChannel;
	size					i;

	pacChannels = pcChannels->GetChannelOffsets();
	for (i = 0; i < pacChannels->NumElements(); i++)
	{
		pcChannel = pacChannels->Get(i);
		if (pcChannel->iChannel == iChannel)
		{
			if ((pcChannel->eType == PT_uint8) && !pcChannel->bReverse && (pcChannel->miByteSize == 1) && pcChannel->Is8BitAligned())
			{
				return (int32)pcChannel->miByteOffset;
			}
			return -1;
		}
	}
	return -1;
}


//////////////////////////////////////////////////////////////////////////
//
// The texture: the first submesh's material's diffuse image (the
// instance's in its slot, if it has one there) at 256 by 256, each
// channel 5 bits; with no image, the submesh's colour.
//
// An image whose red, green and blue are whole bytes is read a row at a
// time from its pixels, each byte made 5 bits by a table, and the planes
// written through their data (a texel through an accessor, a multiply and
// a divide a channel and a plane's SetValue were 106M cycles on the
// W65C816).  Any other through an accessor, a texel at a time.
//
// False, with mszError, if there isn't the memory for the planes.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Mesh::MakeTexture(CInstanceMesh* pcInstanceMesh, CCookedMesh* pcCooked)
{
	Ptr<CMaterial>			pMaterial;
	Ptr<CImage>				pImage;
	Ptr<CImageResampler>	pResampler;
	CImageAccessorCreator	cCreator;
	CImageAccessor*			pcAccessor;
	SCookedSubmesh*			psSubmesh;
	uint8*					puiTexel;
	uint8*					puiRow;
	uint8*					puiRed;
	uint8*					puiGreen;
	uint8*					puiBlue;
	uint8					auiFive[256];
	CChannels*				pcChannels;
	int32					iRedOffset;
	int32					iGreenOffset;
	int32					iBlueOffset;
	size					uiStride;
	size					uiX;		//The row's texel: a 16 bit count on the W65C816.
	bool					bBytes;
	uint32					uiColour;
	uint8					uiRed;
	uint8					uiGreen;
	uint8					uiBlue;
	int32					x;
	int32					y;
	lsize					i;		//Past 64KB: a 16 bit size can't count the texels.

	mauiTextureRed.Resize(RASTER65_TEXELS);
	mauiTextureGreen.Resize(RASTER65_TEXELS);
	mauiTextureBlue.Resize(RASTER65_TEXELS);
	if ((mauiTextureRed.NumElements() != RASTER65_TEXELS) || (mauiTextureGreen.NumElements() != RASTER65_TEXELS) || (mauiTextureBlue.NumElements() != RASTER65_TEXELS))
	{
		mszError.Append("There isn't the memory for the mesh's texture.");
		return false;
	}

	pcAccessor = NULL;
	uiColour = 0xFFFFFFFF;
	if (pcCooked->masSubmeshes.NumElements() > 0)
	{
		psSubmesh = pcCooked->masSubmeshes.Get(0);
		uiColour = psSubmesh->uiColour;
		pMaterial = pcCooked->mapMaterials.Get(0);
		if ((psSubmesh->iSlot >= 0) && ((size)psSubmesh->iSlot < pcInstanceMesh->mapMaterials.NumElements()) && pcInstanceMesh->mapMaterials.Get((size)psSubmesh->iSlot).IsNotNull())
		{
			pMaterial = pcInstanceMesh->mapMaterials.Get((size)psSubmesh->iSlot);
		}
		if (pMaterial.IsNotNull())
		{
			pImage = pMaterial->GetImage(MI_Diffuse)->mpImage;
		}
	}
	if (pImage.IsNotNull())
	{
		if ((pImage->GetWidth() != RASTER65_TEXTURE_SIZE) || (pImage->GetHeight() != RASTER65_TEXTURE_SIZE))
		{
			pResampler = OTMalloc<CImageResampler>(((pImage->GetWidth() > RASTER65_TEXTURE_SIZE) || (pImage->GetHeight() > RASTER65_TEXTURE_SIZE)) ? IR_Box : IR_Bilinear, RASTER65_TEXTURE_SIZE, RASTER65_TEXTURE_SIZE);
			pImage = pResampler->Modify(LT_Transient, pImage);  //Only copied into the texture.
		}
	}

	for (x = 0; x < 256; x++)
	{
		auiFive[x] = (uint8)((x * 31 + 127) / 255);
	}
	puiRed = mauiTextureRed.GetData();
	puiGreen = mauiTextureGreen.GetData();
	puiBlue = mauiTextureBlue.GetData();

	bBytes = false;
	pcChannels = NULL;
	iRedOffset = -1;
	iGreenOffset = -1;
	iBlueOffset = -1;
	uiStride = 0;
	if (pImage.IsNotNull())
	{
		pcChannels = pImage->GetChannelsToRead();
		iRedOffset = Raster65ByteChannel(pcChannels, IMAGE_DIFFUSE_RED);
		iGreenOffset = Raster65ByteChannel(pcChannels, IMAGE_DIFFUSE_GREEN);
		iBlueOffset = Raster65ByteChannel(pcChannels, IMAGE_DIFFUSE_BLUE);
		uiStride = pcChannels->GetByteStride();
		bBytes = (iRedOffset >= 0) && (iGreenOffset >= 0) && (iBlueOffset >= 0) && (pcChannels->GetData() != NULL);
		if (!bBytes)
		{
			cCreator.Init(&pImage);
			cCreator.AddAccess(IMAGE_DIFFUSE_RED, IMAGE_DIFFUSE_GREEN, IMAGE_DIFFUSE_BLUE, PT_uint8);
			pcAccessor = cCreator.CreateAndKill();
		}
	}

	uiRed = auiFive[(uiColour >> 16) & 0xFF];
	uiGreen = auiFive[(uiColour >> 8) & 0xFF];
	uiBlue = auiFive[uiColour & 0xFF];
	i = 0;
	for (y = 0; y < RASTER65_TEXTURE_SIZE; y++)
	{
		if (bBytes)
		{
			puiRow = (uint8*)pcChannels->GetData() + (lsize)y * RASTER65_TEXTURE_SIZE * uiStride;
			for (uiX = 0; uiX < RASTER65_TEXTURE_SIZE; uiX++)
			{
				puiRed[i] = auiFive[puiRow[iRedOffset]];
				puiGreen[i] = auiFive[puiRow[iGreenOffset]];
				puiBlue[i] = auiFive[puiRow[iBlueOffset]];
				puiRow += uiStride;
				i++;
			}
			continue;
		}
		for (x = 0; x < RASTER65_TEXTURE_SIZE; x++)
		{
			if (pcAccessor)
			{
				puiTexel = (uint8*)pcAccessor->Get(x, y);
				uiRed = auiFive[puiTexel[0]];
				uiGreen = auiFive[puiTexel[1]];
				uiBlue = auiFive[puiTexel[2]];
			}
			puiRed[i] = uiRed;
			puiGreen[i] = uiGreen;
			puiBlue[i] = uiBlue;
			i++;
		}
	}
	if (pcAccessor)
	{
		pcAccessor->Kill();
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The tables for the instance's mesh, posed by its connections now (see
// the class).  False, with mszError, if it can't be drawn: too big, with
// nothing to pose it, or without the memory for its texture.  pcProgress, if not NULL, is told how far it has
// got.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Mesh::Make(CInstanceMesh* pcInstanceMesh, float32 fFieldOfView, CWorkProgress* pcProgress)
{
	CWorkProgress			cPart;
	Ptr<CMesh>				pMesh;
	Ptr<CCookedMesh>		pCooked;
	CCookedMesh*			pcCooked;
	SCookedSkinVertex*		psSkin;
	SCookedSkinWeight*		psWeight;
	SCookedSubmesh*			psSubmesh;
	SRaster65BoneShape*		psShape;
	SFloat32Vec3*			psPosition;
	SFloat32Vec3*			psNormal;
	SFloat32Vec3			sNormal;
	SFloat32Vec2*			psUV;
	CArrayInt				aiFirst;		//Each vertex's first weight in aiBone and aiWeight.
	CArrayInt				aiBone;
	CArrayInt				aiWeight;
	CArrayInt				aiItem;			//The item of each of aiBone.
	CArrayInt				aiBoneItems;	//Each bone's first item, then how many it has.
	SFloat32Vec3*			psMin;
	SFloat32Vec3*			psMax;
	CArrayFloat32Vec3		asMin;
	CArrayFloat32Vec3		asMax;
	float32					fStep;
	float32					fLargestStep;
	float32					fExtent;
	size					uiNumVertices;
	size					uiNumTriangles;
	size					uiNumBones;
	size					uiNumItems;
	size					uiVertex;
	size					uiBone;
	size					uiCount;
	size					i;
	size					j;
	int32					iTotal;
	int32					iWeight;
	int32					iBone;
	int32					iItem;
	int32					aiQ[3];
	int32					aiN[3];
	bool					bSkinned;
	bool					bUnweighted;
	bool					bTexture;

	mszError.Clear();
	muiClamped = 0;
	mauiRuns.ReInit();
	mauiItems.ReInit();
	mauiVertexA.ReInit();
	mauiVertexB.ReInit();
	mauiExtras.ReInit();
	mauiU.ReInit();
	mauiV.ReInit();
	mauiTriangles.ReInit();
	masBones.ReInit();
	if (pcInstanceMesh->mpEditor.IsNull())
	{
		mszError.Append("The instance has no mesh.");
		return false;
	}
	if (!MakeTurntable(pcInstanceMesh, fFieldOfView))
	{
		return false;
	}

	pMesh = pcInstanceMesh->mpEditor->GetOutput();
	pCooked = OTMalloc<CCookedMesh>();
	cPart.Init(pcProgress, RASTER65_MAKE_TURNTABLE, RASTER65_MAKE_COOKED);
	if (!pCooked->Cook(&pMesh, false, &cPart))	//No bumps are drawn.
	{
		mszError.Append("The mesh is too big (no more than ");
		mszError.Append(RASTER65_MAX_VERTICES);
		mszError.Append(" vertices or triangles can be drawn), or there isn't the memory for it.");
		return false;
	}
	pcCooked = &pCooked;
	uiNumVertices = pcCooked->NumVertices();
	uiNumTriangles = pcCooked->NumTriangles();
	if ((uiNumVertices == 0) || (uiNumVertices > RASTER65_MAX_VERTICES) || (uiNumTriangles > RASTER65_MAX_TRIANGLES))
	{
		mszError.Append("The mesh has ");
		mszError.Append(uiNumVertices);
		mszError.Append(" vertices and ");
		mszError.Append(uiNumTriangles);
		mszError.Append(" triangles: no more than ");
		mszError.Append(RASTER65_MAX_VERTICES);
		mszError.Append(" of either can be drawn.");
		return false;
	}

	//Each vertex's weights as bytes adding up to 256, most first, none of nothing.
	bSkinned = pcCooked->IsSkinned();
	muiNumMatrices = bSkinned ? pcCooked->muiNumMatrices : 1;
	bUnweighted = false;
	aiFirst.Init();
	aiBone.Init();
	aiWeight.Init();
	cPart.Init(pcProgress, RASTER65_MAKE_COOKED, RASTER65_MAKE_WEIGHTS);
	for (uiVertex = 0; uiVertex < uiNumVertices; uiVertex++)
	{
		if ((uiVertex & 0xF) == 0)
		{
			cPart.Step(uiVertex, uiNumVertices);
		}
		aiFirst.Add((int)aiBone.NumElements());
		iTotal = 0;
		if (bSkinned)
		{
			psSkin = pcCooked->masSkinVertices.Get(uiVertex);
			for (i = 0; i < psSkin->uiCount; i++)
			{
				psWeight = pcCooked->masSkinWeights.Get(psSkin->uiFirst + i);
				iWeight = Raster65Round(psWeight->fWeight * 256.0f, 0, 256);
				if ((iWeight > 0) && (psWeight->uiMatrix < muiNumMatrices))
				{
					aiBone.Add((int)psWeight->uiMatrix);
					aiWeight.Add(iWeight);
					iTotal += iWeight;
				}
			}
		}
		else
		{
			aiBone.Add(0);
			aiWeight.Add(256);
			iTotal = 256;
		}
		if (iTotal == 0)
		{
			aiBone.Add((int)muiNumMatrices);
			aiWeight.Add(256);
			bUnweighted = true;
		}
		else
		{
			aiWeight.SetValue((size)aiFirst.GetValue(uiVertex), aiWeight.GetValue((size)aiFirst.GetValue(uiVertex)) + 256 - iTotal);
		}
	}
	aiFirst.Add((int)aiBone.NumElements());
	uiNumBones = muiNumMatrices + (bUnweighted ? 1 : 0);
	uiNumItems = aiBone.NumElements();
	if ((uiNumBones > RASTER65_MAX_BONES) || (uiNumItems >= RASTER65_MAX_ITEMS))
	{
		mszError.Append("The mesh has ");
		mszError.Append(uiNumBones);
		mszError.Append(" bones and ");
		mszError.Append(uiNumItems);
		mszError.Append(" weights: too many to draw.");
		aiWeight.Kill();
		aiBone.Kill();
		aiFirst.Kill();
		return false;
	}

	//Each bone's centre and step: the middle of its vertices' bounds, and a byte's step reaching from it to their edge,
	//but no more than a matrix byte of 127 allows at the turntable's scale.
	asMin.Init();
	asMax.Init();
	asMin.Resize(uiNumBones);
	asMax.Resize(uiNumBones);
	aiBoneItems.Init();
	aiBoneItems.Resize(uiNumBones * 2);
	for (uiBone = 0; uiBone < uiNumBones; uiBone++)
	{
		asMin.Get(uiBone)->Init(1e30f, 1e30f, 1e30f);
		asMax.Get(uiBone)->Init(-1e30f, -1e30f, -1e30f);
		aiBoneItems.SetValue(uiBone * 2 + 1, 0);
	}
	cPart.Init(pcProgress, RASTER65_MAKE_WEIGHTS, RASTER65_MAKE_BONES);
	for (uiVertex = 0; uiVertex < uiNumVertices; uiVertex++)
	{
		if ((uiVertex & 0xF) == 0)
		{
			cPart.Step(uiVertex, uiNumVertices);
		}
		psPosition = pcCooked->masPositions.Get(uiVertex);
		for (i = (size)aiFirst.GetValue(uiVertex); i < (size)aiFirst.GetValue(uiVertex + 1); i++)
		{
			iBone = aiBone.GetValue(i);
			Float32Vec3Minimize(asMin.Get((size)iBone), asMin.Get((size)iBone), psPosition);
			Float32Vec3Maximize(asMax.Get((size)iBone), asMax.Get((size)iBone), psPosition);
			aiBoneItems.SetValue((size)iBone * 2 + 1, aiBoneItems.GetValue((size)iBone * 2 + 1) + 1);
		}
	}
	fLargestStep = 127.0f / (4.0f * msTurntable.fScale) * 0.999f;
	iItem = 0;
	for (uiBone = 0; uiBone < uiNumBones; uiBone++)
	{
		psShape = masBones.Add();
		psMin = asMin.Get(uiBone);
		psMax = asMax.Get(uiBone);
		aiBoneItems.SetValue(uiBone * 2, iItem);
		if (aiBoneItems.GetValue(uiBone * 2 + 1) == 0)
		{
			psShape->sCentre.Init(0.0f, 0.0f, 0.0f);
			psShape->fStep = RASTER65_SMALLEST_STEP;
			continue;
		}
		Float32Vec3Lerp(&psShape->sCentre, psMin, psMax, 0.5f);
		fExtent = psMax->x - psMin->x;
		if (psMax->y - psMin->y > fExtent) fExtent = psMax->y - psMin->y;
		if (psMax->z - psMin->z > fExtent) fExtent = psMax->z - psMin->z;
		fStep = fExtent * 0.5f / 127.0f;
		if (fStep > fLargestStep) fStep = fLargestStep;
		if (fStep < RASTER65_SMALLEST_STEP) fStep = RASTER65_SMALLEST_STEP;
		psShape->fStep = fStep;
		mauiRuns.Add((uint16)(uiBone * 32));
		mauiRuns.Add((uint16)aiBoneItems.GetValue(uiBone * 2 + 1));
		iItem += aiBoneItems.GetValue(uiBone * 2 + 1);
	}
	asMax.Kill();
	asMin.Kill();

	//The items, a bone's together, in the order of their vertices.
	aiItem.Init();
	aiItem.Resize(uiNumItems);
	mauiItems.Resize(uiNumItems * 4);
	for (uiBone = 0; uiBone < uiNumBones; uiBone++)
	{
		aiBoneItems.SetValue(uiBone * 2 + 1, aiBoneItems.GetValue(uiBone * 2));
	}
	cPart.Init(pcProgress, RASTER65_MAKE_BONES, RASTER65_MAKE_ITEMS);
	for (uiVertex = 0; uiVertex < uiNumVertices; uiVertex++)
	{
		if ((uiVertex & 0xF) == 0)
		{
			cPart.Step(uiVertex, uiNumVertices);
		}
		psPosition = pcCooked->masPositions.Get(uiVertex);
		for (i = (size)aiFirst.GetValue(uiVertex); i < (size)aiFirst.GetValue(uiVertex + 1); i++)
		{
			uiBone = (size)aiBone.GetValue(i);
			psShape = masBones.Get(uiBone);
			iItem = aiBoneItems.GetValue(uiBone * 2 + 1);
			aiBoneItems.SetValue(uiBone * 2 + 1, iItem + 1);
			aiItem.SetValue(i, iItem);
			aiQ[0] = Raster65Round((psPosition->x - psShape->sCentre.x) / psShape->fStep, -127, 127);
			aiQ[1] = Raster65Round((psPosition->y - psShape->sCentre.y) / psShape->fStep, -127, 127);
			aiQ[2] = Raster65Round((psPosition->z - psShape->sCentre.z) / psShape->fStep, -127, 127);
			if ((fabsf((psPosition->x - psShape->sCentre.x) / psShape->fStep) > 127.5f) ||
				(fabsf((psPosition->y - psShape->sCentre.y) / psShape->fStep) > 127.5f) ||
				(fabsf((psPosition->z - psShape->sCentre.z) / psShape->fStep) > 127.5f))
			{
				muiClamped++;
			}
			mauiItems.SetValue((size)iItem * 4, (uint16)((aiQ[0] + 128) << 1));
			mauiItems.SetValue((size)iItem * 4 + 1, (uint16)((aiQ[1] + 128) << 1));
			mauiItems.SetValue((size)iItem * 4 + 2, (uint16)((aiQ[2] + 128) << 1));
			mauiItems.SetValue((size)iItem * 4 + 3, (uint16)(128 * (aiQ[0] + aiQ[1] + aiQ[2] + 384)));
		}
	}

	//Each vertex: its heaviest item, its normal, its other weights and its UV.
	cPart.Init(pcProgress, RASTER65_MAKE_ITEMS, RASTER65_MAKE_VERTICES);
	for (uiVertex = 0; uiVertex < uiNumVertices; uiVertex++)
	{
		if ((uiVertex & 0xF) == 0)
		{
			cPart.Step(uiVertex, uiNumVertices);
		}
		i = (size)aiFirst.GetValue(uiVertex);
		uiCount = (size)aiFirst.GetValue(uiVertex + 1) - i;
		sNormal.Init(0.0f, 0.0f, 0.0f);
		if (uiVertex < pcCooked->masNormals.NumElements())
		{
			psNormal = pcCooked->masNormals.Get(uiVertex);
			if (Float32Vec3Dot(psNormal, psNormal) > 0.0f)
			{
				Float32Vec3Normalise(&sNormal, psNormal);
			}
		}
		aiN[0] = Raster65Round(sNormal.x * 63.0f, -63, 63) + 64;
		aiN[1] = Raster65Round(sNormal.y * 63.0f, -63, 63) + 64;
		aiN[2] = Raster65Round(sNormal.z * 63.0f, -63, 63) + 64;
		mauiVertexA.Add((uint16)((uint16)aiItem.GetValue(i) * 6U));
		mauiVertexA.Add((uint16)uiCount);
		mauiVertexA.Add((uint16)(aiBone.GetValue(i) * 32));
		mauiVertexA.Add((uint16)(128 * (aiN[0] + aiN[1] + aiN[2])));
		mauiVertexB.Add((uint16)(aiN[0] << 9));
		mauiVertexB.Add((uint16)(aiN[1] << 9));
		mauiVertexB.Add((uint16)(aiN[2] << 9));
		mauiVertexB.Add(0);
		for (j = 1; j < uiCount; j++)
		{
			iWeight = aiWeight.GetValue(i + j);
			if (iWeight > 127)
			{
				iWeight = 127;
			}
			mauiExtras.Add((uint16)((uint16)aiItem.GetValue(i + j) * 6U));
			mauiExtras.Add((uint16)(iWeight << 9));
			mauiExtras.Add((uint16)(iWeight << 8));
			mauiExtras.Add(0);
		}
		if (uiVertex < pcCooked->masUVs.NumElements())
		{
			psUV = pcCooked->masUVs.Get(uiVertex);
			mauiU.Add((uint16)Raster65Round((psUV->x - floorf(psUV->x)) * 65536.0f, 0, 65535));
			mauiV.Add((uint16)Raster65Round((psUV->y - floorf(psUV->y)) * 65536.0f, 0, 65535));
		}
		else
		{
			mauiU.Add(0);
			mauiV.Add(0);
		}
	}

	//The opaque submeshes' triangles.
	for (i = 0; i < pcCooked->masSubmeshes.NumElements(); i++)
	{
		psSubmesh = pcCooked->masSubmeshes.Get(i);
		if (!psSubmesh->bTransparent && !psSubmesh->bAdditive)
		{
			for (j = 0; j < psSubmesh->uiNumIndices; j++)
			{
				mauiTriangles.Add((uint16)pcCooked->mauiIndices.GetValue(psSubmesh->uiFirstIndex + j));
			}
		}
	}

	cPart.Init(pcProgress, RASTER65_MAKE_VERTICES, WORK_PROGRESS_WHOLE);
	bTexture = MakeTexture(pcInstanceMesh, pcCooked);
	cPart.Step(1, 1);

	aiBoneItems.Kill();
	aiItem.Kill();
	aiWeight.Kill();
	aiBone.Kill();
	aiFirst.Kill();
	return bTexture;
}


//////////////////////////////////////////////////////////////////////////
//
// The instance mesh's palette now: each skin matrix's bind to world, or a
// rigid mesh's connection, then the bone that leaves a vertex with no
// weights where it was bound.  False if a connection or a skin matrix is
// missing.
//
//////////////////////////////////////////////////////////////////////////
static bool Raster65Palette(CInstanceMesh* pcInstanceMesh, CRaster65Mesh* pcMesh, CArrayFloat4x4* pasPalette)
{
	if (pcInstanceMesh->IsSkinned())
	{
		if (!pcInstanceMesh->GetPalette(pasPalette))
		{
			return false;
		}
	}
	else
	{
		pasPalette->ReInit();
		if ((pcInstanceMesh->mapConnections.NumElements() == 0) || pcInstanceMesh->mapConnections.Get(0).IsNull())
		{
			return false;
		}
		pasPalette->Add(&pcInstanceMesh->mapConnections.Get(0)->msWorldMatrix);
	}
	if (pasPalette->NumElements() < pcMesh->muiNumMatrices)
	{
		return false;
	}
	while (pasPalette->NumElements() < pcMesh->NumBones())
	{
		Float4x4Identity(pasPalette->Add());
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The time of the animation's first track that has keys' key nearest
// fTime, or fTime.  CConnectionAnimation::GetMatrix gives a key itself at
// its time, so a pose there decomposes, blends and composes nothing: the
// walk's tracks are keyed together at 60 a second, so it is at most 1/120
// of a second from fTime, which can't be seen.  A track keyed at other
// times blends as before.
//
//////////////////////////////////////////////////////////////////////////
float32 Raster65NearestKeyTime(CSceneAnimation* pcAnimation, float32 fTime)
{
	CConnectionAnimation*	pcTrack;
	size					uiTrack;
	size					i;
	float32					fNearest;
	float32					fDistance;
	float32					fBest;
	float32					fKey;

	for (uiTrack = 0; uiTrack < pcAnimation->mapTracks.NumElements(); uiTrack++)
	{
		pcTrack = pcAnimation->mapTracks.GetPlain(uiTrack);
		if (pcTrack->NumKeys() == 0)
		{
			continue;
		}
		fNearest = pcTrack->GetKey(0)->fTime;
		fBest = fabsf(fNearest - fTime);
		for (i = 1; i < pcTrack->NumKeys(); i++)
		{
			fKey = pcTrack->GetKey(i)->fTime;
			fDistance = fabsf(fKey - fTime);
			if (fDistance < fBest)
			{
				fBest = fDistance;
				fNearest = fKey;
			}
		}
		return fNearest;
	}
	return fTime;
}


//////////////////////////////////////////////////////////////////////////
//
// The instance mesh's bones as its connections pose them now, baked (see
// SRaster65BakedBone).
//
//////////////////////////////////////////////////////////////////////////
bool Raster65BakeBones(CInstanceMesh* pcInstanceMesh, CRaster65Mesh* pcMesh, SRaster65BakedBone* pasBones)
{
	CArrayFloat4x4		asPalette;
	SFloat4x4*			psMatrix;
	SRaster65BoneShape*	psShape;
	SRaster65BakedBone*	psBaked;
	SFloat32Vec3		asAxes[3];
	SFloat32Vec3		sUnit;
	SFloat32Vec3		sCentre;
	float32				fScale;
	float32				fViewScale;
	float32				fByteScale;
	size				uiBone;
	int					r;
	int					c;

	asPalette.Init();
	if (!Raster65Palette(pcInstanceMesh, pcMesh, &asPalette))
	{
		asPalette.Kill();
		return false;
	}
	fViewScale = pcMesh->msTurntable.fScale;
	for (uiBone = 0; uiBone < pcMesh->NumBones(); uiBone++)
	{
		psMatrix = asPalette.Get(uiBone);
		psShape = pcMesh->masBones.Get(uiBone);
		psBaked = &pasBones[uiBone];
		for (c = 0; c < 3; c++)
		{
			sUnit.Init((c == 0) ? 1.0f : 0.0f, (c == 1) ? 1.0f : 0.0f, (c == 2) ? 1.0f : 0.0f);
			Float32Vec3TransformNormal(&asAxes[c], &sUnit, psMatrix);
		}
		fScale = (sqrtf(Float32Vec3Dot(&asAxes[0], &asAxes[0])) + sqrtf(Float32Vec3Dot(&asAxes[1], &asAxes[1])) + sqrtf(Float32Vec3Dot(&asAxes[2], &asAxes[2]))) / 3.0f;
		if (fScale <= 0.0f)
		{
			fScale = 1.0f;
		}
		for (r = 0; r < 3; r++)
		{
			for (c = 0; c < 3; c++)
			{
				psBaked->aiTurn[r * 3 + c] = (int16)Raster65Round(((r == 0) ? asAxes[c].x : ((r == 1) ? asAxes[c].y : asAxes[c].z)) / fScale * 16384.0f, -16384, 16384);
			}
		}
		fByteScale = 4.0f * fViewScale * psShape->fStep;
		for (c = 0; c < 3; c++)
		{
			psBaked->aiAcross[c] = (int16)Raster65Round(asAxes[c].x * fByteScale * 128.0f, -32767, 32767);
			psBaked->aiTowards[c] = (int16)Raster65Round(asAxes[c].z * fByteScale * 128.0f, -32767, 32767);
			psBaked->aiUp[c] = (int16)Raster65Round(asAxes[c].y * fByteScale, -127, 127);
		}
		Float32Vec3TransformCoord(&sCentre, &psShape->sCentre, psMatrix);
		psBaked->aiCentre[0] = (int16)Raster65Round((sCentre.x - pcMesh->msTurntable.sCentre.x) * fViewScale, -32767, 32767);
		psBaked->aiCentre[1] = (int16)Raster65Round((sCentre.y - pcMesh->msTurntable.sCentre.y) * fViewScale, -32767, 32767);
		psBaked->aiCentre[2] = (int16)Raster65Round((sCentre.z - pcMesh->msTurntable.sCentre.z) * fViewScale, -32767, 32767);
	}
	asPalette.Kill();
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A view of the turntable turned by fAngle, lit from above, to the right
// and in front.
//
//////////////////////////////////////////////////////////////////////////
void Raster65MakeView(SRaster65View* psView, SRaster65Turntable* psTurntable, float32 fAngle)
{
	SFloat32Vec3	sLight;
	float32			fCos;
	float32			fSin;

	fCos = cosf(fAngle);
	fSin = sinf(fAngle);
	psView->iCos = (int16)Raster65Round(fCos * 16384.0f, -16384, 16384);
	psView->iSin = (int16)Raster65Round(fSin * 16384.0f, -16384, 16384);
	sLight.Init(RASTER65_LIGHT_X, RASTER65_LIGHT_Y, RASTER65_LIGHT_Z);
	Float32Vec3Normalise(&sLight, &sLight);
	psView->aiLight[0] = (int16)Raster65Round((fCos * sLight.x - fSin * sLight.z) * RASTER65_LIGHT_SCALE * 128.0f, -16384, 16384);
	psView->aiLight[1] = (int16)Raster65Round(sLight.y * RASTER65_LIGHT_SCALE * 128.0f, -16384, 16384);
	psView->aiLight[2] = (int16)Raster65Round((fSin * sLight.x + fCos * sLight.z) * RASTER65_LIGHT_SCALE * 128.0f, -16384, 16384);
	psView->iDistance = psTurntable->iDistance;
}
