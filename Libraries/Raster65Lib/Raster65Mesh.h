#ifndef __RASTER_65_MESH_H__
#define __RASTER_65_MESH_H__
#include "BaseLib/ArrayTemplate.h"
#include "BaseLib/ArrayUint8.h"
#include "BaseLib/ArrayUint16.h"
#include "BaseLib/Chars.h"
#include "BaseLib/GeometricTypes.h"
#include "BaseLib/WorkProgress.h"
#include "Raster65.h"


#define RASTER65_LIGHT_SCALE	97.0f	//A normal facing the light is this many of the vertex stage's light.


class CInstanceMesh;
class CCookedMesh;
class CSceneAnimation;


//How a mesh is turned and seen: the point it turns about (where it is posed, in the scene's units), the view's units
//for one of the scene's, how far the eye is from that point in view units, and the focal length in subpixels.  The
//mesh's bounds fit nine tenths of the screen however it's turned, and its farthest point is RASTER65_TURNTABLE_DEPTH
//view units away.
struct SRaster65Turntable
{
	SFloat32Vec3	sCentre;
	float32			fScale;
	int16			iDistance;
	uint16			uiFocal;
};


//A bone's shape in the mesh: the centre its items are kept from, in the mesh's bound space, and the size of a step of
//an item's byte.
struct SRaster65BoneShape
{
	SFloat32Vec3	sCentre;
	float32			fStep;
};


//A bone of a pose, baked: the bone's turn (its scale taken out) as a matrix, by rows, with 14 bits of fraction, for the
//light; the same as matrix bytes (times four times the view's scale, the bone's and its step's), the rows across and
//towards the eye, which the turntable turns, with 7 bits of fraction, and the row up, which it doesn't, whole; and
//where it puts its centre, in view units from the turntable's centre.  A pose's bones are turned for the view each
//frame (Raster65BoneWords), so what can be worked out here is.
struct SRaster65BakedBone
{
	int16	aiTurn[9];
	int16	aiAcross[3];
	int16	aiTowards[3];
	int16	aiUp[3];
	int16	aiCentre[3];
};


//The eye each frame: the turntable's angle as its cosine and sine, with 14 bits of fraction; the light's direction
//(towards it, x right, y up, z towards the eye) turned back by that angle, so that a bone is lit without being turned,
//times RASTER65_LIGHT_SCALE with 7 bits of fraction; and how far the eye is, in view units.
struct SRaster65View
{
	int16	iCos;
	int16	iSin;
	int16	aiLight[3];
	int16	iDistance;
};


typedef CArrayTemplate<SRaster65BoneShape>	CArrayRaster65BoneShape;


#define RASTER65_TURNTABLE_DEPTH	24000
#define RASTER65_AMBIENT			64


//Design page: Docs/hcp65/design/raster.md
//A mesh's tables for the vertex stage and the band (Raster65.h), made on the host from an instance's mesh as it is
//drawn (its editor's output, cooked) and its first material's diffuse image, at 256 by 256 in 5 bit channels.  A
//vertex's weights are kept as bytes adding up to 256, most first, one of no more than 127 besides its heaviest; one with
//none is moved by a bone of its own that leaves it where it was bound.  Its bones are the instance's palette's, then
//that one if it's needed.  Load puts the tables where the stages read them, in this program (Raster65Load.cpp, for the
//reference on the PC).
class CRaster65Mesh
{
public:
	CArrayUint16				mauiRuns;
	CArrayUint16				mauiItems;
	CArrayUint16				mauiVertexA;
	CArrayUint16				mauiVertexB;
	CArrayUint16				mauiExtras;
	CArrayUint16				mauiU;
	CArrayUint16				mauiV;
	CArrayUint16				mauiTriangles;
	CArrayLargeUint8			mauiTextureRed;
	CArrayLargeUint8			mauiTextureGreen;
	CArrayLargeUint8			mauiTextureBlue;
	CArrayRaster65BoneShape		masBones;
	size						muiNumMatrices;	//The bones the instance's palette poses (one for a rigid mesh): all but the unweighted bone.
	SRaster65Turntable			msTurntable;
	size						muiClamped;		//Items further from their bone's centre than a byte reaches.
	CChars						mszError;

	void	Init(void);
	void	Kill(void);

	bool	Make(CInstanceMesh* pcInstanceMesh, float32 fFieldOfView, CWorkProgress* pcProgress = NULL);
	void	Load(void);		//Raster65Load.cpp.

	size	NumVertices(void);
	size	NumTriangles(void);
	size	NumBones(void);
	size	NumItems(void);

protected:
	bool	MakeTurntable(CInstanceMesh* pcInstanceMesh, float32 fFieldOfView);
	void	MakeTexture(CInstanceMesh* pcInstanceMesh, CCookedMesh* pcCooked);
};


//The instance mesh's bones as its connections pose them now, baked into pasBones (pcMesh->NumBones of them).
bool	Raster65BakeBones(CInstanceMesh* pcInstanceMesh, CRaster65Mesh* pcMesh, SRaster65BakedBone* pasBones);

//The time of the animation's first track's key nearest fTime, fTime if it has none: a pose baked there is its keys,
//with nothing blended (DRGViewPlan G6 (b)).
float32	Raster65NearestKeyTime(CSceneAnimation* pcAnimation, float32 fTime);

//A view looking at the turntable turned by fAngle (radians, about the vertical), lit from the light's usual place.
void	Raster65MakeView(SRaster65View* psView, SRaster65Turntable* psTurntable, float32 fAngle);

//The vertex stage's bone words (gauiRaster65Bones and gauiRaster65BoneFlags's form) for a pose's baked bones seen by
//psView, in whole numbers only: it is the host's each frame.
void	Raster65BoneWords(SRaster65BakedBone* pasBones, uint16 uiNumBones, SRaster65View* psView, uint16* puiBones, uint16* puiFlags);


#endif // __RASTER_65_MESH_H__
