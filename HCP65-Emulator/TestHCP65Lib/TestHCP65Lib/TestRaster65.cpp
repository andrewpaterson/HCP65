#include <math.h>
#include <string.h>
#include "BaseLib/FileUtil.h"
#include "BaseLib/GlobalDataTypesIO.h"
#include "BaseLib/NullAllocator.h"
#include "StandardLib/Objects.h"
#include "SupportLib/AnimationPlayer.h"
#include "SupportLib/Image.h"
#include "SupportLib/ImageAccessorCreator.h"
#include "SupportLib/MeshEditor.h"
#include "SupportLib/ImageChannel.h"
#include "SupportLib/ImageWriter.h"
#include "SupportLib/Instance.h"
#include "SupportLib/Scene.h"
#include "Raster65Lib/Raster65.h"
#include "Raster65Lib/Raster65Mesh.h"
#include "Raster65Lib/Raster65Jobs.h"
#include "TestLib/Assert.h"
#include "HCP65CoprocessorBuilder.h"
#include "HCP65KernalBuilder.h"
#include "TestHCP65Coprocessor.h"
#include "TestHCP65Kernal.h"
#include "TestRaster65.h"


#define TEST_RASTER65_GOOBER		".." _FS_ ".." _FS_ ".." _FS_ "DRGView" _FS_ "Scenes" _FS_ "GOOBER.DRG"
#define TEST_RASTER65_FIELD_OF_VIEW	0.9f
#define TEST_RASTER65_WALK			0.375f		//How far through its walk Goober is posed.
#define TEST_RASTER65_ANGLE			0.35f		//How far the turntable is turned, in radians.
#define TEST_RASTER65_GEOMETRY		".." _FS_ ".." _FS_ ".." _FS_ "Libraries" _FS_ "Raster65Lib" _FS_ "Programs" _FS_ "Raster65Geometry" _FS_ "Raster65Geometry.vcxproj"
#define TEST_RASTER65_PIXELS		".." _FS_ ".." _FS_ ".." _FS_ "Libraries" _FS_ "Raster65Lib" _FS_ "Programs" _FS_ "Raster65Pixels" _FS_ "Raster65Pixels.vcxproj"
#define TEST_RASTER65_STEP			1000		//Main processor cycles between looks at the coprocessors.
#define TEST_RASTER65_STEPS			40000
#define TEST_RASTER65_UNITS			(1 + RASTER65_BANDS)	//The coprocessors: the geometry on the first, the bands on the others,
#define TEST_RASTER65_ALL			((1 << TEST_RASTER65_UNITS) - 1)
#define TEST_RASTER65_PIXEL_UNITS	(TEST_RASTER65_ALL & ~1)
#define TEST_RASTER65_FAILED_COMMAND	99		//A command neither program has.


//A frame of direct colour pixels, as the bands make it.
static uint16	gauiTestRaster65Frame[RASTER65_WIDTH * RASTER65_HEIGHT];


//////////////////////////////////////////////////////////////////////////
//
// The small Goober posed at the key nearest fWalk of the way through his
// walk, as DRGView bakes its poses (Raster65NearestKeyTime).
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65PoseGoober(Ptr<CScene> pScene, float32 fWalk)
{
	Ptr<CAnimationPlayer>	pPlayer;

	pPlayer = OPMalloc<CAnimationPlayer>(pScene->mapAnimations.Get(0), pScene->mapInstances.Get(0), true);
	pPlayer->SetTime(Raster65NearestKeyTime(&pScene->mapAnimations.Get(0), (float32)(pScene->mapAnimations.Get(0)->GetDuration() * fWalk)));
	pPlayer->Apply();
	pScene->UpdateConnections();
}


//////////////////////////////////////////////////////////////////////////
//
// The small Goober read, posed fWalk of the way through his walk: his
// scene is in the root, and his one mesh in ppcInstanceMesh.
//
//////////////////////////////////////////////////////////////////////////
static Ptr<CScene> TestRaster65ReadGoober(float32 fWalk, CInstanceMesh** ppcInstanceMesh)
{
	Ptr<CScene>				pScene;
	Ptr<CInstance>			pInstance;
	bool					bRead;

	*ppcInstanceMesh = NULL;
	pScene = OPMallocHeldByRoot<CScene>();
	bRead = pScene->ReadFile(TEST_RASTER65_GOOBER);
	AssertTrue(bRead);
	if (!bRead)
	{
		return pScene;
	}
	AssertSize(1, pScene->mapInstances.NumElements());
	AssertSize(1, pScene->mapAnimations.NumElements());
	pInstance = pScene->mapInstances.Get(0);
	AssertSize(1, pInstance->mapMeshes.NumElements());
	TestRaster65PoseGoober(pScene, fWalk);
	*ppcInstanceMesh = &pInstance->mapMeshes.Get(0);
	return pScene;
}


//////////////////////////////////////////////////////////////////////////
//
// The band uiBand of the bin's (gsRaster65Bands) made the one the band
// stages draw, where the bin left its list.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65SetBand(uint16 uiBand)
{
	uint16	i;

	giRaster65BandRowTop = (int16)gsRaster65Bands.auiRows[uiBand];
	guiRaster65BandRows = (uint16)(gsRaster65Bands.auiRows[uiBand + 1] - gsRaster65Bands.auiRows[uiBand]);
	guiRaster65BandCount = gsRaster65Bands.auiCounts[uiBand];
	guiRaster65BandLeft = gsRaster65Bands.uiLeft;
	guiRaster65BandRight = gsRaster65Bands.uiRight;
	guiRaster65BandListOffset = 0;
	for (i = 0; i < uiBand; i++)
	{
		guiRaster65BandListOffset += (uint16)(gsRaster65Bands.auiCounts[i] * sizeof(uint16));
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The frame drawn by the C stages: the vertex stage, the bin, and each
// band in turn, its two planes put together again as direct colour
// pixels.  Outside the bands it is black.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65DrawFrame(void)
{
	uint16	uiBand;
	uint16*	puiFrame;
	size	i;

	Raster65Geometry();
	Raster65Bin();
	memset(gauiTestRaster65Frame, 0, sizeof(gauiTestRaster65Frame));
	for (uiBand = 0; uiBand < RASTER65_BANDS; uiBand++)
	{
		TestRaster65SetBand(uiBand);
		Raster65FindClear();
		Raster65ClearBand();
		Raster65Band();
		puiFrame = &gauiTestRaster65Frame[giRaster65BandRowTop * RASTER65_WIDTH];
		for (i = 0; i < (size)guiRaster65BandRows * RASTER65_WIDTH; i++)
		{
			puiFrame[i] = (uint16)(gauiRaster65BandIndices[i] | (gauiRaster65BandPalettes[i] << 8));
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The frame as a picture, its direct colour pixels as 8 bit channels.
//
//////////////////////////////////////////////////////////////////////////
static bool TestRaster65WriteFrame(const char* szFile)
{
	Ptr<CImage>	pImage;
	uint8*		puiPixel;
	uint16		uiColour;
	size		i;
	int32		iBlue;
	CChars		szName;
	bool		bWritten;

	pImage = OPMalloc<CImage>((uint32)RASTER65_WIDTH, (uint32)RASTER65_HEIGHT, PT_uint8, IMAGE_DIFFUSE_RED, IMAGE_DIFFUSE_GREEN, IMAGE_DIFFUSE_BLUE, CHANNEL_STOP);
	puiPixel = (uint8*)pImage->GetData();
	for (i = 0; i < RASTER65_WIDTH * RASTER65_HEIGHT; i++)
	{
		uiColour = gauiTestRaster65Frame[i];
		iBlue = uiColour ? (int32)((uiColour >> 10) & 0x1F) - 4 : 0;
		puiPixel[i * 3] = (uint8)(((uiColour & 0x1F) * 255 + 15) / 31);
		puiPixel[i * 3 + 1] = (uint8)((((uiColour >> 5) & 0x1F) * 255 + 15) / 31);
		puiPixel[i * 3 + 2] = (uint8)((iBlue * 255 + 13) / 27);
	}
	szName.Init(szFile);
	bWritten = WriteImage(pImage, szName.Text());
	szName.Kill();
	return bWritten;
}


//////////////////////////////////////////////////////////////////////////
//
// What reading a scene needs, and its scene let go and those undone.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65Begin(void)
{
	DataIOInit();
	ObjectsInit();
	ImageChannelDescriptorInit();
}


static void TestRaster65End(Ptr<CScene>& pScene)
{
	ORoot()->Remove(pScene);
	pScene = NULL;
	ImageChannelDescriptorKill();
	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
}


//////////////////////////////////////////////////////////////////////////
//
// A frame of pcMesh (made from pcInstanceMesh) drawn by the C stages on
// the PC as the instance is posed now, turned fAngle: the tables loaded,
// the bones baked and turned, the reciprocals and the light tables made.
//
//////////////////////////////////////////////////////////////////////////
static bool TestRaster65MakeFrame(CInstanceMesh* pcInstanceMesh, CRaster65Mesh* pcMesh, float32 fAngle)
{
	SRaster65BakedBone	asBones[RASTER65_MAX_BONES];
	SRaster65View		sView;

	pcMesh->Load();
	if (!Raster65BakeBones(pcInstanceMesh, pcMesh, asBones))
	{
		return false;
	}
	Raster65MakeView(&sView, &pcMesh->msTurntable, fAngle);
	Raster65BoneWords(asBones, (uint16)pcMesh->NumBones(), &sView, gauiRaster65Bones, gauiRaster65BoneFlags);
	Raster65MakeDepthReciprocals(pcMesh->msTurntable.uiFocal);
	Raster65MakeRowReciprocals();
	Raster65MakePixelTables();
	TestRaster65DrawFrame();
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The small Goober drawn on the PC as DRGView draws him: his tables made
// fMakeWalk of the way through his walk, then posed at fPoseWalk and
// turned fAngle.  The frame's direct colour pixels in puiFrame
// (RASTER65_WIDTH by RASTER65_HEIGHT); false if he couldn't be read.
//
//////////////////////////////////////////////////////////////////////////
bool TestRaster65DrawGoober(float32 fMakeWalk, float32 fPoseWalk, float32 fAngle, uint16* puiFrame)
{
	Ptr<CScene>		pScene;
	CInstanceMesh*	pcInstanceMesh;
	CRaster65Mesh	cMesh;
	bool			bDrawn;

	TestRaster65Begin();
	bDrawn = false;
	pScene = TestRaster65ReadGoober(fMakeWalk, &pcInstanceMesh);
	if (pcInstanceMesh)
	{
		cMesh.Init();
		bDrawn = cMesh.Make(pcInstanceMesh, TEST_RASTER65_FIELD_OF_VIEW);
		if (bDrawn)
		{
			TestRaster65PoseGoober(pScene, fPoseWalk);
			bDrawn = TestRaster65MakeFrame(pcInstanceMesh, &cMesh, fAngle);
			memcpy(puiFrame, gauiTestRaster65Frame, sizeof(gauiTestRaster65Frame));
		}
		cMesh.Kill();
	}
	TestRaster65End(pScene);
	return bDrawn;
}


//////////////////////////////////////////////////////////////////////////
//
// The mesh's texture planes are its material's diffuse image, each byte
// made 5 bits, read here through an accessor a texel at a time as
// MakeTexture did before it read rows.  The small Goober's image is 256
// by 256 RGB bytes, so it needs no resampling.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65CheckTexture(CInstanceMesh* pcInstanceMesh, CRaster65Mesh* pcMesh)
{
	Ptr<CMesh>				pMesh;
	Ptr<CImage>				pImage;
	CImageAccessorCreator	cCreator;
	CImageAccessor*			pcAccessor;
	uint8*					puiTexel;
	size					i;
	size					uiDiffering;
	size					uiNotFirst;
	int32					x;
	int32					y;
	lsize					uiTexel;

	pMesh = pcInstanceMesh->mpEditor->GetOutput();
	for (i = 0; (i < pMesh->mcMaterials.mapMaterials.NumElements()) && pImage.IsNull(); i++)
	{
		pImage = pMesh->mcMaterials.mapMaterials.Get(i)->GetImage(MI_Diffuse)->mpImage;
	}
	AssertTrue(pImage.IsNotNull());
	if (pImage.IsNull())
	{
		return;
	}
	AssertInt(RASTER65_TEXTURE_SIZE, pImage->GetWidth());
	AssertInt(RASTER65_TEXTURE_SIZE, pImage->GetHeight());

	cCreator.Init(&pImage);
	cCreator.AddAccess(IMAGE_DIFFUSE_RED, IMAGE_DIFFUSE_GREEN, IMAGE_DIFFUSE_BLUE, PT_uint8);
	pcAccessor = cCreator.CreateAndKill();
	AssertNotNull(pcAccessor);
	if (pcAccessor == NULL)
	{
		return;
	}
	uiDiffering = 0;
	uiNotFirst = 0;
	uiTexel = 0;
	for (y = 0; y < RASTER65_TEXTURE_SIZE; y++)
	{
		for (x = 0; x < RASTER65_TEXTURE_SIZE; x++)
		{
			puiTexel = (uint8*)pcAccessor->Get(x, y);
			if ((pcMesh->mauiTextureRed.GetValue(uiTexel) != (puiTexel[0] * 31 + 127) / 255) ||
				(pcMesh->mauiTextureGreen.GetValue(uiTexel) != (puiTexel[1] * 31 + 127) / 255) ||
				(pcMesh->mauiTextureBlue.GetValue(uiTexel) != (puiTexel[2] * 31 + 127) / 255))
			{
				uiDiffering++;
			}
			if (pcMesh->mauiTextureRed.GetValue(uiTexel) != pcMesh->mauiTextureRed.GetValue(0))
			{
				uiNotFirst++;
			}
			uiTexel++;
		}
	}
	pcAccessor->Kill();
	AssertSize(0, uiDiffering);
	AssertTrue(uiNotFirst > 1000);
}


//////////////////////////////////////////////////////////////////////////
//
// The small Goober's tables (DRGView/Scenes/GOOBER.DRG, DRGShrink's): his
// vertices, triangles, bones and items, the turntable that fits him on
// the screen, and his texture.  A mesh with no editor makes none, nor does
// one without the memory for a plane of its texture, until it has it.
//
//////////////////////////////////////////////////////////////////////////
void TestRaster65Mesh(void)
{
	Ptr<CScene>			pScene;
	Ptr<CInstanceMesh>	pEmpty;
	CInstanceMesh*		pcInstanceMesh;
	CRaster65Mesh		cMesh;

	TestRaster65Begin();
	pScene = TestRaster65ReadGoober(TEST_RASTER65_WALK, &pcInstanceMesh);
	AssertNotNull(pcInstanceMesh);
	if (pcInstanceMesh)
	{
		cMesh.Init();
		AssertTrue(cMesh.Make(pcInstanceMesh, TEST_RASTER65_FIELD_OF_VIEW));
		AssertString("", cMesh.mszError.Text());
		printf("Raster65: %d vertices, %d triangles, %d bones, %d items, %d runs, %d clamped; scale %f, distance %d, focal %d\n", (int)cMesh.NumVertices(), (int)cMesh.NumTriangles(), (int)cMesh.NumBones(), (int)cMesh.NumItems(), (int)cMesh.mauiRuns.NumElements() / 2, (int)cMesh.muiClamped, cMesh.msTurntable.fScale, cMesh.msTurntable.iDistance, cMesh.msTurntable.uiFocal);
		AssertSize(1346, cMesh.NumVertices());
		AssertSize(1532, cMesh.NumTriangles());
		AssertSize(67, cMesh.NumBones());
		AssertSize(0, cMesh.muiClamped);
		AssertSize(RASTER65_TEXELS, cMesh.mauiTextureRed.NumElements());
		TestRaster65CheckTexture(pcInstanceMesh, &cMesh);

		pEmpty = OPMalloc<CInstanceMesh>(Ptr<CMeshEditor>());
		AssertFalse(cMesh.Make(&pEmpty, TEST_RASTER65_FIELD_OF_VIEW));
		AssertString("The instance has no mesh.", cMesh.mszError.Text());
		pEmpty = NULL;

		cMesh.mauiTextureBlue.Kill();
		cMesh.mauiTextureBlue.Init(&gcNullAllocator);
		AssertFalse(cMesh.Make(pcInstanceMesh, TEST_RASTER65_FIELD_OF_VIEW));
		AssertString("There isn't the memory for the mesh's texture.", cMesh.mszError.Text());
		cMesh.mauiTextureBlue.Kill();
		cMesh.mauiTextureBlue.Init();
		AssertTrue(cMesh.Make(pcInstanceMesh, TEST_RASTER65_FIELD_OF_VIEW));
		AssertString("", cMesh.mszError.Text());
		TestRaster65CheckTexture(pcInstanceMesh, &cMesh);
		cMesh.Kill();
	}
	TestRaster65End(pScene);
}


//////////////////////////////////////////////////////////////////////////
//
// A pose's bone words, seen from fAngle, against the same sums in
// floating point from the bones' turns: each matrix byte, light and centre
// is within one (the furthest off in *pfFurthest), and the offset words
// are the bytes' sums.  A bone's size isn't kept, so it is found from its
// scaled rows, which must then all be its turn's times it.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65CheckBoneWords(CRaster65Mesh* pcMesh, SRaster65BakedBone* pasBones, float32 fAngle, float64* pfFurthest)
{
	uint16				auiBones[RASTER65_MAX_BONES * RASTER65_BONE_WORDS];
	uint16				auiFlags[RASTER65_MAX_BONES * RASTER65_BONE_WORDS];
	SRaster65BakedBone*	psBone;
	SRaster65View		sView;
	SRaster65View		sUnturned;
	uint16*				puiBones;
	uint16*				puiFlags;
	float64				afRows[3][3];
	float64				afTurned[3][3];
	float64				afExpected[4];
	float64				fCos;
	float64				fSin;
	float64				fSize;
	float64				fSquares;
	float64				fDifference;
	int					iByte;
	int					iSum;
	int					iLightSum;
	size				uiBone;
	int					r;
	int					c;

	fCos = cos((float64)fAngle);
	fSin = sin((float64)fAngle);
	Raster65MakeView(&sView, &pcMesh->msTurntable, fAngle);
	Raster65MakeView(&sUnturned, &pcMesh->msTurntable, 0.0f);
	Raster65BoneWords(pasBones, (uint16)pcMesh->NumBones(), &sView, auiBones, auiFlags);
	for (uiBone = 0; uiBone < pcMesh->NumBones(); uiBone++)
	{
		psBone = &pasBones[uiBone];
		puiBones = &auiBones[uiBone * RASTER65_BONE_WORDS];
		puiFlags = &auiFlags[uiBone * RASTER65_BONE_WORDS];

		fSize = 0.0;
		fSquares = 0.0;
		for (c = 0; c < 3; c++)
		{
			for (r = 0; r < 3; r++)
			{
				afRows[r][c] = psBone->aiTurn[r * 3 + c] / 16384.0;
			}
			fSize += (psBone->aiAcross[c] * afRows[0][c] + psBone->aiTowards[c] * afRows[2][c]) / 128.0;
			fSquares += afRows[0][c] * afRows[0][c] + afRows[2][c] * afRows[2][c];
		}
		fSize /= fSquares;
		for (c = 0; c < 3; c++)
		{
			AssertTrue(fabs(psBone->aiAcross[c] / 128.0 - afRows[0][c] * fSize) < 0.02);
			AssertTrue(fabs(psBone->aiTowards[c] / 128.0 - afRows[2][c] * fSize) < 0.02);

			//Turned about the vertical; the matrix's rows are then right, up and away from the eye.
			afTurned[0][c] = fCos * afRows[0][c] + fSin * afRows[2][c];
			afTurned[1][c] = afRows[1][c];
			afTurned[2][c] = fCos * afRows[2][c] - fSin * afRows[0][c];
		}

		iLightSum = 0;
		for (r = 0; r < 3; r++)
		{
			iSum = 0;
			for (c = 0; c < 3; c++)
			{
				//The byte's top bit is its flag.
				AssertInt(0, puiFlags[r * 3 + c] & 0x7FFF);
				iByte = (puiBones[r * 3 + c] >> 9) | (puiFlags[r * 3 + c] >> 8);
				iSum += iByte;
				fDifference = fabs(iByte - 128 - ((r == 2) ? -1.0 : 1.0) * afTurned[r][c] * fSize);
				*pfFurthest = (fDifference > *pfFurthest) ? fDifference : *pfFurthest;
			}
			AssertInt((uint16)(49152 - 128 * iSum), puiFlags[9 + r]);

			//The light, for the bone's space's axis r: how much of the turned axis is along it.
			iByte = puiBones[12 + r] >> 1;
			iLightSum += iByte;
			afExpected[3] = (afTurned[0][r] * sUnturned.aiLight[0] + afTurned[1][r] * sUnturned.aiLight[1] + afTurned[2][r] * sUnturned.aiLight[2]) / 128.0;
			fDifference = fabs(iByte - 128 - afExpected[3]);
			*pfFurthest = (fDifference > *pfFurthest) ? fDifference : *pfFurthest;
		}
		AssertInt((uint16)(24576 - 64 * iLightSum), puiBones[15]);

		afExpected[0] = fCos * psBone->aiCentre[0] + fSin * psBone->aiCentre[2];
		afExpected[1] = psBone->aiCentre[1];
		afExpected[2] = sView.iDistance - (fCos * psBone->aiCentre[2] - fSin * psBone->aiCentre[0]);
		for (r = 0; r < 3; r++)
		{
			AssertTrue(fabs((int16)puiBones[9 + r] - afExpected[r]) < 2.0);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The small Goober's bones in two poses, from all the way round: a byte is
// the nearest whole number, or the next where the exact one is nearly
// between them.
//
//////////////////////////////////////////////////////////////////////////
void TestRaster65BoneWords(void)
{
	Ptr<CScene>			pScene;
	CInstanceMesh*		pcInstanceMesh;
	CRaster65Mesh		cMesh;
	SRaster65BakedBone	asBones[RASTER65_MAX_BONES];
	float64				fFurthest;
	int					iPose;
	int					i;

	TestRaster65Begin();
	pScene = TestRaster65ReadGoober(0.0f, &pcInstanceMesh);
	AssertNotNull(pcInstanceMesh);
	if (pcInstanceMesh)
	{
		cMesh.Init();
		AssertTrue(cMesh.Make(pcInstanceMesh, TEST_RASTER65_FIELD_OF_VIEW));
		fFurthest = 0.0;
		for (iPose = 0; iPose < 2; iPose++)
		{
			TestRaster65PoseGoober(pScene, iPose ? TEST_RASTER65_WALK : 0.0f);
			AssertTrue(Raster65BakeBones(pcInstanceMesh, &cMesh, asBones));
			for (i = -8; i <= 8; i++)
			{
				TestRaster65CheckBoneWords(&cMesh, asBones, (float32)i * 0.4f, &fFurthest);
			}
		}
		printf("Raster65: a bone's bytes at most %f from the exact ones\n", fFurthest);
		AssertTrue(fFurthest < 0.55);
		cMesh.Kill();
	}
	TestRaster65End(pScene);
}


//////////////////////////////////////////////////////////////////////////
//
// A box two across, its corners at -1 and 1, twelve faces; with bSkinned
// the corners with x of 1 weighted to the skin's one matrix and the
// others with no weights, the matrix's bone the instance's connection.
// The instance mesh, with one connection where it is.
//
//////////////////////////////////////////////////////////////////////////
static Ptr<CInstanceMesh> TestRaster65Box(bool bSkinned)
{
	static const int	aiFaces[12][3] = { { 0, 2, 1 }, { 1, 2, 3 }, { 4, 5, 6 }, { 5, 7, 6 }, { 0, 1, 4 }, { 1, 5, 4 },
										   { 2, 6, 3 }, { 3, 6, 7 }, { 0, 4, 2 }, { 2, 4, 6 }, { 1, 3, 5 }, { 3, 7, 5 } };
	Ptr<CMesh>			pMesh;
	Ptr<CMeshEditor>	pEditor;
	Ptr<CInstanceMesh>	pInstanceMesh;
	Ptr<CBone>			pBone;
	SFloat4x4			sIdentity;
	CMeshSkinVert*		pcVert;
	SSkinWeight*		psWeight;
	int					i;

	pMesh = OPMalloc<CMesh>();
	pMesh->mcSkin.mbInUse = bSkinned;
	for (i = 0; i < 8; i++)
	{
		pMesh->AddCorner((i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f, (i & 4) ? 1.0f : -1.0f);
		if (bSkinned && (i & 1))
		{
			pcVert = pMesh->mcSkin.mcSkinVerts.Get(pMesh->NumCorners() - 1);
			psWeight = pcVert->mcWeights.Add();
			psWeight->fWeight = 1.0f;
			psWeight->iMatrix = 0;
		}
	}
	for (i = 0; i < 12; i++)
	{
		pMesh->AddFace(aiFaces[i][0], aiFaces[i][1], aiFaces[i][2]);
	}
	if (bSkinned)
	{
		sIdentity.Identity();
		pBone = OPMalloc<CBone>("Bone", Ptr<CBone>(), &sIdentity, 0);
		pMesh->mcSkin.mapBones.Add(pBone);
		pMesh->mcSkin.mcInverseSkinMatricies.Add(&sIdentity);
	}
	pEditor = OPMalloc<CMeshEditor>(pMesh);
	pInstanceMesh = OPMallocHeldByRoot<CInstanceMesh>(pEditor);
	pInstanceMesh->mapConnections.Add(OPMalloc<CConnection>());
	return pInstanceMesh;
}


//////////////////////////////////////////////////////////////////////////
//
// See the header.
//
//////////////////////////////////////////////////////////////////////////
bool TestRaster65WriteStrip(const char* szFile, int iVertices)
{
	Ptr<CScene>			pScene;
	Ptr<CInstance>		pInstance;
	Ptr<CInstanceMesh>	pInstanceMesh;
	Ptr<CMesh>			pMesh;
	int					i;
	bool				bResult;

	TestRaster65Begin();
	pMesh = OPMalloc<CMesh>();
	for (i = 0; i < iVertices; i++)
	{
		pMesh->AddCorner((float32)(i / 2), (float32)(i & 1), 0.0f);
	}
	for (i = 0; i < iVertices - 2; i++)
	{
		pMesh->AddFace(i, i + 1, i + 2);
	}
	pInstance = OPMalloc<CInstance>();
	pInstance->mapConnections.Add(OPMalloc<CConnection>());
	pInstanceMesh = OPMalloc<CInstanceMesh>(OPMalloc<CMeshEditor>(pMesh));
	pInstanceMesh->mapConnections.Add(pInstance->mapConnections.Get(0));
	pInstance->mapMeshes.Add(pInstanceMesh);
	pScene = OPMallocHeldByRoot<CScene>();
	pScene->mapInstances.Add(pInstance);
	bResult = pScene->WriteFile(szFile);
	pInstanceMesh = NULL;
	pInstance = NULL;
	pMesh = NULL;
	TestRaster65End(pScene);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The non-black pixels of the frame TestRaster65DrawFrame drew.
//
//////////////////////////////////////////////////////////////////////////
static size TestRaster65CountDrawn(void)
{
	size	i;
	size	uiDrawn;

	uiDrawn = 0;
	for (i = 0; i < RASTER65_WIDTH * RASTER65_HEIGHT; i++)
	{
		if (gauiTestRaster65Frame[i] != 0)
		{
			uiDrawn++;
		}
	}
	return uiDrawn;
}


//////////////////////////////////////////////////////////////////////////
//
// A rigid mesh (one not skinned): one bone, its instance mesh's first
// connection, and every vertex its item.  It has no material, so no
// image: its texture is one colour.  It is drawn; with no connection its
// bones can't be baked.
//
//////////////////////////////////////////////////////////////////////////
void TestRaster65Rigid(void)
{
	Ptr<CScene>			pNone;
	Ptr<CInstanceMesh>	pBox;
	CRaster65Mesh		cMesh;
	SRaster65BakedBone	asBones[RASTER65_MAX_BONES];
	size				i;
	size				uiDiffering;

	TestRaster65Begin();
	pBox = TestRaster65Box(false);
	AssertFalse(pBox->IsSkinned());
	cMesh.Init();
	AssertTrue(cMesh.Make(&pBox, TEST_RASTER65_FIELD_OF_VIEW));
	AssertString("", cMesh.mszError.Text());
	AssertSize(8, cMesh.NumVertices());
	AssertSize(12, cMesh.NumTriangles());
	AssertSize(1, cMesh.muiNumMatrices);
	AssertSize(1, cMesh.NumBones());
	AssertSize(8, cMesh.NumItems());

	AssertSize(RASTER65_TEXELS, cMesh.mauiTextureRed.NumElements());
	uiDiffering = 0;
	for (i = 1; i < RASTER65_TEXELS; i++)
	{
		if ((cMesh.mauiTextureRed.GetValue(i) != cMesh.mauiTextureRed.GetValue(0)) || (cMesh.mauiTextureGreen.GetValue(i) != cMesh.mauiTextureGreen.GetValue(0)) ||
			(cMesh.mauiTextureBlue.GetValue(i) != cMesh.mauiTextureBlue.GetValue(0)))
		{
			uiDiffering++;
		}
	}
	AssertSize(0, uiDiffering);

	AssertTrue(TestRaster65MakeFrame(&pBox, &cMesh, TEST_RASTER65_ANGLE));
	AssertTrue(TestRaster65CountDrawn() > 1000);

	pBox->mapConnections.RemoveAll();
	AssertFalse(Raster65BakeBones(&pBox, &cMesh, asBones));
	cMesh.Kill();
	ORoot()->Remove(pBox);
	pBox = NULL;
	TestRaster65End(pNone);
}


//////////////////////////////////////////////////////////////////////////
//
// A skinned mesh whose corners with x of -1 have no weights: they are
// given a bone of their own, after the skin's one matrix, that leaves
// them where they were bound.  Two bones, every vertex one item, and it
// is drawn.
//
//////////////////////////////////////////////////////////////////////////
void TestRaster65Unweighted(void)
{
	Ptr<CScene>			pNone;
	Ptr<CInstanceMesh>	pBox;
	CRaster65Mesh		cMesh;

	TestRaster65Begin();
	pBox = TestRaster65Box(true);
	AssertTrue(pBox->IsSkinned());
	cMesh.Init();
	AssertTrue(cMesh.Make(&pBox, TEST_RASTER65_FIELD_OF_VIEW));
	AssertString("", cMesh.mszError.Text());
	AssertSize(8, cMesh.NumVertices());
	AssertSize(1, cMesh.muiNumMatrices);
	AssertSize(2, cMesh.NumBones());
	AssertSize(8, cMesh.NumItems());

	AssertTrue(TestRaster65MakeFrame(&pBox, &cMesh, TEST_RASTER65_ANGLE));
	AssertTrue(TestRaster65CountDrawn() > 1000);
	cMesh.Kill();
	ORoot()->Remove(pBox);
	pBox = NULL;
	TestRaster65End(pNone);
}


//////////////////////////////////////////////////////////////////////////
//
// A screen vertex at x and y (pixels on the screen, in subpixels) and
// depth z.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65SetVertex(uint16 uiVertex, int16 x, int16 y, uint16 z)
{
	memset(&gasRaster65Screen[uiVertex], 0, sizeof(SRaster65Vertex));
	gasRaster65Screen[uiVertex].x = x;
	gasRaster65Screen[uiVertex].y = y;
	gasRaster65Screen[uiVertex].z = z;
}


//////////////////////////////////////////////////////////////////////////
//
// The next of a sequence of numbers, the same on every machine.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestRaster65Random(uint32* puiSeed)
{
	*puiSeed = *puiSeed * 1664525 + 1013904223;
	return *puiSeed >> 8;
}


//////////////////////////////////////////////////////////////////////////
//
// What a division of the screen must be: the bands' rows one after another,
// all from uiTop to before uiEnd, none with more than RASTER65_BAND_ROWS.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65CheckDivision(uint16 uiTop, uint16 uiEnd)
{
	uint16	i;

	AssertInt(uiTop, gsRaster65Bands.auiRows[0]);
	AssertInt(uiEnd, gsRaster65Bands.auiRows[RASTER65_BANDS]);
	for (i = 0; i < RASTER65_BANDS; i++)
	{
		AssertTrue(gsRaster65Bands.auiRows[i] <= gsRaster65Bands.auiRows[i + 1]);
		AssertTrue(gsRaster65Bands.auiRows[i + 1] - gsRaster65Bands.auiRows[i] <= RASTER65_BAND_ROWS);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The bin keeps a triangle that faces the eye with every corner drawable,
// in the list of each band it has rows in: not one facing away, one with
// a corner off the screen or one too near.  The bands divide the rows
// drawn in, with those where more is drawn in smaller bands, also when the
// last can't have all the rows it would, and the columns drawn in have one more each side.  With nothing drawn there are
// none.
//
//////////////////////////////////////////////////////////////////////////
void TestRaster65Bin(void)
{
	static const uint16	auiTriangles[] = { 0, 1, 2,		//Rows 100 to 199.
										   0, 2, 1,		//Facing away.
										   3, 1, 2,		//A corner left of the screen.
										   7, 1, 2,		//A corner too near.
										   4, 5, 6 };	//Rows 10 to 19.
	uint16*				puiList;
	uint16				uiBand;
	uint16				uiTriangle;
	uint16				uiTop;
	uint16				uiEnd;
	uint16				i;

	Raster65MakeRowReciprocals();
	guiRaster65NumTriangles = 0;
	Raster65Bin();
	TestRaster65CheckDivision(0, 0);
	AssertInt(0, gsRaster65Bands.uiLeft);
	AssertInt(0, gsRaster65Bands.uiRight);

	TestRaster65SetVertex(0, 100 * RASTER65_SUBPIXELS, 100 * RASTER65_SUBPIXELS, 1000);
	TestRaster65SetVertex(1, 100 * RASTER65_SUBPIXELS, 200 * RASTER65_SUBPIXELS, 1000);
	TestRaster65SetVertex(2, 200 * RASTER65_SUBPIXELS, 100 * RASTER65_SUBPIXELS, 1000);
	TestRaster65SetVertex(3, -RASTER65_SUBPIXELS, 100 * RASTER65_SUBPIXELS, 1000);
	TestRaster65SetVertex(4, 10 * RASTER65_SUBPIXELS, 10 * RASTER65_SUBPIXELS, 1000);
	TestRaster65SetVertex(5, 10 * RASTER65_SUBPIXELS, 20 * RASTER65_SUBPIXELS, 1000);
	TestRaster65SetVertex(6, 20 * RASTER65_SUBPIXELS, 10 * RASTER65_SUBPIXELS, 1000);
	TestRaster65SetVertex(7, 110 * RASTER65_SUBPIXELS, 110 * RASTER65_SUBPIXELS, RASTER65_NEAREST - 1);
	memcpy(gauiRaster65Triangles, auiTriangles, sizeof(auiTriangles));
	guiRaster65NumTriangles = (uint16)(sizeof(auiTriangles) / (3 * sizeof(uint16)));

	Raster65Bin();
	TestRaster65CheckDivision(10, 200);
	AssertInt(9, gsRaster65Bands.uiLeft);
	AssertInt(201, gsRaster65Bands.uiRight);
	puiList = gauiRaster65BandTriangles;
	for (uiBand = 0; uiBand < RASTER65_BANDS; uiBand++)
	{
		uiTop = gsRaster65Bands.auiRows[uiBand];
		uiEnd = gsRaster65Bands.auiRows[uiBand + 1];
		i = 0;
		for (uiTriangle = 0; uiTriangle < guiRaster65NumTriangles; uiTriangle++)
		{
			if (((uiTriangle == 0) && (uiTop < 200) && (uiEnd > 100)) || ((uiTriangle == 4) && (uiTop < 20) && (uiEnd > 10)))
			{
				AssertInt(uiTriangle, puiList[i]);
				i++;
			}
		}
		AssertInt(i, gsRaster65Bands.auiCounts[uiBand]);
		puiList += i;
	}

	//All of the drawing in rows 100 to 119 (each triangle drawn many times): so are the bands, a third of it in each.
	for (i = 0; i < RASTER65_MAX_TRIANGLES; i++)
	{
		gauiRaster65Triangles[i * 3] = 0;
		gauiRaster65Triangles[i * 3 + 1] = 1;
		gauiRaster65Triangles[i * 3 + 2] = 2;
	}
	TestRaster65SetVertex(1, 100 * RASTER65_SUBPIXELS, 120 * RASTER65_SUBPIXELS, 1000);
	guiRaster65NumTriangles = RASTER65_MAX_TRIANGLES;
	Raster65Bin();
	TestRaster65CheckDivision(100, 120);
	AssertInt(107, gsRaster65Bands.auiRows[1]);
	AssertInt(113, gsRaster65Bands.auiRows[2]);
	for (i = 0; i < RASTER65_BANDS; i++)
	{
		AssertInt(RASTER65_MAX_TRIANGLES, gsRaster65Bands.auiCounts[i]);
	}

	//And one triangle in rows 1 to 238: the edges are as near to those as the most rows a band may have lets them.
	gauiRaster65Triangles[0] = 4;
	gauiRaster65Triangles[1] = 5;
	TestRaster65SetVertex(4, 100 * RASTER65_SUBPIXELS, RASTER65_SUBPIXELS, 1000);
	TestRaster65SetVertex(5, 100 * RASTER65_SUBPIXELS, (RASTER65_HEIGHT - 1) * RASTER65_SUBPIXELS, 1000);
	Raster65Bin();
	TestRaster65CheckDivision(1, RASTER65_HEIGHT - 1);
	AssertInt(1 + RASTER65_BAND_ROWS, gsRaster65Bands.auiRows[1]);
	AssertInt(RASTER65_HEIGHT - 1 - RASTER65_BAND_ROWS, gsRaster65Bands.auiRows[2]);
	AssertInt(RASTER65_MAX_TRIANGLES, gsRaster65Bands.auiCounts[0]);
	AssertInt(RASTER65_MAX_TRIANGLES, gsRaster65Bands.auiCounts[1]);
	AssertInt(1, gsRaster65Bands.auiCounts[2]);

	//With nearly all of it in rows 1 to 40 of 200, the last band has as many rows as it can, and the first two share those.
	TestRaster65SetVertex(5, 100 * RASTER65_SUBPIXELS, 201 * RASTER65_SUBPIXELS, 1000);
	for (i = 1; i < RASTER65_MAX_TRIANGLES; i++)
	{
		gauiRaster65Triangles[i * 3] = (uint16)(10 + (i % 4) * 3);
		gauiRaster65Triangles[i * 3 + 1] = (uint16)(11 + (i % 4) * 3);
		gauiRaster65Triangles[i * 3 + 2] = (uint16)(12 + (i % 4) * 3);
	}
	for (i = 0; i < 4; i++)
	{
		TestRaster65SetVertex((uint16)(10 + i * 3), 100 * RASTER65_SUBPIXELS, (int16)((1 + i * 10) * RASTER65_SUBPIXELS), 1000);
		TestRaster65SetVertex((uint16)(11 + i * 3), 100 * RASTER65_SUBPIXELS, (int16)((11 + i * 10) * RASTER65_SUBPIXELS), 1000);
		TestRaster65SetVertex((uint16)(12 + i * 3), 110 * RASTER65_SUBPIXELS, (int16)((1 + i * 10) * RASTER65_SUBPIXELS), 1000);
	}
	Raster65Bin();
	TestRaster65CheckDivision(1, 201);
	AssertInt(21, gsRaster65Bands.auiRows[1]);
	AssertInt(201 - RASTER65_BAND_ROWS, gsRaster65Bands.auiRows[2]);
}


//////////////////////////////////////////////////////////////////////////
//
// A frame of the small Goober drawn by the C stages on the PC, written
// as Output/Raster65Goober.png to be looked at.
//
//////////////////////////////////////////////////////////////////////////
void TestRaster65Frame(void)
{
	Ptr<CScene>		pScene;
	CInstanceMesh*	pcInstanceMesh;
	CRaster65Mesh	cMesh;
	size			i;
	size			uiCovered;
	size			uiOutside;		//Pixels drawn outside the bin's columns.
	CFileUtil		cFileUtil;

	TestRaster65Begin();
	pScene = TestRaster65ReadGoober(TEST_RASTER65_WALK, &pcInstanceMesh);
	if (pcInstanceMesh)
	{
		cMesh.Init();
		AssertTrue(cMesh.Make(pcInstanceMesh, TEST_RASTER65_FIELD_OF_VIEW));
		AssertTrue(TestRaster65MakeFrame(pcInstanceMesh, &cMesh, TEST_RASTER65_ANGLE));
		printf("Raster65: columns %d to %d, bands of rows %d to %d, to %d and to %d, of %d, %d and %d triangles\n", gsRaster65Bands.uiLeft, gsRaster65Bands.uiRight, gsRaster65Bands.auiRows[0], gsRaster65Bands.auiRows[1], gsRaster65Bands.auiRows[2], gsRaster65Bands.auiRows[3],
			gsRaster65Bands.auiCounts[0], gsRaster65Bands.auiCounts[1], gsRaster65Bands.auiCounts[2]);
		uiCovered = 0;
		uiOutside = 0;
		for (i = 0; i < RASTER65_WIDTH * RASTER65_HEIGHT; i++)
		{
			if (gauiTestRaster65Frame[i] != 0)
			{
				uiCovered++;
				uiOutside += ((i % RASTER65_WIDTH < gsRaster65Bands.uiLeft) || (i % RASTER65_WIDTH >= gsRaster65Bands.uiRight)) ? 1 : 0;
			}
		}
		AssertSize(0, uiOutside);
		printf("Raster65: %d pixels covered\n", (int)uiCovered);
		AssertTrue(uiCovered > 5000);
		cFileUtil.TouchDir("Output");
		AssertTrue(TestRaster65WriteFrame("Output" _FS_ "Raster65Goober.png"));
		cMesh.Kill();
	}
	TestRaster65End(pScene);
}


//////////////////////////////////////////////////////////////////////////
//
// A 32 bit value in a coprocessor's memory, and bytes copied in and out.
//
//////////////////////////////////////////////////////////////////////////
static uint32 TestRaster65Read32(CHCP65CoprocessorBoard* pcBoard, int iCoprocessor, uint32 uiAddress)
{
	uint8*	puiMemory;

	puiMemory = pcBoard->GetMemory(iCoprocessor) + uiAddress;
	return (uint32)puiMemory[0] | ((uint32)puiMemory[1] << 8) | ((uint32)puiMemory[2] << 16) | ((uint32)puiMemory[3] << 24);
}


static void TestRaster65Write(CHCP65CoprocessorBoard* pcBoard, int iCoprocessor, uint32 uiAddress, const void* pvData, size uiSize)
{
	AssertTrue(uiAddress + uiSize <= COPROCESSOR_TABLES_ADDRESS);
	memcpy(pcBoard->GetMemory(iCoprocessor) + uiAddress, pvData, uiSize);
}


static void TestRaster65Write16(CHCP65CoprocessorBoard* pcBoard, int iCoprocessor, uint32 uiAddress, uint16 uiValue)
{
	TestRaster65Write(pcBoard, iCoprocessor, uiAddress, &uiValue, sizeof(uint16));
}


//////////////////////////////////////////////////////////////////////////
//
// The coprocessor program szProject built, ending below the maths tables,
// and its job block's address.
//
//////////////////////////////////////////////////////////////////////////
static bool TestRaster65Build(CHCP65CoprocessorBuilder* pcBuilder, const char* szProject, uint32* puiJob)
{
	bool	bBuilt;
	int64	iValue;

	pcBuilder->Init();
	bBuilt = pcBuilder->Build(TEST_HCP65_COMMON, TEST_HCP65_LIBRARIES, szProject, true);
	AssertString("", pcBuilder->GetErrors());
	AssertTrue(bBuilt);
	if (!bBuilt)
	{
		return false;
	}
	AssertTrue(pcBuilder->GetSymbol("__end", &iValue));
	printf("Raster65: %s ends at 0x%06X\n", szProject, (unsigned int)iValue);
	AssertTrue(iValue < COPROCESSOR_TABLES_ADDRESS);
	AssertTrue(pcBuilder->GetSymbol("_CoprocJob", &iValue));
	*puiJob = (uint32)iValue;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A coprocessor table, found by its symbol, the same as the PC's.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65CheckTable(CHCP65CoprocessorBuilder* pcBuilder, CHCP65CoprocessorBoard* pcBoard, int iCoprocessor, const char* szSymbol, const void* pvExpected, size uiSize)
{
	int64	iAddress;

	AssertTrue(pcBuilder->GetSymbol(szSymbol, &iAddress));
	AssertMemory(pvExpected, pcBoard->GetMemory(iCoprocessor) + iAddress, uiSize);
}


//////////////////////////////////////////////////////////////////////////
//
// The coprocessors in iMask let go and run until each has finished its
// job, the cycles each took in auiCycles.
//
//////////////////////////////////////////////////////////////////////////
static bool TestRaster65Run(CHCP65* pcHCP65, CHCP65CoprocessorBoard* pcBoard, int iMask, uint64* auiCycles)
{
	uint64	auiStart[HCP65_COPROCESSOR_MAX];
	int		iDone;
	int		iStep;
	int		i;

	for (i = 0; i < HCP65_COPROCESSOR_MAX; i++)
	{
		auiStart[i] = pcBoard->GetMPU(i)->NumCycles();
		auiCycles[i] = 0;
	}
	TestCoprocessorGo(pcHCP65, iMask);
	iDone = 0;
	for (iStep = 0; (iStep < TEST_RASTER65_STEPS) && (iDone != iMask); iStep++)
	{
		pcHCP65->Run(TEST_RASTER65_STEP);
		for (i = 0; i < HCP65_COPROCESSOR_MAX; i++)
		{
			if ((iMask & (1 << i)) && !(iDone & (1 << i)) && pcBoard->IsInterruptSet(i))
			{
				iDone |= 1 << i;
				auiCycles[i] = pcBoard->GetMPU(i)->NumCycles() - auiStart[i];
			}
		}
	}
	AssertInt(iMask, iDone);
	return TestCoprocessorRunUntilDone(pcHCP65, pcBoard, iMask);
}


//////////////////////////////////////////////////////////////////////////
//
// A job's status done.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65CheckDone(CHCP65CoprocessorBoard* pcBoard, int iCoprocessor, uint32 uiJob)
{
	AssertInt(COPROCESSOR_JOB_DONE, (uint16)TestRaster65Read32(pcBoard, iCoprocessor, uiJob + offsetof(SCoprocJobHeader, uiStatus)));
	AssertInt(0, (uint16)TestRaster65Read32(pcBoard, iCoprocessor, uiJob + offsetof(SCoprocJobHeader, uiError)));
}


//////////////////////////////////////////////////////////////////////////
//
// A job started with uiCommand on one coprocessor, failed with uiError
// (RASTER65_JOB_*).
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65CheckFails(CHCP65* pcHCP65, CHCP65CoprocessorBoard* pcBoard, int iCoprocessor, uint32 uiJob, uint16 uiCommand, uint16 uiError)
{
	uint64	auiCycles[HCP65_COPROCESSOR_MAX];

	TestCoprocessorStartJob(pcHCP65, iCoprocessor, uiJob, uiCommand);
	AssertTrue(TestRaster65Run(pcHCP65, pcBoard, 1 << iCoprocessor, auiCycles));
	AssertInt(COPROCESSOR_JOB_FAILED, (uint16)TestRaster65Read32(pcBoard, iCoprocessor, uiJob + offsetof(SCoprocJobHeader, uiStatus)));
	AssertInt(uiError, (uint16)TestRaster65Read32(pcBoard, iCoprocessor, uiJob + offsetof(SCoprocJobHeader, uiError)));
}


//////////////////////////////////////////////////////////////////////////
//
// The pixel coprocessors, each with a band of sBands drawn, given bands
// with no triangles: smaller than those and in another place, or none at
// all.  All of their colours are black after it, the last band's too.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65CheckClear(CHCP65* pcHCP65, CHCP65CoprocessorBoard* pcBoard, uint32 uiJob, uint16 uiCommand, SRaster65Bands* psBands)
{
	uint64	auiCycles[HCP65_COPROCESSOR_MAX];
	uint16	auiBand[5];
	uint8*	puiIndices;
	uint8*	puiPalettes;
	size	uiColoured;
	size	uiBefore;
	size	j;
	int		i;

	uiBefore = 0;
	for (i = 1; i < TEST_RASTER65_UNITS; i++)
	{
		puiIndices = pcBoard->GetMemory(i) + TestRaster65Read32(pcBoard, i, uiJob + offsetof(SRaster65PixelJob, pBandIndices));
		for (j = 0; j < RASTER65_BAND_PIXELS; j++)
		{
			uiBefore += (puiIndices[j] != 0) ? 1 : 0;
		}

		//The first's is below him and to his right, the second's a strip of his, the third's empty.
		auiBand[0] = 100;
		auiBand[1] = (i == 1) ? 7 : ((i == 2) ? 1 : 0);
		auiBand[2] = 0;
		auiBand[3] = (i == 1) ? (uint16)(psBands->uiRight + RASTER65_CLEAR_COLUMNS) : ((i == 2) ? (uint16)(psBands->uiLeft + 20) : 0);
		auiBand[4] = (i == 1) ? RASTER65_WIDTH : ((i == 2) ? (uint16)(psBands->uiLeft + 21) : 0);
		TestRaster65Write(pcBoard, i, uiJob + offsetof(SRaster65PixelJob, uiRowTop), auiBand, sizeof(auiBand));
		TestCoprocessorStartJob(pcHCP65, i, uiJob, uiCommand);
	}
	AssertTrue(uiBefore > 1000);
	AssertTrue(TestRaster65Run(pcHCP65, pcBoard, TEST_RASTER65_PIXEL_UNITS, auiCycles));
	for (i = 1; i < TEST_RASTER65_UNITS; i++)
	{
		TestRaster65CheckDone(pcBoard, i, uiJob);
		puiIndices = pcBoard->GetMemory(i) + TestRaster65Read32(pcBoard, i, uiJob + offsetof(SRaster65PixelJob, pBandIndices));
		puiPalettes = pcBoard->GetMemory(i) + TestRaster65Read32(pcBoard, i, uiJob + offsetof(SRaster65PixelJob, pBandPalettes));
		uiColoured = 0;
		for (j = 0; j < RASTER65_BAND_PIXELS; j++)
		{
			uiColoured += ((puiIndices[j] != 0) || (puiPalettes[j] != 0)) ? 1 : 0;
		}
		AssertSize(0, uiColoured);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The screen and the triangles in this program's tables binned by the PC,
// and by the geometry coprocessor, by its C and by its assembly: the same
// bands and lists.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65CheckBin(CHCP65* pcHCP65, CHCP65CoprocessorBoard* pcBoard, uint32 uiJob, const char* szScreen)
{
	uint64	auiCycles[HCP65_COPROCESSOR_MAX];
	uint64	auiBin[2];
	uint32	uiLists;
	uint32	uiBands;
	size	uiListSize;
	int		iPass;

	Raster65Bin();
	uiListSize = (size)(gsRaster65Bands.auiCounts[0] + gsRaster65Bands.auiCounts[1] + gsRaster65Bands.auiCounts[2]) * sizeof(uint16);
	uiLists = TestRaster65Read32(pcBoard, 0, uiJob + offsetof(SRaster65GeometryJob, pBandTriangles));
	uiBands = TestRaster65Read32(pcBoard, 0, uiJob + offsetof(SRaster65GeometryJob, pBands));
	TestRaster65Write(pcBoard, 0, TestRaster65Read32(pcBoard, 0, uiJob + offsetof(SRaster65GeometryJob, pScreen)), gasRaster65Screen, sizeof(gasRaster65Screen));
	TestRaster65Write(pcBoard, 0, TestRaster65Read32(pcBoard, 0, uiJob + offsetof(SRaster65GeometryJob, pTriangles)), gauiRaster65Triangles, sizeof(gauiRaster65Triangles));
	TestRaster65Write16(pcBoard, 0, uiJob + offsetof(SRaster65GeometryJob, uiNumVertices), guiRaster65NumVertices);
	TestRaster65Write16(pcBoard, 0, uiJob + offsetof(SRaster65GeometryJob, uiNumTriangles), guiRaster65NumTriangles);
	for (iPass = 0; iPass < 2; iPass++)
	{
		memset(pcBoard->GetMemory(0) + uiBands, 0xA5, sizeof(SRaster65Bands));
		memset(pcBoard->GetMemory(0) + uiLists, 0xA5, sizeof(gauiRaster65BandTriangles));
		TestCoprocessorStartJob(pcHCP65, 0, uiJob, (iPass == 0) ? RASTER65_GEOMETRY_BIN_C : RASTER65_GEOMETRY_BIN);
		AssertTrue(TestRaster65Run(pcHCP65, pcBoard, 1, auiCycles));
		TestRaster65CheckDone(pcBoard, 0, uiJob);
		AssertMemory(&gsRaster65Bands, pcBoard->GetMemory(0) + uiBands, sizeof(SRaster65Bands));
		AssertMemory(gauiRaster65BandTriangles, pcBoard->GetMemory(0) + uiLists, uiListSize);
		auiBin[iPass] = auiCycles[0];
	}
	printf("Raster65: the bin of %s, %d triangles, %d in the bands: %llu cycles by the C, %llu by the assembly\n", szScreen, guiRaster65NumTriangles, (int)(uiListSize / sizeof(uint16)),
		(unsigned long long)auiBin[0], (unsigned long long)auiBin[1]);
}


//////////////////////////////////////////////////////////////////////////
//
// Triangles made at random, corners at most iSize subpixels from a place
// at most iOutside off the screen, some with corners in the same place,
// row or column, and some at the nearest and the furthest a corner may
// be.  Those that go over the edges have some just past those too.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65RandomTriangles(uint32 uiSeed, uint16 uiTriangles, int iSize, int iOutside)
{
	uint16	i;
	int		j;
	int		x;
	int		y;
	int		iX;
	int		iY;
	uint16	z;

	guiRaster65NumTriangles = uiTriangles;
	guiRaster65NumVertices = RASTER65_MAX_VERTICES;
	x = 0;
	y = 0;
	for (i = 0; i < RASTER65_MAX_VERTICES; i++)
	{
		if (i % 3 == 0)
		{
			x = (int)(TestRaster65Random(&uiSeed) % (RASTER65_WIDTH * RASTER65_SUBPIXELS + 2 * iOutside)) - iOutside;
			y = (int)(TestRaster65Random(&uiSeed) % (RASTER65_HEIGHT * RASTER65_SUBPIXELS + 2 * iOutside)) - iOutside;
		}
		iX = x + (int)(TestRaster65Random(&uiSeed) % (2 * iSize + 1)) - iSize;
		iY = y + (int)(TestRaster65Random(&uiSeed) % (2 * iSize + 1)) - iSize;
		z = (uint16)(RASTER65_NEAREST + TestRaster65Random(&uiSeed) % (RASTER65_FARTHEST - RASTER65_NEAREST + 1));
		switch (TestRaster65Random(&uiSeed) % 64)
		{
			case 0: z = RASTER65_NEAREST; break;
			case 1: z = RASTER65_FARTHEST; break;
			case 2: z = (iOutside != 0) ? RASTER65_NEAREST - 1 : z; break;
			case 3: z = (iOutside != 0) ? RASTER65_FARTHEST + 1 : z; break;
			case 4: iX = x; break;
			case 5: iY = y; break;
			case 6: iX = x; iY = y; break;
		}
		if (iOutside == 0)
		{
			iX = (iX < 0) ? 0 : ((iX >= RASTER65_WIDTH * RASTER65_SUBPIXELS) ? RASTER65_WIDTH * RASTER65_SUBPIXELS - 1 : iX);
			iY = (iY < 0) ? 0 : ((iY >= RASTER65_HEIGHT * RASTER65_SUBPIXELS) ? RASTER65_HEIGHT * RASTER65_SUBPIXELS - 1 : iY);
		}
		TestRaster65SetVertex(i, (int16)iX, (int16)iY, z);
	}
	for (i = 0; i < uiTriangles; i++)
	{
		x = (int)(TestRaster65Random(&uiSeed) % (RASTER65_MAX_VERTICES / 3)) * 3;
		for (j = 0; j < 3; j++)
		{
			gauiRaster65Triangles[i * 3 + j] = (uint16)(x + ((TestRaster65Random(&uiSeed) % 16 != 0) ? j : 0));
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The bin on the geometry coprocessor, alone: Goober's, then triangles at
// random of each size, on the screen and over its edges, and as many as a
// mesh has at most; half the screen as many times, whose costs are the
// greatest; and none.
//
//////////////////////////////////////////////////////////////////////////
static void TestRaster65CheckBins(CHCP65* pcHCP65, CHCP65CoprocessorBoard* pcBoard, uint32 uiJob)
{
	uint16	i;

	TestRaster65CheckBin(pcHCP65, pcBoard, uiJob, "Goober");

	TestRaster65RandomTriangles(1, 1500, 60, 0);
	TestRaster65CheckBin(pcHCP65, pcBoard, uiJob, "small triangles");
	TestRaster65RandomTriangles(2, 1500, 300, 400);
	TestRaster65CheckBin(pcHCP65, pcBoard, uiJob, "triangles over the edges");
	TestRaster65RandomTriangles(3, RASTER65_MAX_TRIANGLES, 6000, 0);
	TestRaster65CheckBin(pcHCP65, pcBoard, uiJob, "large triangles");
	TestRaster65RandomTriangles(4, 1, 6000, 0);
	TestRaster65CheckBin(pcHCP65, pcBoard, uiJob, "one triangle");

	TestRaster65SetVertex(0, 0, 0, RASTER65_NEAREST);
	TestRaster65SetVertex(1, 0, RASTER65_HEIGHT * RASTER65_SUBPIXELS - 1, RASTER65_NEAREST);
	TestRaster65SetVertex(2, RASTER65_WIDTH * RASTER65_SUBPIXELS - 1, 0, RASTER65_FARTHEST);
	for (i = 0; i < RASTER65_MAX_TRIANGLES; i++)
	{
		gauiRaster65Triangles[i * 3] = 0;
		gauiRaster65Triangles[i * 3 + 1] = 1;
		gauiRaster65Triangles[i * 3 + 2] = 2;
	}
	guiRaster65NumTriangles = RASTER65_MAX_TRIANGLES;
	TestRaster65CheckBin(pcHCP65, pcBoard, uiJob, "half the screen over and over");
	guiRaster65NumTriangles = 0;
	TestRaster65CheckBin(pcHCP65, pcBoard, uiJob, "nothing");
}


//////////////////////////////////////////////////////////////////////////
//
// The small Goober's frame drawn on the Coprocessor Board: the geometry
// program on coprocessor 0, the pixel program on 1, 2 and 3, their tables
// made by them the same as the PC's, the mesh's written by the test.  The
// geometry, by the assembly and by the C, gives the PC's screen vertices
// and bands; the bands, copied to the pixel coprocessors and drawn by the
// assembly and by the C side by side, the PC's pixels in their two
// planes.  The cycles each takes are printed.  The bin is then run alone
// (TestRaster65CheckBins).  A command neither program knows, a frame with
// no runs, a band with more rows than it can have, one past the screen's
// end and one with columns that aren't on it fail.
//
//////////////////////////////////////////////////////////////////////////
void TestRaster65Coprocessor(void)
{
	Ptr<CScene>					pScene;
	CInstanceMesh*				pcInstanceMesh;
	CRaster65Mesh				cMesh;
	CHCP65CoprocessorBuilder	cGeometry;
	CHCP65CoprocessorBuilder	cPixels;
	CHCP65						cHCP65;
	CHCP65MemoryBoard			cMemory;
	CHCP65CoprocessorBoard		cBoard;
	uint32						uiGeometryJob;
	uint32						uiPixelJob;
	uint8*						puiTables;
	uint8*						puiFlat;
	uint64						auiCycles[HCP65_COPROCESSOR_MAX];
	int							i;
	int							iPass;
	uint16						uiBand;
	uint32						uiAddress;
	uint32						uiScreen;
	uint32						uiBandTriangles;
	SRaster65Vertex*			psScreen;
	uint16*						puiBandTriangles;
	uint16						uiNumBandTriangles;
	SRaster65Bands				sBands;
	uint16*						puiExpected;
	uint16						auiBand[5];
	static uint8				auiIndices[RASTER65_BAND_PIXELS];
	static uint8				auiPalettes[RASTER65_BAND_PIXELS];
	size						uiBandPixels;
	size						j;

	TestRaster65Begin();
	pScene = TestRaster65ReadGoober(TEST_RASTER65_WALK, &pcInstanceMesh);
	if (!pcInstanceMesh)
	{
		TestRaster65End(pScene);
		return;
	}

	//The PC's frame, its screen vertices and bands kept.
	cMesh.Init();
	AssertTrue(cMesh.Make(pcInstanceMesh, TEST_RASTER65_FIELD_OF_VIEW));
	AssertTrue(TestRaster65MakeFrame(pcInstanceMesh, &cMesh, TEST_RASTER65_ANGLE));
	psScreen = (SRaster65Vertex*)malloc(sizeof(gasRaster65Screen));
	memcpy(psScreen, gasRaster65Screen, sizeof(gasRaster65Screen));
	puiBandTriangles = (uint16*)malloc(sizeof(gauiRaster65BandTriangles));
	memcpy(puiBandTriangles, gauiRaster65BandTriangles, sizeof(gauiRaster65BandTriangles));
	sBands = gsRaster65Bands;
	uiNumBandTriangles = (uint16)(sBands.auiCounts[0] + sBands.auiCounts[1] + sBands.auiCounts[2]);

	//The programs, each coprocessor's with the maths tables where the driver copies them.
	if (TestRaster65Build(&cGeometry, TEST_RASTER65_GEOMETRY, &uiGeometryJob) && TestRaster65Build(&cPixels, TEST_RASTER65_PIXELS, &uiPixelJob))
	{
		puiTables = (uint8*)malloc(HCP65_MATH_MULT_SIZE + HCP65_MATH_INVERT_SIZE);
		AssertTrue(TestKernalReadTables(puiTables));
		TestCoprocessorMachine(&cHCP65, &cMemory, &cBoard, TEST_RASTER65_UNITS);
		for (i = 0; i < TEST_RASTER65_UNITS; i++)
		{
			puiFlat = (i == 0) ? cGeometry.GetFlat() : cPixels.GetFlat();
			memcpy(cBoard.GetMemory(i), puiFlat, (i == 0) ? cGeometry.GetFlatSize() : cPixels.GetFlatSize());
			memcpy(cBoard.GetMemory(i) + COPROCESSOR_TABLES_ADDRESS, puiTables, HCP65_MATH_MULT_SIZE);
			memcpy(cBoard.GetMemory(i) + COPROCESSOR_TABLES_ADDRESS + HCP65_MATH_MULT_SIZE, &puiTables[HCP65_MATH_INVERT_OFFSET], HCP65_MATH_INVERT_SIZE - HCP65_MATH_INVERT_OFFSET);
		}
		free(puiTables);

		//Started, each touches once it waits for a job.
		cHCP65.Write(TEST_COPROCESSOR_REGISTERS + HCP65_COPROCESSOR_FLAGS, HCP65_COPROCESSOR_FLAG_ENABLE | HCP65_COPROCESSOR_FLAG_INTERRUPT | TEST_RASTER65_ALL);
		AssertTrue(TestRaster65Run(&cHCP65, &cBoard, TEST_RASTER65_ALL, auiCycles));

		//Their tables.
		TestRaster65Write16(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, uiFocal), cMesh.msTurntable.uiFocal);
		TestCoprocessorStartJob(&cHCP65, 0, uiGeometryJob, RASTER65_GEOMETRY_TABLES);
		for (i = 1; i < TEST_RASTER65_UNITS; i++)
		{
			TestCoprocessorStartJob(&cHCP65, i, uiPixelJob, RASTER65_PIXELS_TABLES);
		}
		AssertTrue(TestRaster65Run(&cHCP65, &cBoard, TEST_RASTER65_ALL, auiCycles));
		printf("Raster65: depth reciprocals in %llu cycles, the pixel tables in %llu\n", (unsigned long long)auiCycles[0], (unsigned long long)auiCycles[1]);
		TestRaster65CheckDone(&cBoard, 0, uiGeometryJob);
		TestRaster65CheckTable(&cGeometry, &cBoard, 0, "_gauiRaster65DepthReciprocals", gauiRaster65DepthReciprocals, sizeof(gauiRaster65DepthReciprocals));
		for (i = 1; i < TEST_RASTER65_UNITS; i++)
		{
			TestRaster65CheckDone(&cBoard, i, uiPixelJob);
			TestRaster65CheckTable(&cPixels, &cBoard, i, "_gauiRaster65Reciprocals", gauiRaster65Reciprocals, sizeof(gauiRaster65Reciprocals));
			TestRaster65CheckTable(&cPixels, &cBoard, i, "_gauiRaster65StepReciprocals", gauiRaster65StepReciprocals, sizeof(gauiRaster65StepReciprocals));
			TestRaster65CheckTable(&cPixels, &cBoard, i, "_gauiRaster65LightRed", gauiRaster65LightRed, sizeof(gauiRaster65LightRed));
			TestRaster65CheckTable(&cPixels, &cBoard, i, "_gauiRaster65LightGreen", gauiRaster65LightGreen, sizeof(gauiRaster65LightGreen));
			TestRaster65CheckTable(&cPixels, &cBoard, i, "_gauiRaster65LightBlue", gauiRaster65LightBlue, sizeof(gauiRaster65LightBlue));
		}

		//Jobs they can't do: a command they don't know, a frame before any runs, a band with too many rows, one past the end of the screen.
		TestRaster65CheckFails(&cHCP65, &cBoard, 0, uiGeometryJob, TEST_RASTER65_FAILED_COMMAND, RASTER65_JOB_UNKNOWN);
		TestRaster65CheckFails(&cHCP65, &cBoard, 0, uiGeometryJob, RASTER65_GEOMETRY_FRAME, RASTER65_JOB_BAD_ARGUMENT);
		TestRaster65CheckFails(&cHCP65, &cBoard, 1, uiPixelJob, TEST_RASTER65_FAILED_COMMAND, RASTER65_JOB_UNKNOWN);
		TestRaster65Write16(&cBoard, 1, uiPixelJob + offsetof(SRaster65PixelJob, uiRows), RASTER65_BAND_ROWS + 1);
		TestRaster65CheckFails(&cHCP65, &cBoard, 1, uiPixelJob, RASTER65_PIXELS_BAND, RASTER65_JOB_BAD_ARGUMENT);
		TestRaster65Write16(&cBoard, 1, uiPixelJob + offsetof(SRaster65PixelJob, uiRows), 2);
		TestRaster65Write16(&cBoard, 1, uiPixelJob + offsetof(SRaster65PixelJob, uiRowTop), RASTER65_HEIGHT - 1);
		TestRaster65CheckFails(&cHCP65, &cBoard, 1, uiPixelJob, RASTER65_PIXELS_BAND, RASTER65_JOB_BAD_ARGUMENT);
		TestRaster65Write16(&cBoard, 1, uiPixelJob + offsetof(SRaster65PixelJob, uiRowTop), 0);
		TestRaster65Write16(&cBoard, 1, uiPixelJob + offsetof(SRaster65PixelJob, uiRight), RASTER65_WIDTH + 1);
		TestRaster65CheckFails(&cHCP65, &cBoard, 1, uiPixelJob, RASTER65_PIXELS_BAND, RASTER65_JOB_BAD_ARGUMENT);
		TestRaster65Write16(&cBoard, 1, uiPixelJob + offsetof(SRaster65PixelJob, uiRight), 8);
		TestRaster65Write16(&cBoard, 1, uiPixelJob + offsetof(SRaster65PixelJob, uiLeft), 9);
		TestRaster65CheckFails(&cHCP65, &cBoard, 1, uiPixelJob, RASTER65_PIXELS_BAND, RASTER65_JOB_BAD_ARGUMENT);

		//The mesh: the geometry's tables, the counts and the frame's bones; the pixels' texture and triangles.
		TestRaster65Write(&cBoard, 0, TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pBones)), gauiRaster65Bones, sizeof(gauiRaster65Bones));
		TestRaster65Write(&cBoard, 0, TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pBoneFlags)), gauiRaster65BoneFlags, sizeof(gauiRaster65BoneFlags));
		TestRaster65Write(&cBoard, 0, TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pRuns)), gauiRaster65Runs, sizeof(gauiRaster65Runs));
		TestRaster65Write(&cBoard, 0, TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pItems)), gauiRaster65Items, sizeof(gauiRaster65Items));
		TestRaster65Write(&cBoard, 0, TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pVertexA)), gauiRaster65VertexA, sizeof(gauiRaster65VertexA));
		TestRaster65Write(&cBoard, 0, TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pVertexB)), gauiRaster65VertexB, sizeof(gauiRaster65VertexB));
		TestRaster65Write(&cBoard, 0, TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pExtras)), gauiRaster65Extras, sizeof(gauiRaster65Extras));
		TestRaster65Write(&cBoard, 0, TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pU)), gauiRaster65U, sizeof(gauiRaster65U));
		TestRaster65Write(&cBoard, 0, TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pV)), gauiRaster65V, sizeof(gauiRaster65V));
		TestRaster65Write(&cBoard, 0, TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pTriangles)), gauiRaster65Triangles, sizeof(gauiRaster65Triangles));
		TestRaster65Write16(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, uiNumRuns), (uint16)guiRaster65NumRuns);
		TestRaster65Write16(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, uiNumVertices), (uint16)guiRaster65NumVertices);
		TestRaster65Write16(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, uiNumTriangles), (uint16)guiRaster65NumTriangles);
		TestRaster65Write16(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, uiAmbient), (uint16)guiRaster65Ambient);
		TestRaster65Write16(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, iCentreX), (uint16)giRaster65CentreX);
		TestRaster65Write16(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, iCentreY), (uint16)giRaster65CentreY);
		for (i = 1; i < TEST_RASTER65_UNITS; i++)
		{
			TestRaster65Write(&cBoard, i, TestRaster65Read32(&cBoard, i, uiPixelJob + offsetof(SRaster65PixelJob, pTextureRed)), gauiRaster65TextureRed, sizeof(gauiRaster65TextureRed));
			TestRaster65Write(&cBoard, i, TestRaster65Read32(&cBoard, i, uiPixelJob + offsetof(SRaster65PixelJob, pTextureGreen)), gauiRaster65TextureGreen, sizeof(gauiRaster65TextureGreen));
			TestRaster65Write(&cBoard, i, TestRaster65Read32(&cBoard, i, uiPixelJob + offsetof(SRaster65PixelJob, pTextureBlue)), gauiRaster65TextureBlue, sizeof(gauiRaster65TextureBlue));
			TestRaster65Write(&cBoard, i, TestRaster65Read32(&cBoard, i, uiPixelJob + offsetof(SRaster65PixelJob, pTriangles)), gauiRaster65Triangles, sizeof(gauiRaster65Triangles));
		}

		//The frame by the C, then by the assembly.
		for (iPass = 0; iPass < 2; iPass++)
		{
			memset(cBoard.GetMemory(0) + TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pScreen)), 0, sizeof(gasRaster65Screen));
			TestCoprocessorStartJob(&cHCP65, 0, uiGeometryJob, (iPass == 0) ? RASTER65_GEOMETRY_FRAME_C : RASTER65_GEOMETRY_FRAME);
			AssertTrue(TestRaster65Run(&cHCP65, &cBoard, 1, auiCycles));
			TestRaster65CheckDone(&cBoard, 0, uiGeometryJob);
			printf("Raster65: the geometry by the %s in %llu cycles\n", (iPass == 0) ? "C" : "assembly", (unsigned long long)auiCycles[0]);
			uiScreen = TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pScreen));
			uiBandTriangles = TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pBandTriangles));
			AssertMemory(psScreen, cBoard.GetMemory(0) + uiScreen, guiRaster65NumVertices * sizeof(SRaster65Vertex));
			AssertMemory(&sBands, cBoard.GetMemory(0) + TestRaster65Read32(&cBoard, 0, uiGeometryJob + offsetof(SRaster65GeometryJob, pBands)), sizeof(SRaster65Bands));
			AssertMemory(puiBandTriangles, cBoard.GetMemory(0) + uiBandTriangles, uiNumBandTriangles * sizeof(uint16));

			//The screen and each band's list, the geometry's, given to the pixel coprocessors, and the bands drawn side
			//by side.
			uiAddress = uiBandTriangles;
			for (uiBand = 0; uiBand < RASTER65_BANDS; uiBand++)
			{
				i = uiBand + 1;
				TestRaster65Write(&cBoard, i, TestRaster65Read32(&cBoard, i, uiPixelJob + offsetof(SRaster65PixelJob, pScreen)), cBoard.GetMemory(0) + uiScreen, sizeof(gasRaster65Screen));
				TestRaster65Write(&cBoard, i, TestRaster65Read32(&cBoard, i, uiPixelJob + offsetof(SRaster65PixelJob, pBandTriangles)), cBoard.GetMemory(0) + uiAddress, sBands.auiCounts[uiBand] * sizeof(uint16));
				uiAddress += sBands.auiCounts[uiBand] * sizeof(uint16);
				auiBand[0] = sBands.auiRows[uiBand];
				auiBand[1] = (uint16)(sBands.auiRows[uiBand + 1] - sBands.auiRows[uiBand]);
				auiBand[2] = sBands.auiCounts[uiBand];
				auiBand[3] = sBands.uiLeft;
				auiBand[4] = sBands.uiRight;
				TestRaster65Write(&cBoard, i, uiPixelJob + offsetof(SRaster65PixelJob, uiRowTop), auiBand, sizeof(auiBand));
				TestCoprocessorStartJob(&cHCP65, i, uiPixelJob, (iPass == 0) ? RASTER65_PIXELS_BAND_C : RASTER65_PIXELS_BAND);
			}
			AssertTrue(TestRaster65Run(&cHCP65, &cBoard, TEST_RASTER65_PIXEL_UNITS, auiCycles));
			printf("Raster65: the bands by the %s in %llu, %llu and %llu cycles\n", (iPass == 0) ? "C" : "assembly", (unsigned long long)auiCycles[1], (unsigned long long)auiCycles[2], (unsigned long long)auiCycles[3]);
			for (uiBand = 0; uiBand < RASTER65_BANDS; uiBand++)
			{
				i = uiBand + 1;
				TestRaster65CheckDone(&cBoard, i, uiPixelJob);
				puiExpected = &gauiTestRaster65Frame[sBands.auiRows[uiBand] * RASTER65_WIDTH];
				uiBandPixels = (size)(sBands.auiRows[uiBand + 1] - sBands.auiRows[uiBand]) * RASTER65_WIDTH;
				for (j = 0; j < uiBandPixels; j++)
				{
					auiIndices[j] = (uint8)puiExpected[j];
					auiPalettes[j] = (uint8)(puiExpected[j] >> 8);
				}
				uiAddress = TestRaster65Read32(&cBoard, i, uiPixelJob + offsetof(SRaster65PixelJob, pBandIndices));
				AssertMemory(auiIndices, cBoard.GetMemory(i) + uiAddress, uiBandPixels);
				uiAddress = TestRaster65Read32(&cBoard, i, uiPixelJob + offsetof(SRaster65PixelJob, pBandPalettes));
				AssertMemory(auiPalettes, cBoard.GetMemory(i) + uiAddress, uiBandPixels);
			}
			TestRaster65CheckClear(&cHCP65, &cBoard, uiPixelJob, (iPass == 0) ? RASTER65_PIXELS_BAND_C : RASTER65_PIXELS_BAND, &sBands);
		}
		TestRaster65CheckBins(&cHCP65, &cBoard, uiGeometryJob);

		cHCP65.Kill();
		cBoard.Kill();
		cMemory.Kill();
	}
	cPixels.Kill();
	cGeometry.Kill();

	free(puiBandTriangles);
	free(psScreen);
	cMesh.Kill();
	TestRaster65End(pScene);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestRaster65(void)
{
	BeginTests();

	TestRaster65Mesh();
	TestRaster65BoneWords();
	TestRaster65Rigid();
	TestRaster65Unweighted();
	TestRaster65Bin();
	TestRaster65Frame();
	TestRaster65Coprocessor();

	TestStatistics();
}
