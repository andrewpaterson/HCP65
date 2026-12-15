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
		mabOpen[i] = false;
	}
	memset(&msGeometry, 0, sizeof(msGeometry));
	memset(masPixels, 0, sizeof(masPixels));
	memset(mauiBandCounts, 0, sizeof(mauiBandCounts));
	mpuiScreen = NULL;
	mpuiBands = NULL;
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
// Anything open before is closed first.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::Open(const char* szGeometry, const char* szPixels, uint16 uiFocal)
{
	uint16	uiResult;
	uint16	i;

	Close();
	muiError = 0;
	muiResult = 0;
	mpuiScreen = (uint8*)malloc(sizeof(SRaster65Vertex) * RASTER65_MAX_VERTICES);
	mpuiBands = (uint8*)malloc(sizeof(uint16) * RASTER65_BANDS * RASTER65_MAX_TRIANGLES);
	if ((mpuiScreen == NULL) || (mpuiBands == NULL))
	{
		return Fail(RASTER65_HOST_NO_MEMORY, 0);
	}

	for (i = 0; i < RASTER65_HOST_UNITS; i++)
	{
		uiResult = macUnits[i].Open(0, i);
		if (uiResult != KERNAL_DEVICE_SUCCESS)
		{
			return Fail(RASTER65_HOST_NOT_OPENED, uiResult);
		}
		mabOpen[i] = true;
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
// counts, and each pixel coprocessor's texture and triangles.  False if
// the mesh is empty or larger than the tables; Draw then has no mesh.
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

	for (i = 0; i < RASTER65_HOST_PIXEL_UNITS; i++)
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
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Band uiBand started on pixel coprocessor uiUnit.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::Band(uint16 uiUnit, uint16 uiBand)
{
	uint16	uiResult;

	uiResult = macUnits[uiUnit + 1].WriteJob(offsetof(SRaster65PixelJob, uiBand), &uiBand, sizeof(uint16));
	if (uiResult == KERNAL_DEVICE_SUCCESS)
	{
		uiResult = macUnits[uiUnit + 1].Start(RASTER65_PIXELS_BAND);
	}
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return Fail(RASTER65_HOST_BAND, uiResult);
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Band uiBand finished on pixel coprocessor uiUnit, and its two planes
// read into the frame's.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::FinishBand(uint16 uiUnit, uint16 uiBand, uint8* puiFrame)
{
	CCoprocessor*	pcUnit;
	uint16			uiResult;
	uint32			uiOffset;

	pcUnit = &macUnits[uiUnit + 1];
	uiResult = pcUnit->Finish(RASTER65_HOST_TICKS);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return Fail(RASTER65_HOST_BAND, uiResult);
	}
	uiOffset = (uint32)uiBand * RASTER65_BAND_PIXELS;
	uiResult = pcUnit->Read(masPixels[uiUnit].pBandIndices.GetAddress(), &puiFrame[uiOffset], RASTER65_BAND_PIXELS);
	if (uiResult == KERNAL_DEVICE_SUCCESS)
	{
		uiResult = pcUnit->Read(masPixels[uiUnit].pBandPalettes.GetAddress(), &puiFrame[RASTER65_FRAME_PIXELS + uiOffset], RASTER65_BAND_PIXELS);
	}
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return Fail(RASTER65_HOST_NOT_READ, uiResult);
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A frame of the mesh Load wrote started, posed and seen as the bone
// words say (Raster65BoneWords, the mesh's bones of each): the vertex
// stage and the bin.  The words are copied, so they can be changed once
// it returns.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::StartGeometry(uint16* puiBones, uint16* puiFlags)
{
	CCoprocessor*	pcUnit;
	uint16			uiResult;
	uint32			uiBoneBytes;

	muiError = 0;
	muiResult = 0;
	if (muiNumVertices == 0)
	{
		return Fail(RASTER65_HOST_NO_MESH, 0);
	}

	pcUnit = &macUnits[0];
	uiBoneBytes = (uint32)muiNumBones * RASTER65_BONE_WORDS * sizeof(uint16);
	if (!Write(pcUnit, msGeometry.pBones.GetAddress(), puiBones, uiBoneBytes) ||
		!Write(pcUnit, msGeometry.pBoneFlags.GetAddress(), puiFlags, uiBoneBytes))
	{
		return false;
	}
	uiResult = pcUnit->Start(RASTER65_GEOMETRY_FRAME);
	return (uiResult == KERNAL_DEVICE_SUCCESS) ? true : Fail(RASTER65_HOST_GEOMETRY, uiResult);
}


//////////////////////////////////////////////////////////////////////////
//
// Waits for StartGeometry's job, gives its screen and bands to the pixel
// coprocessors and starts bands 0 to 2, side by side.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::StartBands(void)
{
	CCoprocessor*	pcUnit;
	uint16			uiResult;
	uint32			uiAddress;
	uint16			uiBand;
	uint16			i;

	pcUnit = &macUnits[0];
	uiResult = pcUnit->Finish(RASTER65_HOST_TICKS);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return Fail(RASTER65_HOST_GEOMETRY, uiResult);
	}

	uiResult = pcUnit->Read(msGeometry.pScreen.GetAddress(), mpuiScreen, (uint32)muiNumVertices * sizeof(SRaster65Vertex));
	if (uiResult == KERNAL_DEVICE_SUCCESS)
	{
		uiResult = pcUnit->Read(msGeometry.pBandCounts.GetAddress(), mauiBandCounts, sizeof(mauiBandCounts));
	}
	for (uiBand = 0; (uiBand < RASTER65_BANDS) && (uiResult == KERNAL_DEVICE_SUCCESS); uiBand++)
	{
		uiAddress = (uint32)uiBand * RASTER65_MAX_TRIANGLES * sizeof(uint16);
		if (mauiBandCounts[uiBand] > 0)
		{
			uiResult = pcUnit->Read(msGeometry.pBandTriangles.GetAddress() + uiAddress, &mpuiBands[uiAddress], (uint32)mauiBandCounts[uiBand] * sizeof(uint16));
		}
	}
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return Fail(RASTER65_HOST_NOT_READ, uiResult);
	}
	for (i = 0; i < RASTER65_HOST_PIXEL_UNITS; i++)
	{
		pcUnit = &macUnits[i + 1];
		if (!Write(pcUnit, masPixels[i].pScreen.GetAddress(), mpuiScreen, (uint32)muiNumVertices * sizeof(SRaster65Vertex)) ||
			!Write(pcUnit, masPixels[i].pBandCounts.GetAddress(), mauiBandCounts, sizeof(mauiBandCounts)))
		{
			return false;
		}
		for (uiBand = 0; uiBand < RASTER65_BANDS; uiBand++)
		{
			uiAddress = (uint32)uiBand * RASTER65_MAX_TRIANGLES * sizeof(uint16);
			if (!Write(pcUnit, masPixels[i].pBandTriangles.GetAddress() + uiAddress, &mpuiBands[uiAddress], (uint32)mauiBandCounts[uiBand] * sizeof(uint16)))
			{
				return false;
			}
		}
	}

	for (i = 0; i < RASTER65_HOST_PIXEL_UNITS; i++)
	{
		if (!Band(i, i))
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Waits for StartBands' bands, with band 3 on band 0's coprocessor after
// it, and reads them into puiFrame's two planes.
//
//////////////////////////////////////////////////////////////////////////
bool CRaster65Host::FinishBands(uint8* puiFrame)
{
	uint16	i;

	if (!FinishBand(0, 0, puiFrame) || !Band(0, 3))
	{
		return false;
	}
	for (i = 1; i < RASTER65_HOST_PIXEL_UNITS; i++)
	{
		if (!FinishBand(i, i, puiFrame))
		{
			return false;
		}
	}
	return FinishBand(0, 3, puiFrame);
}


//////////////////////////////////////////////////////////////////////////
//
// The coprocessors closed (the driver resets them) and the buffers freed:
// a mesh must be loaded again.
//
//////////////////////////////////////////////////////////////////////////
void CRaster65Host::Close(void)
{
	uint16	i;

	for (i = 0; i < RASTER65_HOST_UNITS; i++)
	{
		if (mabOpen[i])
		{
			macUnits[i].Close();
			mabOpen[i] = false;
		}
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
	muiNumVertices = 0;
	muiNumBones = 0;
}
