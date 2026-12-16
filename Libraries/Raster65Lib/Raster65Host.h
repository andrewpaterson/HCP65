#ifndef __RASTER_65_HOST_H__
#define __RASTER_65_HOST_H__
#include "SupportLib/Int32Rect.h"
#include "UserLib/HCP65User.h"
#include "UserLib/HCP65CoprocessorBoard.h"
#include "Raster65Jobs.h"
#include "Raster65Mesh.h"


#define RASTER65_HOST_UNITS			(1 + RASTER65_BANDS)	//The Coprocessor Board's: the geometry on the first, a band on each of the others.
#define RASTER65_HOST_COUNTS		6		//SRaster65GeometryJob's words from uiNumRuns to iCentreY,
#define RASTER65_HOST_BAND_WORDS	5		//and SRaster65PixelJob's from uiRowTop to uiRight.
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
#define RASTER65_HOST_NO_MESH		10		//NextFrame before a mesh was loaded.


//Design page: Docs/hcp65/design/raster.md
//Raster65Lib on the HCP65: the host's side of the Coprocessor Board (UserLib's CCoprocessor over COPROC.DRV).  Open has
//its coprocessors allocated, loads the geometry program onto the first and the pixel program onto the others and runs
//their first jobs, which make their own tables; Load writes a mesh's tables into them.  Unload gives up the mesh and
//keeps the coprocessors, for Open to be called again with the next one; Close gives them back.  Frames are drawn in
//step, three under way at a time: each NextFrame starts the geometry of one from its bone words (Raster65BoneWords),
//starts the bands of the one before from the screen and the bands' lists its geometry made, and reads the one before
//that into the frame, a view's two planes (the indices, then the palette numbers, RASTER65_FRAME_BYTES).  Only the rows
//the mesh covers are read, and the frame is cleared where the last one covered more, so the caller gives every call the
//same frame and leaves it be, and shows only the part that has changed.  The coprocessors run until the next call,
//while the host shows the frame.  Each is stopped between jobs, so the host reads and writes its memory.
class CRaster65Host
{
protected:
	CCoprocessor			macUnits[RASTER65_HOST_UNITS];
	bool					mbAllocated;	//It has all of them, from the first Open to Close.
	SRaster65GeometryJob	msGeometry;
	SRaster65PixelJob		masPixels[RASTER65_BANDS];
	uint8*					mpuiScreen;		//The geometry's screen vertices and bands, on their way to the pixel coprocessors.
	uint8*					mpuiBands;
	SRaster65Bands			msBands;		//The last geometry's read,
	SRaster65Bands			msDrawing;		//and those the pixel coprocessors draw.
	CInt32Rect				mcCovered;		//What the caller's frame has something in.
	bool					mbGeometry;		//A frame's geometry has been started,
	bool					mbBands;		//and the bands of the one before it.
	uint16					muiNumVertices;
	uint16					muiNumBones;
	uint16					muiError;
	uint16					muiResult;		//The CCoprocessor result of the step that failed.

public:
	void	Init(void);
	void	Kill(void);

	bool	Open(const char* szGeometry, const char* szPixels, uint16 uiFocal);
	bool	Load(CRaster65Mesh* pcMesh);
	bool	NextFrame(uint16* puiBones, uint16* puiFlags, uint8* puiFrame, bool* pbDrawn, CInt32Rect* pcChanged);
	void	Unload(void);
	void	Close(void);

	uint16	GetError(void);
	uint16	GetResult(void);

protected:
	bool	Fail(uint16 uiError, uint16 uiResult);
	bool	Write(CCoprocessor* pcUnit, uint32 uiAddress, const void* pvSource, uint32 uiLength);
	bool	StartGeometry(uint16* puiBones, uint16* puiFlags);
	bool	FinishGeometry(void);
	bool	TurnBands(uint8* puiFrame);
	void	ClearLast(uint8* puiFrame, CInt32Rect* pcChanged);
	void	ClearRows(uint8* puiFrame, int32 iTop, int32 iBottom);
	bool	StartBand(uint16 uiBand, uint8* puiList);
	bool	FinishBand(uint16 uiBand, uint8* puiFrame);
};


#endif // __RASTER_65_HOST_H__
