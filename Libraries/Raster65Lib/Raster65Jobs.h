#ifndef __RASTER_65_JOBS_H__
#define __RASTER_65_JOBS_H__
#include "User/HCP65CoprocessorBoard.h"
#include "Raster65.h"


//The job blocks of Raster65Lib's two coprocessor programs and their hosts (HCP65/Coprocessor's: their addresses are in the
//programs' headers, and each starts with SCoprocJobHeader).  Every member is a whole number of words, so the 65 compiler
//and a host lay them out the same.
//
//The geometry program (Raster65GeometryMain.cpp) draws nothing: its first job, RASTER65_GEOMETRY_TABLES, makes the
//depth reciprocals for uiFocal and points the block at its tables, and the host then writes the mesh's tables into
//them once and the bones' words each frame.  RASTER65_GEOMETRY_FRAME runs the vertex stage by the assembly, and
//RASTER65_GEOMETRY_FRAME_C by the C, with the block's counts and centre, then the bin: the screen's vertices, the bands
//(pBands) and their lists, one after another, are then for the host to give the pixel programs.  RASTER65_GEOMETRY_BIN
//and RASTER65_GEOMETRY_BIN_C run the bin alone, on the screen's vertices as they are: the tests give it their own.
//
//The pixel program (Raster65PixelsMain.cpp) draws a band: its first job, RASTER65_PIXELS_TABLES, makes its
//reciprocals and light tables and points the block at its tables, and the host writes the texture and the triangles
//once and, each frame, the screen's vertices, the band's list and its rows, count and columns.  RASTER65_PIXELS_BAND
//clears the band and draws it by the assembly, and RASTER65_PIXELS_BAND_C by the C.  The band's colours are left as the
//two planes of a view's frame, in pBandIndices and pBandPalettes, black outside its columns.
#define RASTER65_GEOMETRY_ID		0x4F454752	//"RGEO".
#define RASTER65_PIXELS_ID			0x58495052	//"RPIX".
#define RASTER65_JOB_VERSION		4

#define RASTER65_GEOMETRY_TABLES	1
#define RASTER65_GEOMETRY_FRAME		2
#define RASTER65_GEOMETRY_FRAME_C	3
#define RASTER65_GEOMETRY_BIN		4
#define RASTER65_GEOMETRY_BIN_C		5

#define RASTER65_PIXELS_TABLES		1
#define RASTER65_PIXELS_BAND		2
#define RASTER65_PIXELS_BAND_C		3

#define RASTER65_JOB_UNKNOWN		7			//uiError for a command it doesn't know,
#define RASTER65_JOB_BAD_ARGUMENT	8			//and for a band or a count its tables can't take.


struct SRaster65GeometryJob
{
	SCoprocJobHeader					sHeader;
	uint16								uiFocal;
	uint16								uiNumRuns;
	uint16								uiNumVertices;
	uint16								uiNumTriangles;
	uint16								uiAmbient;
	int16								iCentreX;
	int16								iCentreY;
	uint16								uiReserved;
	CCoprocPointer<uint16>				pBones;
	CCoprocPointer<uint16>				pBoneFlags;
	CCoprocPointer<uint16>				pRuns;
	CCoprocPointer<uint16>				pItems;
	CCoprocPointer<uint16>				pVertexA;
	CCoprocPointer<uint16>				pVertexB;
	CCoprocPointer<uint16>				pExtras;
	CCoprocPointer<uint16>				pU;
	CCoprocPointer<uint16>				pV;
	CCoprocPointer<uint16>				pTriangles;
	CCoprocPointer<SRaster65Vertex>		pScreen;
	CCoprocPointer<uint16>				pBandTriangles;
	CCoprocPointer<SRaster65Bands>		pBands;
};


struct SRaster65PixelJob
{
	SCoprocJobHeader					sHeader;
	uint16								uiRowTop;		//The band's first row on the screen,
	uint16								uiRows;			//its rows,
	uint16								uiNumTriangles;	//its triangles, in pBandTriangles,
	uint16								uiLeft;			//and the columns they are in, from this one
	uint16								uiRight;		//to before this one.
	uint16								uiReserved;
	CCoprocPointer<uint8>				pTextureRed;
	CCoprocPointer<uint8>				pTextureGreen;
	CCoprocPointer<uint8>				pTextureBlue;
	CCoprocPointer<uint16>				pTriangles;
	CCoprocPointer<SRaster65Vertex>		pScreen;
	CCoprocPointer<uint16>				pBandTriangles;
	CCoprocPointer<uint8>				pBandIndices;
	CCoprocPointer<uint8>				pBandPalettes;
};


#endif // __RASTER_65_JOBS_H__
