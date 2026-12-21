#include "Coprocessor/Coproc.h"
#include "Raster65.h"
#include "Raster65Jobs.h"


//The pixel program's job block (Raster65Jobs.h), found by the host through the program's header.
extern "C" SRaster65PixelJob	CoprocJob;
SRaster65PixelJob				CoprocJob = { { RASTER65_PIXELS_ID, RASTER65_JOB_VERSION, 0, sizeof(SRaster65PixelJob), 0, COPROCESSOR_JOB_IDLE, 0, 0 } };


//////////////////////////////////////////////////////////////////////////
//
// The block pointed at the tables the host writes and reads.
//
//////////////////////////////////////////////////////////////////////////
static void Raster65PixelsPoint(void)
{
	CoprocJob.pTextureRed.Set(gauiRaster65TextureRed);
	CoprocJob.pTextureGreen.Set(gauiRaster65TextureGreen);
	CoprocJob.pTextureBlue.Set(gauiRaster65TextureBlue);
	CoprocJob.pTriangles.Set(gauiRaster65Triangles);
	CoprocJob.pScreen.Set(gasRaster65Screen);
	CoprocJob.pBandTriangles.Set(gauiRaster65BandTriangles);
	CoprocJob.pBandIndices.Set(gauiRaster65BandIndices);
	CoprocJob.pBandPalettes.Set(gauiRaster65BandPalettes);
}


//////////////////////////////////////////////////////////////////////////
//
// The job's band cleared, then its triangles, whose list the host wrote at
// the start of gauiRaster65BandTriangles, drawn, by the assembly or by the
// C.
//
//////////////////////////////////////////////////////////////////////////
static void Raster65PixelsBand(bool bAssembly)
{
	giRaster65BandRowTop = (int16)CoprocJob.uiRowTop;
	guiRaster65BandRows = CoprocJob.uiRows;
	guiRaster65BandCount = CoprocJob.uiNumTriangles;
	guiRaster65BandLeft = CoprocJob.uiLeft;
	guiRaster65BandRight = CoprocJob.uiRight;
	guiRaster65BandListOffset = 0;
	Raster65FindClear();
	if (!bAssembly)
	{
		Raster65ClearBand();
		Raster65Band();
		return;
	}
	Raster65ClearBandAssembly();
	if (guiRaster65BandCount != 0)
	{
		//It needs a triangle.
		Raster65BandAssembly();
	}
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
		if (uiCommand == RASTER65_PIXELS_TABLES)
		{
			Raster65MakePixelTables();
			Raster65PixelsPoint();
			CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_DONE, 0);
		}
		else if ((uiCommand == RASTER65_PIXELS_BAND) || (uiCommand == RASTER65_PIXELS_BAND_C))
		{
			if ((CoprocJob.uiRows > RASTER65_BAND_ROWS) || (CoprocJob.uiRowTop > RASTER65_HEIGHT - CoprocJob.uiRows) || (CoprocJob.uiNumTriangles > RASTER65_MAX_TRIANGLES) ||
				(CoprocJob.uiRight > RASTER65_WIDTH) || (CoprocJob.uiLeft > CoprocJob.uiRight))
			{
				CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_FAILED, RASTER65_JOB_BAD_ARGUMENT);
				continue;
			}
			Raster65PixelsBand(uiCommand == RASTER65_PIXELS_BAND);
			CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_DONE, 0);
		}
		else
		{
			CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_FAILED, RASTER65_JOB_UNKNOWN);
		}
	}
	return 0;
}
