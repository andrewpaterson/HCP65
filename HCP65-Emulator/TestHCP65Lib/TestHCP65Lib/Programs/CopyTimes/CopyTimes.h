#ifndef __COPY_TIMES_H__
#define __COPY_TIMES_H__

//What copies.exe (CopyTimes.cpp) does COPY_TIMES_OPS times each, and the test (TestHCP65KernalCopies.cpp) counts: it puts
//COPY_TIMES_BEGIN + the stage (KernalPutValue) before the first and COPY_TIMES_END + the stage after the last.
#define COPY_TIMES_BEGIN			0x6100
#define COPY_TIMES_END				0x6200
#define COPY_TIMES_OPS				16

#define COPY_TIMES_CALL				0		//A screen call that copies nothing.
#define COPY_TIMES_COPY_SHORT		1		//KernalScreenCopyMemory, COPY_TIMES_SHORT bytes,
#define COPY_TIMES_COPY_PIECE		2		//COPY_TIMES_PIECE,
#define COPY_TIMES_COPY_LONG		3		//and COPY_TIMES_LONG.
#define COPY_TIMES_PICTURE			4		//An image the size of the picture.
#define COPY_TIMES_DIRECT			5		//The same of direct pixels: two planes.
#define COPY_TIMES_WINDOW			6		//COPY_TIMES_WINDOW_WIDTH by _HEIGHT of it, clipped, as a window is drawn.
#define COPY_TIMES_SPRITE			7		//A transparent image, COPY_TIMES_SPRITE_SIZE square.
#define COPY_TIMES_FILL_PICTURE		8
#define COPY_TIMES_FILL_WINDOW		9
#define COPY_TIMES_SCALED			10		//A quarter of the picture drawn at all of it.
#define COPY_TIMES_MIRRORED			11		//A window's size, right to left.
#define COPY_TIMES_WRITE			12		//CCoprocessor::Write, COPY_TIMES_PIECE bytes.
#define COPY_TIMES_READ				13		//CCoprocessor::Read, COPY_TIMES_BAND.
#define COPY_TIMES_NUM_STAGES		14

#define COPY_TIMES_SHORT			512
#define COPY_TIMES_PIECE			4096
#define COPY_TIMES_LONG				61440
#define COPY_TIMES_BAND				25600	//A third of the picture.
#define COPY_TIMES_WIDTH			320		//The picture's (KERNAL_SCREEN_320_240).
#define COPY_TIMES_HEIGHT			240
#define COPY_TIMES_WINDOW_WIDTH		160
#define COPY_TIMES_WINDOW_HEIGHT	100
#define COPY_TIMES_SPRITE_SIZE		32


#endif // __COPY_TIMES_H__

