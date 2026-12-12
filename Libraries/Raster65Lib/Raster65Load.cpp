#include <string.h>
#include "Raster65Mesh.h"


//////////////////////////////////////////////////////////////////////////
//
// The tables into this program's, which the stages read (Raster65.h):
// all but the bones' words, which are each frame's.  For drawing with
// the stages on the PC, the reference: a host on the HCP65 gives the
// tables to the coprocessors instead (Raster65Jobs.h), and doesn't link
// this.
//
//////////////////////////////////////////////////////////////////////////
void CRaster65Mesh::Load(void)
{
	memcpy(gauiRaster65Runs, mauiRuns.GetData(), mauiRuns.ByteSize());
	guiRaster65NumRuns = (uint16)(mauiRuns.NumElements() / 2);
	memcpy(gauiRaster65Items, mauiItems.GetData(), mauiItems.ByteSize());
	memcpy(gauiRaster65VertexA, mauiVertexA.GetData(), mauiVertexA.ByteSize());
	memcpy(gauiRaster65VertexB, mauiVertexB.GetData(), mauiVertexB.ByteSize());
	memcpy(gauiRaster65Extras, mauiExtras.GetData(), mauiExtras.ByteSize());
	memcpy(gauiRaster65U, mauiU.GetData(), mauiU.ByteSize());
	memcpy(gauiRaster65V, mauiV.GetData(), mauiV.ByteSize());
	guiRaster65NumVertices = (uint16)NumVertices();
	memcpy(gauiRaster65Triangles, mauiTriangles.GetData(), mauiTriangles.ByteSize());
	guiRaster65NumTriangles = (uint16)NumTriangles();
	memcpy(gauiRaster65TextureRed, mauiTextureRed.GetData(), RASTER65_TEXELS);
	memcpy(gauiRaster65TextureGreen, mauiTextureGreen.GetData(), RASTER65_TEXELS);
	memcpy(gauiRaster65TextureBlue, mauiTextureBlue.GetData(), RASTER65_TEXELS);
	guiRaster65Ambient = RASTER65_AMBIENT;
	giRaster65CentreX = (RASTER65_WIDTH * RASTER65_SUBPIXELS) / 2;
	giRaster65CentreY = (RASTER65_HEIGHT * RASTER65_SUBPIXELS) / 2;
}
