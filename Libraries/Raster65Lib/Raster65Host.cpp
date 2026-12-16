#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "Raster65Host.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CRaster65Host::Init(void)
{
	uint16	i;

	for (i = 0; i < RASTER65_HOST_UNITS; i++)
	{
		macUnits[i].Init();
	}
	mbAllocated = false;
	memset(&msGeometry, 0, sizeof(msGeometry));
	memset(masPixels, 0, sizeof(masPixels));
	memset(&msBands, 0, sizeof(msBands));
	memset(&msDrawing, 0, sizeof(msDrawing));
	mcCovered.Init(0, 0, 0, 0);
	mpuiScreen = NULL;
	mpuiBands = NULL;
	mbGeometry = false;
	mbBands = false;
	muiNumVertices = 0;
	muiNumBones = 0;
	muiError = 0;
	muiResult = 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CRaster65Host::Kill(void)
{
	uint16	i;

	Close();
	for (i = 0; i < RASTER65_HOST_UNITS; i++)
	{
		macUnits[i].Kill();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Why the last call failed: 0 or RASTER65_HOST_*.
//
//////////////////////////////////////////////////////////////////////////
uint16 CRaster65Host::GetError(void)
{
	return muiError;
}


//////////////////////////////////////////////////////////////////////////
//
// The coprocessor's result (KERNAL_DEVICE_* or COPROCESSOR_*) of the step
// that failed.
//
//////////////////////////////////////////////////////////////////////////
uint16 CRaster65Host::GetResult(void)
{
	return muiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The call failed at uiError's step, the coprocessor giving uiResult.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::Fail(uint16 uiError, uint16 uiResult)
{
	muiError = uiError;
	muiResult = uiResult;
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The programs loaded, szGeometry (r65geom.cop) on the first coprocessor
// and szPixels (r65pix.cop) on the others, and their tables made: the
// depth reciprocals for a focal length of uiFocal subpixels, and the
// band's.  Their job blocks are read back, for where their tables are.
// The coprocessors are allocated, unless it has them from before: opened
// again for another mesh they are the same ones, reset as they are loaded.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::Open(const char* szGeometry, const char* szPixels, uint16 uiFocal)
{
	uint16	uiResult;
	uint16	i;

	Unload();
	muiError = 0;
	muiResult = 0;
	if (!mbAllocated)
	{
		uiResult = CCoprocessor::Allocate(macUnits, RASTER65_HOST_UNITS);
		if (uiResult != KERNAL_DEVICE_SUCCESS)
		{
			return Fail(RASTER65_HOST_NOT_OPENED, uiResult);
		}
		mbAllocated = true;
	}
	mpuiScreen = (uint8*)malloc(sizeof(SRaster65Vertex) * RASTER65_MAX_VERTICES);
	mpuiBands = (uint8*)malloc(sizeof(uint16) * RASTER65_BANDS * RASTER65_MAX_TRIANGLES);
	if ((mpuiScreen == NULL) || (mpuiBands == NULL))
	{
		return Fail(RASTER65_HOST_NO_MEMORY, 0);
	}

	for (i = 0; i < RASTER65_HOST_UNITS; i++)
	{
		if (i == 0)
		{
			uiResult = macUnits[i].Load(szGeometry, RASTER65_GEOMETRY_ID, RASTER65_JOB_VERSION, sizeof(SRaster65GeometryJob), RASTER65_HOST_TICKS);
		}
		else
		{
			uiResult = macUnits[i].Load(szPixels, RASTER65_PIXELS_ID, RASTER65_JOB_VERSION, sizeof(SRaster65PixelJob), RASTER65_HOST_TICKS);
		}
		if (uiResult != KERNAL_DEVICE_SUCCESS)
		{
			return Fail(RASTER65_HOST_NOT_LOADED, uiResult);
		}
	}

	//Their first jobs side by side.
	uiResult = macUnits[0].WriteJob(offsetof(SRaster65GeometryJob, uiFocal), &uiFocal, sizeof(uint16));
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return Fail(RASTER65_HOST_NO_TABLES, uiResult);
	}
	for (i = 0; i < RASTER65_HOST_UNITS; i++)
	{
		uiResult = macUnits[i].Start((i == 0) ? RASTER65_GEOMETRY_TABLES : RASTER65_PIXELS_TABLES);
		if (uiResult != KERNAL_DEVICE_SUCCESS)
		{
			return Fail(RASTER65_HOST_NO_TABLES, uiResult);
		}
	}
	for (i = 0; i < RASTER65_HOST_UNITS; i++)
	{
		uiResult = macUnits[i].Finish(RASTER65_HOST_TICKS);
		if (uiResult == KERNAL_DEVICE_SUCCESS)
		{
			if (i == 0)
			{
				uiResult = macUnits[i].ReadJob(0, &msGeometry, sizeof(msGeometry));
			}
			else
			{
				uiResult = macUnits[i].ReadJob(0, &masPixels[i - 1], sizeof(SRaster65PixelJob));
			}
		}
		if (uiResult != KERNAL_DEVICE_SUCCESS)
		{
			return Fail(RASTER65_HOST_NO_TABLES, uiResult);
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes into a coprocessor's memory at uiAddress.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::Write(CCoprocessor* pcUnit, uint32 uiAddress, const void* pvSource, uint32 uiLength)
{
	uint16	uiResult;

	if (uiLength == 0)
	{
		return true;
	}
	uiResult = pcUnit->Write(uiAddress, pvSource, uiLength);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return Fail(RASTER65_HOST_NOT_WRITTEN, uiResult);
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The mesh's tables (CRaster65Mesh::Make's) written into the programs:
// the geometry's items, vertices, extras, UVs and triangles and its
// counts, and each pixel coprocessor's texture and triangles.  Its first
// frame changes all of the caller's, whatever that had.  False if the mesh
// is empty or larger than the tables; NextFrame then has no mesh.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::Load(CRaster65Mesh* pcMesh)
{
	CCoprocessor*	pcUnit;
	uint16			auiCounts[RASTER65_HOST_COUNTS];
	uint16			uiResult;
	uint16			i;

	muiError = 0;
	muiResult = 0;
	muiNumVertices = 0;
	muiNumBones = 0;
	if (pcMesh->NumVertices() == 0)
	{
		return Fail(RASTER65_HOST_NO_MESH, 0);
	}
	if ((pcMesh->NumVertices() > RASTER65_MAX_VERTICES) || (pcMesh->NumTriangles() > RASTER65_MAX_TRIANGLES) || (pcMesh->NumBones() > RASTER65_MAX_BONES) ||
		(pcMesh->NumItems() >= RASTER65_MAX_ITEMS))
	{
		return Fail(RASTER65_HOST_TOO_LARGE, 0);
	}

	pcUnit = &macUnits[0];
	if (!Write(pcUnit, msGeometry.pRuns.GetAddress(), pcMesh->mauiRuns.GetData(), (uint32)pcMesh->mauiRuns.ByteSize()) ||
		!Write(pcUnit, msGeometry.pItems.GetAddress(), pcMesh->mauiItems.GetData(), (uint32)pcMesh->mauiItems.ByteSize()) ||
		!Write(pcUnit, msGeometry.pVertexA.GetAddress(), pcMesh->mauiVertexA.GetData(), (uint32)pcMesh->mauiVertexA.ByteSize()) ||
		!Write(pcUnit, msGeometry.pVertexB.GetAddress(), pcMesh->mauiVertexB.GetData(), (uint32)pcMesh->mauiVertexB.ByteSize()) ||
		!Write(pcUnit, msGeometry.pExtras.GetAddress(), pcMesh->mauiExtras.GetData(), (uint32)pcMesh->mauiExtras.ByteSize()) ||
		!Write(pcUnit, msGeometry.pU.GetAddress(), pcMesh->mauiU.GetData(), (uint32)pcMesh->mauiU.ByteSize()) ||
		!Write(pcUnit, msGeometry.pV.GetAddress(), pcMesh->mauiV.GetData(), (uint32)pcMesh->mauiV.ByteSize()) ||
		!Write(pcUnit, msGeometry.pTriangles.GetAddress(), pcMesh->mauiTriangles.GetData(), (uint32)pcMesh->mauiTriangles.ByteSize()))
	{
		return false;
	}

	//uiNumRuns to iCentreY, in the block's order.
	auiCounts[0] = (uint16)(pcMesh->mauiRuns.NumElements() / 2);
	auiCounts[1] = (uint16)pcMesh->NumVertices();
	auiCounts[2] = (uint16)pcMesh->NumTriangles();
	auiCounts[3] = RASTER65_AMBIENT;
	auiCounts[4] = RASTER65_CENTRE_X;
	auiCounts[5] = RASTER65_CENTRE_Y;
	uiResult = pcUnit->WriteJob(offsetof(SRaster65GeometryJob, uiNumRuns), auiCounts, sizeof(auiCounts));
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return Fail(RASTER65_HOST_NOT_WRITTEN, uiResult);
	}

	for (i = 0; i < RASTER65_BANDS; i++)
	{
		pcUnit = &macUnits[i + 1];
		if (!Write(pcUnit, masPixels[i].pTextureRed.GetAddress(), pcMesh->mauiTextureRed.GetData(), (uint32)pcMesh->mauiTextureRed.ByteSize()) ||
			!Write(pcUnit, masPixels[i].pTextureGreen.GetAddress(), pcMesh->mauiTextureGreen.GetData(), (uint32)pcMesh->mauiTextureGreen.ByteSize()) ||
			!Write(pcUnit, masPixels[i].pTextureBlue.GetAddress(), pcMesh->mauiTextureBlue.GetData(), (uint32)pcMesh->mauiTextureBlue.ByteSize()) ||
			!Write(pcUnit, masPixels[i].pTriangles.GetAddress(), pcMesh->mauiTriangles.GetData(), (uint32)pcMesh->mauiTriangles.ByteSize()))
		{
			return false;
		}
	}
	muiNumVertices = (uint16)pcMesh->NumVertices();
	muiNumBones = (uint16)pcMesh->NumBones();
	mcCovered.Init(0, 0, RASTER65_WIDTH, RASTER65_HEIGHT);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A frame of the mesh Load wrote started, posed and seen as the bone
// words say (Raster65BoneWords, the mesh's bones of each), and the one
// started two calls before drawn into puiFrame, a view's two planes:
// *pbDrawn says whether there was one, which the first two calls after Load
// have not, and *pcChanged is the part of puiFrame that isn't as the last
// call left it: what that frame covered and what this one does, or all of
// it after a Load.  The words are copied, so they can be changed once it
// returns.
//
// The coprocessors are each stopped only for what is copied to and from
// them: the geometry of the last call's frame is read and this one's
// started, then each pixel coprocessor's part of the frame before that is
// read and the last call's given to it, while the others still draw.  They
// are left running, all four, and Close stops them.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::NextFrame(uint16* puiBones, uint16* puiFlags, uint8* puiFrame, bool* pbDrawn, CInt32Rect* pcChanged)
{
	bool	bGeometry;

	*pbDrawn = false;
	muiError = 0;
	muiResult = 0;
	if (muiNumVertices == 0)
	{
		return Fail(RASTER65_HOST_NO_MESH, 0);
	}

	bGeometry = mbGeometry;
	if ((bGeometry && !FinishGeometry()) || !StartGeometry(puiBones, puiFlags))
	{
		return false;
	}
	if (!bGeometry)
	{
		return true;
	}
	*pbDrawn = mbBands;
	if (mbBands)
	{
		ClearLast(puiFrame, pcChanged);
	}
	return TurnBands(puiFrame);
}


//////////////////////////////////////////////////////////////////////////
//
// The vertex stage and the bin started on a pose's bone words.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::StartGeometry(uint16* puiBones, uint16* puiFlags)
{
	CCoprocessor*	pcUnit;
	uint16			uiResult;
	uint32			uiBoneBytes;

	pcUnit = &macUnits[0];
	uiBoneBytes = (uint32)muiNumBones * RASTER65_BONE_WORDS * sizeof(uint16);
	if (!Write(pcUnit, msGeometry.pBones.GetAddress(), puiBones, uiBoneBytes) ||
		!Write(pcUnit, msGeometry.pBoneFlags.GetAddress(), puiFlags, uiBoneBytes))
	{
		return false;
	}
	uiResult = pcUnit->Start(RASTER65_GEOMETRY_FRAME);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return Fail(RASTER65_HOST_GEOMETRY, uiResult);
	}
	mbGeometry = true;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Waits for StartGeometry's job and reads its screen, and how it divided it
// into bands and their lists.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::FinishGeometry(void)
{
	CCoprocessor*	pcUnit;
	uint16			uiResult;
	uint16			uiTriangles;
	uint16			i;

	pcUnit = &macUnits[0];
	uiResult = pcUnit->Finish(RASTER65_HOST_TICKS);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return Fail(RASTER65_HOST_GEOMETRY, uiResult);
	}
	mbGeometry = false;

	uiResult = pcUnit->Read(msGeometry.pScreen.GetAddress(), mpuiScreen, (uint32)muiNumVertices * sizeof(SRaster65Vertex));
	if (uiResult == KERNAL_DEVICE_SUCCESS)
	{
		uiResult = pcUnit->Read(msGeometry.pBands.GetAddress(), &msBands, sizeof(SRaster65Bands));
	}
	if (uiResult == KERNAL_DEVICE_SUCCESS)
	{
		uiTriangles = 0;
		for (i = 0; i < RASTER65_BANDS; i++)
		{
			uiTriangles += msBands.auiCounts[i];
		}
		uiResult = pcUnit->Read(msGeometry.pBandTriangles.GetAddress(), mpuiBands, (uint32)uiTriangles * sizeof(uint16));
	}
	return (uiResult == KERNAL_DEVICE_SUCCESS) ? true : Fail(RASTER65_HOST_NOT_READ, uiResult);
}


//////////////////////////////////////////////////////////////////////////
//
// Each pixel coprocessor's band of one frame waited for and read into
// puiFrame (if there is one: mbBands), and its band of the next, which
// FinishGeometry read, started on it straight after.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::TurnBands(uint8* puiFrame)
{
	uint8*	puiList;
	uint16	i;

	puiList = mpuiBands;
	for (i = 0; i < RASTER65_BANDS; i++)
	{
		if ((mbBands && !FinishBand(i, puiFrame)) || !StartBand(i, puiList))
		{
			return false;
		}
		puiList += msBands.auiCounts[i] * sizeof(uint16);
	}
	msDrawing = msBands;
	mbBands = true;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// puiFrame readied for the bands being drawn, whose rows are read whole:
// the last frame's rows above and below them cleared.  *pcChanged is what
// the two cover.
//
//////////////////////////////////////////////////////////////////////////
void CRaster65Host::ClearLast(uint8* puiFrame, CInt32Rect* pcChanged)
{
	CInt32Rect	cCovers;

	cCovers.Init(msDrawing.uiLeft, msDrawing.auiRows[0], msDrawing.uiRight, msDrawing.auiRows[RASTER65_BANDS]);
	ClearRows(puiFrame, mcCovered.GetTop(), (mcCovered.GetBottom() < cCovers.GetTop()) ? mcCovered.GetBottom() : cCovers.GetTop());
	ClearRows(puiFrame, (mcCovered.GetTop() > cCovers.GetBottom()) ? mcCovered.GetTop() : cCovers.GetBottom(), mcCovered.GetBottom());

	pcChanged->Init(&mcCovered);
	if (pcChanged->GetHeight() == 0)
	{
		pcChanged->Init(&cCovers);
	}
	else if (cCovers.GetHeight() != 0)
	{
		pcChanged->GrowToContain(&cCovers);
	}
	mcCovered.Init(&cCovers);
}


//////////////////////////////////////////////////////////////////////////
//
// The rows of puiFrame's two planes from iTop to before iBottom, if there
// are any.  A frame's are a row or two, as he moves: fewer than a board's
// fill is quicker for.
//
//////////////////////////////////////////////////////////////////////////
void CRaster65Host::ClearRows(uint8* puiFrame, int32 iTop, int32 iBottom)
{
	uint32	uiOffset;
	uint32	uiPixels;

	if (iTop < iBottom)
	{
		uiOffset = (uint32)iTop * RASTER65_WIDTH;
		uiPixels = (uint32)(iBottom - iTop) * RASTER65_WIDTH;
		memset32(&puiFrame[uiOffset], 0, uiPixels);
		memset32(&puiFrame[RASTER65_FRAME_PIXELS + uiOffset], 0, uiPixels);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Band uiBand, its triangles' list at puiList, started on its coprocessor
// with the screen FinishGeometry read.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::StartBand(uint16 uiBand, uint8* puiList)
{
	CCoprocessor*		pcUnit;
	SRaster65PixelJob*	psJob;
	uint16				auiBand[RASTER65_HOST_BAND_WORDS];
	uint16				uiResult;

	pcUnit = &macUnits[uiBand + 1];
	psJob = &masPixels[uiBand];
	if (!Write(pcUnit, psJob->pScreen.GetAddress(), mpuiScreen, (uint32)muiNumVertices * sizeof(SRaster65Vertex)) ||
		!Write(pcUnit, psJob->pBandTriangles.GetAddress(), puiList, (uint32)msBands.auiCounts[uiBand] * sizeof(uint16)))
	{
		return false;
	}

	//uiRowTop to uiRight, in the block's order.
	auiBand[0] = msBands.auiRows[uiBand];
	auiBand[1] = (uint16)(msBands.auiRows[uiBand + 1] - msBands.auiRows[uiBand]);
	auiBand[2] = msBands.auiCounts[uiBand];
	auiBand[3] = msBands.uiLeft;
	auiBand[4] = msBands.uiRight;
	uiResult = pcUnit->WriteJob(offsetof(SRaster65PixelJob, uiRowTop), auiBand, sizeof(auiBand));
	if (uiResult == KERNAL_DEVICE_SUCCESS)
	{
		uiResult = pcUnit->Start(RASTER65_PIXELS_BAND);
	}
	return (uiResult == KERNAL_DEVICE_SUCCESS) ? true : Fail(RASTER65_HOST_BAND, uiResult);
}


//////////////////////////////////////////////////////////////////////////
//
// Band uiBand waited for, and its two planes read into the frame's.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::FinishBand(uint16 uiBand, uint8* puiFrame)
{
	CCoprocessor*	pcUnit;
	uint16			uiResult;
	uint32			uiOffset;
	uint32			uiPixels;

	pcUnit = &macUnits[uiBand + 1];
	uiResult = pcUnit->Finish(RASTER65_HOST_TICKS);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return Fail(RASTER65_HOST_BAND, uiResult);
	}
	uiOffset = (uint32)msDrawing.auiRows[uiBand] * RASTER65_WIDTH;
	uiPixels = (uint32)(msDrawing.auiRows[uiBand + 1] - msDrawing.auiRows[uiBand]) * RASTER65_WIDTH;
	if (uiPixels == 0)
	{
		return true;
	}
	uiResult = pcUnit->Read(masPixels[uiBand].pBandIndices.GetAddress(), &puiFrame[uiOffset], uiPixels);
	if (uiResult == KERNAL_DEVICE_SUCCESS)
	{
		uiResult = pcUnit->Read(masPixels[uiBand].pBandPalettes.GetAddress(), &puiFrame[RASTER65_FRAME_PIXELS + uiOffset], uiPixels);
	}
	return (uiResult == KERNAL_DEVICE_SUCCESS) ? true : Fail(RASTER65_HOST_NOT_READ, uiResult);
}


//////////////////////////////////////////////////////////////////////////
//
// The mesh given up and the buffers freed, whose room the next mesh's
// loading may want, and the coprocessors stopped but kept, so that no
// other program has them when Open is called again.
//
//////////////////////////////////////////////////////////////////////////
void CRaster65Host::Unload(void)
{
	uint16	i;

	for (i = 0; (i < RASTER65_HOST_UNITS) && mbAllocated; i++)
	{
		macUnits[i].Stop();
	}
	if (mpuiScreen)
	{
		free(mpuiScreen);
		mpuiScreen = NULL;
	}
	if (mpuiBands)
	{
		free(mpuiBands);
		mpuiBands = NULL;
	}
	mbGeometry = false;
	mbBands = false;
	muiNumVertices = 0;
	muiNumBones = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Unload, and the coprocessors given back: the driver resets them.
//
//////////////////////////////////////////////////////////////////////////
void CRaster65Host::Close(void)
{
	uint16	i;

	Unload();
	for (i = 0; i < RASTER65_HOST_UNITS; i++)
	{
		macUnits[i].Close();
	}
	mbAllocated = false;
}
