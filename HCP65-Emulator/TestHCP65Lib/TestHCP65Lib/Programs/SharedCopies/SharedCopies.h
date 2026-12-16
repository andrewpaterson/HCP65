#ifndef __SHARED_COPIES_H__
#define __SHARED_COPIES_H__

//What shared.exe (SharedCopies.cpp) draws on each processor in turn and the test (TestHCP65KernalSharedCopies.cpp)
//compares: after each stage it puts SHARED_DRAWN + the stage (KernalPutValue) and leaves the picture alone for
//SHARED_LOOK_TICKS, time enough for the test to look at it.
#define SHARED_DRAWN				0x6300
#define SHARED_LOOK_TICKS			2

#define SHARED_PICTURE				0		//An image the size of the picture, from two of the program's banks.
#define SHARED_DIRECT				1		//The same of direct pixels: the Video Board's Flags change round it.
#define SHARED_WINDOW				2		//Part of it, clipped, its left and top at odd places.
#define SHARED_TRANSPARENT			3		//The picture's size with its 0s left out,
#define SHARED_TRANSPARENT_WINDOW	4		//and clipped.
#define SHARED_LOW					5		//Pixels from the stack, a low bank, through the bounce buffer.
#define SHARED_FILLS				6		//The whole picture, then a part of it.
#define SHARED_MEMORY				7		//Copies in the program's memory, which it checks itself, then shows.
#define SHARED_COPROCESSOR			8		//To a coprocessor's memory and back: the same.
#define SHARED_SCALED				9		//An image of two banks drawn larger, through a Graphics Board's offsets,
#define SHARED_MIRRORED				10		//one drawn smaller, its 0s left out, upside down, right to left and clipped,
#define SHARED_WIDE					11		//and one drawn so wide that only the offsets of what is seen are made.
#define SHARED_DIRECT_FILLS			12		//Fills of direct pixels: the Flags change round them.
#define SHARED_NUM_STAGES			13

//Argument SHARED_LOSE: a program on MPU1 takes three of the four coprocessors and receives SHARED_RECEIVED bytes at its
//UART Board's TTL port, which the test sends on seeing SHARED_SEND, while MPU0 copies without stopping.  On seeing
//SHARED_STOP the test stops MPU1 in the middle of its next copy.
#define SHARED_LOSE					3
#define SHARED_SEND					0x6380
#define SHARED_STOP					0x6381
#define SHARED_RECEIVED				4096
#define SHARED_BYTE(i)				((uint8)((i) * 7 + ((i) >> 8)))

#define SHARED_WIDTH				320		//The picture's (KERNAL_SCREEN_320_240).
#define SHARED_HEIGHT				240


#endif // __SHARED_COPIES_H__

