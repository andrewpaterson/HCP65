#include "CoprocLib/Coproc.h"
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
	CoprocJob.pBandCounts.Set(gauiRaster65BandCounts);
	CoprocJob.pBandIndices.Set(gauiRaster65BandIndices);
	CoprocJob.pBandPalettes.Set(gauiRaster65BandPalettes);
}


//////////////////////////////////////////////////////////////////////////
//
// The band by Raster65Band.asm: what it draws given where its triangles'
// list is, how many there are and its first row.  The band is cleared
// already.  Here, not in Raster65Band.cpp, as only the pixel program
// links the assembly (the PC's tests compile Raster65Band.cpp).
//
//////////////////////////////////////////////////////////////////////////
static void Raster65BandByAssembly(uint16 uiBand)
{
	giRaster65BandRowTop = (int16)(uiBand * RASTER65_BAND_ROWS);
	guiRaster65BandCount = gauiRaster65BandCounts[uiBand];
	guiRaster65BandListOffset = (uint16)(uiBand * RASTER65_MAX_TRIANGLES * 2);
	if (guiRaster65BandCount != 0)
	{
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
			if (CoprocJob.uiBand >= RASTER65_BANDS)
			{
				CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_FAILED, RASTER65_JOB_BAD_ARGUMENT);
				continue;
			}
			Raster65ClearBand();
			if (uiCommand == RASTER65_PIXELS_BAND)
			{
				Raster65BandByAssembly(CoprocJob.uiBand);
			}
			else
			{
				Raster65Band(CoprocJob.uiBand);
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
