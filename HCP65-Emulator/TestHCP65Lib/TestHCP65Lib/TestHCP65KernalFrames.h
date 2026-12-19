#ifndef __TEST_HCP65_KERNAL_FRAMES_H__
#define __TEST_HCP65_KERNAL_FRAMES_H__
#include <stdio.h>
#include "BaseLib/ArrayTemplate.h"
#include "BaseLib/ArrayChars.h"
#include "HCP65Lib/HCP65Coprocessor.h"


#define TEST_FRAMES_MAX_CALLS		1024
#define TEST_FRAMES_ADDRESSES		0x1000000
#define TEST_FRAMES_NO_FUNCTION		0xFFFFFFFF

//What a node's function is of (STestFramesNode's uiKind).
#define TEST_FRAMES_ROOT			0
#define TEST_FRAMES_USER			1		//The program's.
#define TEST_FRAMES_CALL			2		//The kernal's, in a call (COP) of the node's parent.
#define TEST_FRAMES_INTERRUPT		3		//The kernal's, in an interrupt.
#define TEST_FRAMES_COPIER			4		//The kernal's copier, which runs in user mode.
#define TEST_FRAMES_OTHER			5		//Another process.


class CHCP65;
class CHCP65CoprocessorBoard;
class CHCP65PS2Mouse;


//A function called as the path to the node says: its name is uiFunction in the profiler's names.  ulliCycles are its
//own; ulliCoprocessors those of them while a coprocessor ran.  Node 0 is the root, and a node's parent is before it.
struct STestFramesNode
{
	uint32	uiKind;
	uint32	uiFunction;
	int32	iParent;
	int32	iFirstChild;
	int32	iNext;
	uint64	ulliCycles;
	uint64	ulliCoprocessors;
	uint64	ulliTotal;				//With the nodes below, worked out by WriteReport.
	uint64	ulliTotalCoprocessors;
};
typedef CArrayTemplate<STestFramesNode>	CArrayTestFramesNodes;


//Every cycle of some frames of a program, the kernal's too (which CTestKernalProfiler leaves out): the machine is run an
//instruction at a time, and each is put where the program was by its calls (a stack kept from JSR, JSL and S), then in
//the kernal's or a driver's function if it was in the kernal, as a call or an interrupt.  A frame is from a call of a
//function of the program to its next.
class CTestKernalFrames
{
protected:
	CHCP65*					mpcHCP65;
	CHCP65CoprocessorBoard*	mpcCoprocessors;
	CArrayChars				maszNames;
	uint32*					mpuiUser;		//Each address's function in the program,
	uint32*					mpuiKernal;		//and in the kernal and its drivers.
	CArrayTestFramesNodes	masNodes;
	int32					maiCallers[TEST_FRAMES_MAX_CALLS];	//The node each call was made from,
	uint16					mauiCallS[TEST_FRAMES_MAX_CALLS];	//and S in the function called.
	size					muiCalls;
	uint32					muiFrames;
	uint64					mulliCycles;
	bool					mabDone[HCP65_COPROCESSOR_MAX];			//A coprocessor's job is over: it only waits for another.
	uint64					maulliWorking[HCP65_COPROCESSOR_MAX];	//The cycles each was at its job,
	uint64					maulliDone[HCP65_COPROCESSOR_MAX];		//and those it ran after it, until it was stopped.
	CHCP65PS2Mouse*			mpcMouse;		//Moved while the frames run (MoveMouse), or NULL:
	uint64					mulliMouseEvery;	//every these cycles,
	int						miMouseAcross;		//this far, and back the next time,
	int						miMouseDown;
	bool					mbMouseAround;		//or round an octagon, miMouseAcross a step (MoveMouseAround).
	uint32					muiMouseMoves;

public:
	void		Init(CHCP65* pcHCP65, CHCP65CoprocessorBoard* pcCoprocessors, const char* szMap, const char* szKernalMap);
	void		Kill(void);

	void		AddDriver(const char* szName, const char* szMap);
	void		MoveMouse(CHCP65PS2Mouse* pcMouse, uint64 ulliEvery, int iAcross, int iDown);
	void		MoveMouseAround(CHCP65PS2Mouse* pcMouse, uint64 ulliEvery, int iStep, uint32 uiFirstMove);
	bool		Run(const char* szFunction, uint8 uiProcess, uint32 uiFrames, uint64 uiMaxCycles);
	bool		WriteReport(const char* szReport, uint32 uiPart);

protected:
	bool		ReadMap(uint32* puiFunctions, const char* szMap, uint32 uiMove);
	void		AddFunction(uint32* puiFunctions, const char* szName, uint32 uiStart, uint32 uiSize);
	uint32		FindFunction(const char* szFunction);
	int32		AddNode(int32 iParent, uint32 uiKind, uint32 uiFunction);
	int32		Child(int32 iParent, uint32 uiKind, uint32 uiFunction);
	int32		UserNode(uint32 uiAddress, uint16 uiS);
	bool		IsCoprocessorRunning(void);
	void		AddCoprocessors(uint64 uiCycles);
	void		AddTotals(void);
	const char*	Name(STestFramesNode* psNode);
	int32		NextChild(int32 iNode, int32 iAfter);
	void		WriteNode(FILE* pFile, int32 iNode, int iDepth, uint64 ulliLeast);
	void		WriteFunctions(FILE* pFile, bool bKernal, uint64 ulliLeast);
	void		WriteCoprocessors(FILE* pFile);
};


void TestKernalMouseAround(uint32 uiMove, int iStep, int* piAcross, int* piDown);


#endif // __TEST_HCP65_KERNAL_FRAMES_H__

