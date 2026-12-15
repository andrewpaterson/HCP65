#ifndef __RASTER_65_HOST_H__
#define __RASTER_65_HOST_H__
#include "UserLib/HCP65User.h"
#include "UserLib/HCP65CoprocessorBoard.h"
#include "Raster65Jobs.h"
#include "Raster65Mesh.h"


#define RASTER65_HOST_UNITS			4		//The Coprocessor Board's: the geometry on the first, the bands on the others.
#define RASTER65_HOST_PIXEL_UNITS	(RASTER65_HOST_UNITS - 1)
#define RASTER65_HOST_COUNTS		6		//SRaster65GeometryJob's words from uiNumRuns to iCentreY.
#define RASTER65_HOST_TICKS			(KERNAL_DEVICE_TICKS_PER_SECOND * 8)	//The longest a load or a job may take.

//CRaster65Host's errors (GetError): the step that failed.
#define RASTER65_HOST_NO_MEMORY		1
#define RASTER65_HOST_NOT_OPENED	2
#define RASTER65_HOST_NOT_LOADED	3
#define RASTER65_HOST_NO_TABLES		4
#define RASTER65_HOST_TOO_LARGE		5
#define RASTER65_HOST_NOT_WRITTEN	6
#define RASTER65_HOST_GEOMETRY		7
#define RASTER65_HOST_NOT_READ		8
#define RASTER65_HOST_BAND			9
#define RASTER65_HOST_NO_MESH		10		//StartGeometry before a mesh was loaded.


//Design page: Docs/hcp65/design/raster.md
//Raster65Lib on the HCP65: the host's side of the Coprocessor Board (UserLib's CCoprocessor over COPROC.DRV).  Open
//loads the geometry program onto the first coprocessor and the pixel program onto the others and runs their first
//jobs, which make their own tables; Load writes a mesh's tables into them.  A frame is three calls, so that the host
//has something else to do while the coprocessors work: StartGeometry writes a pose's bone words (Raster65BoneWords) and
//starts the geometry's job; StartBands waits for it, copies its screen and bands to the pixel coprocessors and starts
//three bands side by side; FinishBands waits for them and the fourth, and reads their planes into the frame, a view's
//two planes (the indices, then the palette numbers, RASTER65_FRAME_BYTES).  The next frame's StartGeometry can follow
//straight away.  Each coprocessor is stopped between jobs, so the host reads and writes its memory.
class CRaster65Host
{
protected:
	CCoprocessor			macUnits[RASTER65_HOST_UNITS];
	bool					mabOpen[RASTER65_HOST_UNITS];
	SRaster65GeometryJob	msGeometry;
	SRaster65PixelJob		masPixels[RASTER65_HOST_PIXEL_UNITS];
	uint8*					mpuiScreen;		//The geometry's screen vertices and bands, on their way to the pixel coprocessors.
	uint8*					mpuiBands;
	uint16					mauiBandCounts[RASTER65_BANDS];
	uint16					muiNumVertices;
	uint16					muiNumBones;
	uint16					muiError;
	uint16					muiResult;		//The CCoprocessor result of the step that failed.

public:
	void	Init(void);
	void	Kill(void);

	bool	Open(const char* szGeometry, const char* szPixels, uint16 uiFocal);
	bool	Load(CRaster65Mesh* pcMesh);
	bool	StartGeometry(uint16* puiBones, uint16* puiFlags);
	bool	StartBands(void);
	bool	FinishBands(uint8* puiFrame);
	void	Close(void);

	uint16	GetError(void);
	uint16	GetResult(void);

protected:
	bool	Fail(uint16 uiError, uint16 uiResult);
	bool	Write(CCoprocessor* pcUnit, uint32 uiAddress, const void* pvSource, uint32 uiLength);
	bool	Band(uint16 uiUnit, uint16 uiBand);
	bool	FinishBand(uint16 uiUnit, uint16 uiBand, uint8* puiFrame);
};


#endif // __RASTER_65_HOST_H__
