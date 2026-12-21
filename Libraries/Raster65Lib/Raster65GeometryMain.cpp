#include "Coprocessor/Coproc.h"
#include "Raster65.h"
#include "Raster65Jobs.h"


//The geometry program's job block (Raster65Jobs.h), found by the host through the program's header.
extern "C" SRaster65GeometryJob	CoprocJob;
SRaster65GeometryJob			CoprocJob = { { RASTER65_GEOMETRY_ID, RASTER65_JOB_VERSION, 0, sizeof(SRaster65GeometryJob), 0, COPROCESSOR_JOB_IDLE, 0, 0 } };


//////////////////////////////////////////////////////////////////////////
//
// The block pointed at the tables the host writes and reads.
//
//////////////////////////////////////////////////////////////////////////
static void Raster65GeometryPoint(void)
{
	CoprocJob.pBones.Set(gauiRaster65Bones);
	CoprocJob.pBoneFlags.Set(gauiRaster65BoneFlags);
	CoprocJob.pRuns.Set(gauiRaster65Runs);
	CoprocJob.pItems.Set(gauiRaster65Items);
	CoprocJob.pVertexA.Set(gauiRaster65VertexA);
	CoprocJob.pVertexB.Set(gauiRaster65VertexB);
	CoprocJob.pExtras.Set(gauiRaster65Extras);
	CoprocJob.pU.Set(gauiRaster65U);
	CoprocJob.pV.Set(gauiRaster65V);
	CoprocJob.pTriangles.Set(gauiRaster65Triangles);
	CoprocJob.pScreen.Set(gasRaster65Screen);
	CoprocJob.pBandTriangles.Set(gauiRaster65BandTriangles);
	CoprocJob.pBands.Set(&gsRaster65Bands);
}


//////////////////////////////////////////////////////////////////////////
//
// The job loop: resident, it waits for a job, does it and tells the main
// processor.
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	uint16	uiCommand;

	for (;;)
	{
		uiCommand = CoprocWaitForJob(&CoprocJob.sHeader);
		if (uiCommand == RASTER65_GEOMETRY_TABLES)
		{
			Raster65MakeDepthReciprocals(CoprocJob.uiFocal);
			Raster65MakeRowReciprocals();
			Raster65GeometryPoint();
			CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_DONE, 0);
		}
		else if ((uiCommand >= RASTER65_GEOMETRY_FRAME) && (uiCommand <= RASTER65_GEOMETRY_BIN_C))
		{
			//The assembly needs a run and a vertex.
			if ((CoprocJob.uiNumRuns == 0) || (CoprocJob.uiNumRuns > RASTER65_MAX_BONES) || (CoprocJob.uiNumVertices == 0) || (CoprocJob.uiNumVertices > RASTER65_MAX_VERTICES) ||
				(CoprocJob.uiNumTriangles > RASTER65_MAX_TRIANGLES))
			{
				CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_FAILED, RASTER65_JOB_BAD_ARGUMENT);
				continue;
			}
			guiRaster65NumRuns = CoprocJob.uiNumRuns;
			guiRaster65NumVertices = CoprocJob.uiNumVertices;
			guiRaster65NumTriangles = CoprocJob.uiNumTriangles;
			guiRaster65Ambient = CoprocJob.uiAmbient;
			giRaster65CentreX = CoprocJob.iCentreX;
			giRaster65CentreY = CoprocJob.iCentreY;
			if (uiCommand == RASTER65_GEOMETRY_FRAME)
			{
				Raster65GeometryAssembly();
			}
			else if (uiCommand == RASTER65_GEOMETRY_FRAME_C)
			{
				Raster65Geometry();
			}
			if ((uiCommand == RASTER65_GEOMETRY_FRAME) || (uiCommand == RASTER65_GEOMETRY_BIN))
			{
				Raster65BinAssembly();
			}
			else
			{
				Raster65Bin();
			}
			CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_DONE, 0);
		}
		else
		{
			CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_FAILED, RASTER65_JOB_UNKNOWN);
		}
	}
	return 0;
}
