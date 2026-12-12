#include "Raster65.h"


//Both coprocessors' tables (Raster65.h): the screen's vertices, the triangles and the bands' lists.
SRaster65Vertex	gasRaster65Screen[RASTER65_MAX_VERTICES];
uint16			gauiRaster65Triangles[RASTER65_MAX_TRIANGLES * 3];
uint16			guiRaster65NumTriangles;
uint16			gauiRaster65BandTriangles[RASTER65_BANDS * RASTER65_MAX_TRIANGLES];
uint16			gauiRaster65BandCounts[RASTER65_BANDS];
