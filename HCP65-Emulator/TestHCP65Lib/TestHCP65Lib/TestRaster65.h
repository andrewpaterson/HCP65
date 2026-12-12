#ifndef __TEST_RASTER_65_H__
#define __TEST_RASTER_65_H__
#include "BaseLib/PrimitiveTypes.h"


//The small Goober drawn on the PC as DRGView draws him (TestRaster65.cpp), for TestHCP65KernalDRGView to compare the
//machine's frame with: his tables made fMakeWalk of the way through his walk, then posed at fPoseWalk and turned
//fAngle radians, into puiFrame's RASTER65_WIDTH by RASTER65_HEIGHT direct colour pixels.
bool TestRaster65DrawGoober(float32 fMakeWalk, float32 fPoseWalk, float32 fAngle, uint16* puiFrame);


#endif // __TEST_RASTER_65_H__
