#ifndef __RASTER_65_H__
#define __RASTER_65_H__
#include "BaseLib/PrimitiveTypes.h"


//Raster65Lib draws a skinned, textured, lit mesh at 320 by 240 in direct colour on the Coprocessor Board's W65C816s
//(DRGView/DRGViewPlan.txt Part F).  A geometry coprocessor runs the vertex stage (Raster65Geometry) and divides the
//rows the mesh covers into a band for each pixel coprocessor, as much drawing in each, and the triangles among them
//(Raster65Bin); a pixel coprocessor sets up and fills its band's triangles (Raster65Band).  Each stage
//is written in C, the reference, and in W65C816 assembly too, which gives the same bytes:
//the C runs on the PC as well, to make the frames the tests compare.
//
//The stages read and write the tables below, by name (the assembly reads them as globals): the program that runs a stage
//has the tables it reads, and the host fills them.  The host makes the mesh's tables once (CRaster65Mesh) and the bones'
//each frame (Raster65BoneWords); the reciprocals and the light tables are made where they are used
//(Raster65MakeDepthReciprocals, Raster65MakePixelTables).

//Design page: Docs/hcp65/design/raster.md


#define RASTER65_WIDTH				320
#define RASTER65_HEIGHT				240
#define RASTER65_SUBPIXELS			16		//A screen position's x and y have 4 bits of fraction.
#define RASTER65_CENTRE_X			(RASTER65_WIDTH * RASTER65_SUBPIXELS / 2)	//The screen's centre in subpixels.
#define RASTER65_CENTRE_Y			(RASTER65_HEIGHT * RASTER65_SUBPIXELS / 2)
#define RASTER65_BANDS				3		//One for each pixel coprocessor.
#define RASTER65_BAND_ROWS			102		//The most a band has: its depths' bytes fit a 16 bit size.
#define RASTER65_BAND_PIXELS		(RASTER65_BAND_ROWS * RASTER65_WIDTH)
#define RASTER65_CLEAR_COLUMNS		16		//A band is cleared in strips this wide.
#define RASTER65_FRAME_PIXELS		((lsize)RASTER65_WIDTH * RASTER65_HEIGHT)	//More than a 16 bit size holds.
#define RASTER65_FRAME_BYTES		(RASTER65_FRAME_PIXELS * 2)	//A view's two planes: the indices, then the palette numbers.
#define RASTER65_MAX_VERTICES		4096
#define RASTER65_MAX_TRIANGLES		4096
#define RASTER65_MAX_BONES			128
#define RASTER65_MAX_ITEMS			8192U	//A mesh has fewer: four words each, its items' bytes fit a 16 bit size.
#define RASTER65_MAX_EXTRAS			8192U
#define RASTER65_BONE_WORDS			16		//A bone's words in gauiRaster65Bones and gauiRaster65BoneFlags: a bone's are at its number times 32 bytes.
#define RASTER65_RECIPROCALS		5200	//Of a height or a width in subpixels: more than the screen's width.
#define RASTER65_DEPTH_RECIPROCALS	4096	//Of a depth over 16: every depth a uint16 holds.
#define RASTER65_TEXTURE_SIZE		256		//The texture is 256 by 256, a plane of 5 bit values for each of red, green and blue.
#define RASTER65_TEXELS				((lsize)RASTER65_TEXTURE_SIZE * RASTER65_TEXTURE_SIZE)	//More than a 16 bit size holds.
#define RASTER65_LIGHT_LEVELS		32
#define RASTER65_LIGHT_ENTRIES		(RASTER65_LIGHT_LEVELS * 32)
#define RASTER65_BRIGHTEST			247		//The most a vertex's light is, over 256.
#define RASTER65_NEAREST			256		//A triangle with a corner nearer than this, or 32768 and more away, isn't drawn.
#define RASTER65_FARTHEST			32767

//What drawing costs by Raster65Band.asm and Raster65Clear.asm, for Raster65Bin to share it out: about 64 cycles each.
//They are measured, over poses of a mesh and screens of triangles of many sizes (raster.md, the bin).  Raster65Bin.asm
//multiplies by them with shifts.
#define RASTER65_COST_TRIANGLE		80		//A triangle's set-up, in each band it is in,
#define RASTER65_COST_ROW			5		//a row of it,
#define RASTER65_COST_PIXEL			4		//a pixel of it,
#define RASTER65_COST_CLEAR			4		//and a row of the band cleared, for each strip of RASTER65_CLEAR_COLUMNS.


//A vertex on the screen, as the vertex stage writes it and the band reads it (Raster65Band.asm reads it by these
//offsets).  x and y are subpixels; z is the depth, nearer smaller; u and v are texels with 8 bits of fraction; s is the
//light, 0 to RASTER65_BRIGHTEST with 8 bits of fraction.
struct SRaster65Vertex
{
	int16	x;	//0
	int16	y;	//2
	uint16	z;	//4
	uint16	u;	//6
	uint16	v;	//8
	uint16	s;	//10
};


//How the bin divided the screen: band b is the rows from auiRows[b] to before auiRows[b + 1], and its auiCounts[b]
//triangles follow those of the bands before it in gauiRaster65BandTriangles.  Nothing is drawn outside the bands, from
//the first row with a triangle to the last, nor outside the columns from uiLeft to before uiRight.  With no triangles
//they are all 0.
struct SRaster65Bands
{
	uint16	auiRows[RASTER65_BANDS + 1];
	uint16	auiCounts[RASTER65_BANDS];
	uint16	uiLeft;
	uint16	uiRight;
};


//What of a band's tables is cleared before it is drawn (Raster65Clear.asm reads it by these offsets): from a column, some
//strips of RASTER65_CLEAR_COLUMNS, and some of the tables' first rows.  The depths are cleared where the band is to be
//drawn, and the colours there and where the last band was, so that they are black everywhere else.
struct SRaster65Clear
{
	uint16	uiDepthLeft;	//0
	uint16	uiDepthStrips;	//2
	uint16	uiDepthRows;	//4
	uint16	uiColourLeft;	//6
	uint16	uiColourStrips;	//8
	uint16	uiColourRows;	//10
};


extern "C"
{
//The vertex stage's: what it reads.  A vertex's position is kept as three bytes from the centre of each bone that moves
//it (an item), a bone's items together (a run), so a bone's matrix is nine bytes and a product is one read of the maths
//tables' MathMult.  A byte b is kept as b + 128, and each sum is corrected for it.
//
//gauiRaster65Bones, a bone's 16 words: its matrix's bytes shifted left 9 (0 to 8, by rows), where its centre is (9 to 11),
//the light in its space as bytes shifted left 1 (12 to 14), and the light's correction (15).  gauiRaster65BoneFlags, a
//bone's 16 words: 0x8000 for each matrix byte of 128 or more (0 to 8), each row's correction (9 to 11), then zeros.
//gauiRaster65Runs: a run's bone (its number times 32) and its count.  gauiRaster65Items: an item's three bytes shifted left
//1, and their correction.  gauiRaster65VertexA: a vertex's heaviest item (its number times 6), its number of bones, its
//heaviest bone (times 32) and its normal's correction.  gauiRaster65VertexB: its normal's three bytes shifted left 9, and
//a zero.  gauiRaster65Extras, a vertex's other bones in turn after its heaviest's: the item (times 6), its weight over 256
//shifted left 9 and left 8, and a zero.
extern uint16			gauiRaster65Bones[RASTER65_MAX_BONES * RASTER65_BONE_WORDS];
extern uint16			gauiRaster65BoneFlags[RASTER65_MAX_BONES * RASTER65_BONE_WORDS];
extern uint16			gauiRaster65Runs[RASTER65_MAX_BONES * 2];
extern uint16			guiRaster65NumRuns;
extern uint16			gauiRaster65Items[RASTER65_MAX_ITEMS * 4];
extern uint16			gauiRaster65VertexA[RASTER65_MAX_VERTICES * 4];
extern uint16			gauiRaster65VertexB[RASTER65_MAX_VERTICES * 4];
extern uint16			gauiRaster65Extras[RASTER65_MAX_EXTRAS * 4];
extern uint16			gauiRaster65U[RASTER65_MAX_VERTICES];
extern uint16			gauiRaster65V[RASTER65_MAX_VERTICES];
extern uint16			gauiRaster65DepthReciprocals[RASTER65_DEPTH_RECIPROCALS];
extern uint16			guiRaster65NumVertices;
extern uint16			guiRaster65Ambient;
extern int16			giRaster65CentreX;
extern int16			giRaster65CentreY;
extern int16			gaiRaster65Out[RASTER65_MAX_ITEMS * 3];	//Each item where its bone puts it.

//The bin's: what its costs are shared between a triangle's rows with, and its division of the screen.
extern uint16			gauiRaster65RowReciprocals[RASTER65_HEIGHT + 1];
extern SRaster65Bands	gsRaster65Bands;

//Both coprocessors': the vertex stage writes the screen's vertices, and the bin the bands' triangles, one band's after
//another's; a band reads the screen's and its own.
extern SRaster65Vertex	gasRaster65Screen[RASTER65_MAX_VERTICES];
extern uint16			gauiRaster65Triangles[RASTER65_MAX_TRIANGLES * 3];
extern uint16			guiRaster65NumTriangles;
extern uint16			gauiRaster65BandTriangles[RASTER65_BANDS * RASTER65_MAX_TRIANGLES];

//The band's: a band of colours (direct colour pixels, DRGView A1) as the two planes of a view's frame (their low bytes,
//the indices, and their high bytes, the palette numbers) and depths, the texture, the reciprocals and the light
//tables, which give a channel at a level already in its place in the pixel.  The band drawn is guiRaster65BandRows rows
//from giRaster65BandRowTop, nothing of it outside the columns from guiRaster65BandLeft to before guiRaster65BandRight,
//and its triangles guiRaster65BandCount from the byte guiRaster65BandListOffset of
//gauiRaster65BandTriangles.
extern uint16			gauiRaster65Depth[RASTER65_BAND_PIXELS];
extern uint8			gauiRaster65BandIndices[RASTER65_BAND_PIXELS];
extern uint8			gauiRaster65BandPalettes[RASTER65_BAND_PIXELS];
extern uint8			gauiRaster65TextureRed[RASTER65_TEXELS];
extern uint8			gauiRaster65TextureGreen[RASTER65_TEXELS];
extern uint8			gauiRaster65TextureBlue[RASTER65_TEXELS];
extern uint16			gauiRaster65Reciprocals[RASTER65_RECIPROCALS];
extern uint16			gauiRaster65StepReciprocals[RASTER65_RECIPROCALS];
extern uint16			gauiRaster65LightRed[RASTER65_LIGHT_ENTRIES];
extern uint16			gauiRaster65LightGreen[RASTER65_LIGHT_ENTRIES];
extern uint16			gauiRaster65LightBlue[RASTER65_LIGHT_ENTRIES];
extern int16			giRaster65BandRowTop;
extern uint16			guiRaster65BandRows;
extern uint16			guiRaster65BandLeft;
extern uint16			guiRaster65BandRight;
extern uint16			guiRaster65BandCount;
extern uint16			guiRaster65BandListOffset;
extern SRaster65Clear	gsRaster65Clear;

void	Raster65GeometryAssembly(void);
void	Raster65BinAssembly(void);
void	Raster65BandAssembly(void);
void	Raster65ClearBandAssembly(void);
}


//The vertex stage: every item by its bone, then every vertex from its items, lit and projected, into gasRaster65Screen.
void	Raster65Geometry(void);

//The rows drawn in divided into bands, as much drawing in each, and the triangles that face the eye, with every corner on the
//screen, into the list of each band they have rows in: gsRaster65Bands and gauiRaster65BandTriangles (Raster65BinAssembly,
//in assembly).
void	Raster65Bin(void);

//What of the band's tables to clear for the band to be drawn, put in gsRaster65Clear; that cleared; then the band's
//triangles set up and filled, in C (Raster65ClearBandAssembly and Raster65BandAssembly, in assembly).
void	Raster65FindClear(void);
void	Raster65ClearBand(void);
void	Raster65Band(void);

//The vertex stage's depth reciprocals for a focal length of uiFocal subpixels, the bin's, and the band's reciprocals and
//light tables.
void	Raster65MakeDepthReciprocals(uint16 uiFocal);
void	Raster65MakeRowReciprocals(void);
void	Raster65MakePixelTables(void);

//The first row (or column) whose centre a position in subpixels reaches.
inline int16 Raster65FirstCentre(int16 iSubpixel) { return (int16)((iSubpixel + 7) >> 4); }


#endif // __RASTER_65_H__
