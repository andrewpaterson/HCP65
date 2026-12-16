#ifndef __TEST_HCP65_KERNAL_COPIES_H__
#define __TEST_HCP65_KERNAL_COPIES_H__
#include <stdio.h>
#include "BaseLib/PrimitiveTypes.h"


//A copy's bytes: up to 64, 256, 512, 1024, 2048 and 4096 (the kernal's most).
#define TEST_COPIES_SIZES			6

#define TEST_COPIES_USER_VALUE		24		//SKernalStatus's uiUserValue.

//Who asked for it.
#define TEST_COPIES_VIDEO			0
#define TEST_COPIES_COPROCESSOR		1
#define TEST_COPIES_OTHER			2
#define TEST_COPIES_CALLERS			3


class CHCP65;
struct STestKernal;
class CHCP65Machine;
class CHCP65BlitterBoard;


//The kernal's copies counted.
struct STestCopies
{
	uint64	uiCycles;											//From the first operation's start to the last's end.
	uint64	uiBoardBytes;										//What the board copied, the text's own copies included.
	uint64	aauiCopies[TEST_COPIES_CALLERS][TEST_COPIES_SIZES];	//A scaled blit's rows are copies.
	uint64	auiBytes[TEST_COPIES_CALLERS];
	uint64	auiCopyCycles[TEST_COPIES_CALLERS];					//In KernalMainCopy and its like, from entry to return.
};


//Every copy the kernal makes in main memory (Kernal/KernalCopy.asm's three functions), its bytes, its cycles and the
//driver that asked, between two looks: found by MPU0's program counter, so Look is called before each of its instructions
//(CHCP65::Run(1), or CHCP65Machine::Run(1) with Interleave="Instruction").  The kernal isn't changed for it.
class CTestKernalCopies
{
protected:
	CHCP65*				mpcHCP65;
	CHCP65BlitterBoard*	mpcBoard;			//MPU0's Blitter or Graphics Board.
	uint32				muiCopy;			//Where the functions are.
	uint32				muiScaledCopy;
	uint32				muiScaledRows;
	uint32				muiCopyRows;
	bool				mbInCopy;
	uint16				muiCopyS;
	uint64				muiCopyStart;
	uint64				muiCopyBoardBytes;	//The board's when it began.
	uint16				muiCopyCount;
	bool				mbCopyRows;
	int					miCaller;
	uint64				muiStart;			//The count's first cycle,
	uint64				muiStartBytes;		//and the board's bytes then.
	STestCopies			msCopies;

public:
	void	Init(CHCP65* pcHCP65, CHCP65BlitterBoard* pcBoard, STestKernal* psKernal);

	void	Start(void);
	void	Look(void);
	void	Stop(STestCopies* psCopies);

	static void		WriteHeadings(FILE* pFile);
	static void		Write(FILE* pFile, const char* szName, const STestCopies* psCopies, uint32 uiOperations);

protected:
	int		Caller(uint32 uiAddress);
	void	EndCopy(void);
};


uint16	TestKernalCopiesUserValue(CHCP65* pcHCP65);


//copies.exe's stages counted as it runs on each processor (Programs/CopyTimes/CopyTimes.h), for TestKernalRunFull: Attach
//is given the machine as it starts, and Run takes the place of CHCP65Machine::Run.
class CTestKernalCopyTimes
{
protected:
	STestKernal*		mpsKernal;
	FILE*				mpFile;
	CTestKernalCopies	mcCopies;
	CHCP65*				mapcHCP65[2];
	uint16				mauiValues[2];		//The last each processor's program put.
	uint16				muiStages;			//Counted.

public:
	void	Init(STestKernal* psKernal, FILE* pFile);

	void	Attach(CHCP65* pcMPU0, CHCP65* pcMPU1, CHCP65BlitterBoard* pcBoard);
	void	Run(CHCP65Machine* pcMachine, uint64 uiCycles);

	uint16	NumStages(void);
};


#endif // __TEST_HCP65_KERNAL_COPIES_H__

