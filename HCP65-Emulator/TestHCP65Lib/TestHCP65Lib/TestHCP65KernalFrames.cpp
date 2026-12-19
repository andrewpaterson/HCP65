#include <stdlib.h>
#include <string.h>
#include "HCP65Lib/HCP65.h"
#include "HCP65Lib/HCP65Coprocessor.h"
#include "HCP65Lib/HCP65PS2Mouse.h"
#include "TestLib/Assert.h"
#include "TestHCP65KernalFrames.h"


#define TEST_FRAMES_COP				0x02	//The W65C816's opcodes: the kernal's call,
#define TEST_FRAMES_JSR				0x20	//and the calls of functions.
#define TEST_FRAMES_JSL				0x22
#define TEST_FRAMES_JSR_INDIRECT	0xFC
#define TEST_FRAMES_BLOCK_MOVE		"(a block move on the stack)"
#define TEST_FRAMES_SELDOM			"Seldom sections"	//In a map, the code the kernal loads elsewhere (OS3.SYS).


//////////////////////////////////////////////////////////////////////////
//
// The program's functions are from its linker map szMap, the kernal's
// from szKernalMap.  pcCoprocessors may be NULL.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalFrames::Init(CHCP65* pcHCP65, CHCP65CoprocessorBoard* pcCoprocessors, const char* szMap, const char* szKernalMap)
{
	mpcHCP65 = pcHCP65;
	mpcCoprocessors = pcCoprocessors;
	maszNames.Init();
	masNodes.Init();
	muiCalls = 0;
	muiFrames = 0;
	mulliCycles = 0;
	memset(mabDone, 0, sizeof(mabDone));
	memset(maulliWorking, 0, sizeof(maulliWorking));
	memset(maulliDone, 0, sizeof(maulliDone));
	mpcMouse = NULL;
	mulliMouseEvery = 0;
	miMouseAcross = 0;
	miMouseDown = 0;
	mbMouseAround = false;
	muiMouseMoves = 0;
	mpuiUser = (uint32*)malloc(TEST_FRAMES_ADDRESSES * sizeof(uint32));
	mpuiKernal = (uint32*)malloc(TEST_FRAMES_ADDRESSES * sizeof(uint32));
	memset(mpuiUser, 0xFF, TEST_FRAMES_ADDRESSES * sizeof(uint32));
	memset(mpuiKernal, 0xFF, TEST_FRAMES_ADDRESSES * sizeof(uint32));
	//Bank 0 is the stacks, where memcpy and its like put their mvn or mvp (stringW65C816.asm).
	AddFunction(mpuiUser, TEST_FRAMES_BLOCK_MOVE, 0, 0x10000);
	AddFunction(mpuiKernal, TEST_FRAMES_BLOCK_MOVE, 0, 0x10000);
	AssertTrue(ReadMap(mpuiUser, szMap, 0));
	AssertTrue(ReadMap(mpuiKernal, szKernalMap, 0));
}


//////////////////////////////////////////////////////////////////////////
//
// While Run counts, pcMouse is moved iAcross and iDown every ulliEvery
// cycles, then back the next time, as a hand moving the mouse to and fro
// does (DRGViewerFixes F2).
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalFrames::MoveMouse(CHCP65PS2Mouse* pcMouse, uint64 ulliEvery, int iAcross, int iDown)
{
	mpcMouse = pcMouse;
	mulliMouseEvery = ulliEvery;
	miMouseAcross = iAcross;
	miMouseDown = iDown;
	mbMouseAround = false;
	muiMouseMoves = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// While Run counts, pcMouse is moved a step round an octagon every
// ulliEvery cycles (TestKernalMouseAround), from its uiFirstMove'th step.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalFrames::MoveMouseAround(CHCP65PS2Mouse* pcMouse, uint64 ulliEvery, int iStep, uint32 uiFirstMove)
{
	mpcMouse = pcMouse;
	mulliMouseEvery = ulliEvery;
	miMouseAcross = iStep;
	miMouseDown = iStep;
	mbMouseAround = true;
	muiMouseMoves = uiFirstMove;
}


static int	gaiMouseAroundAcross[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
static int	gaiMouseAroundDown[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };


//////////////////////////////////////////////////////////////////////////
//
// The uiMove'th step of a mouse moved round an octagon, iStep across,
// down or both: only all eight steps bring it back, so a program reading
// the mouse after any fewer sees it moved.  Moved to and fro, two moves
// between reads cancel and the program sees nothing (DRGViewerFixes F4).
//
//////////////////////////////////////////////////////////////////////////
void TestKernalMouseAround(uint32 uiMove, int iStep, int* piAcross, int* piDown)
{
	*piAcross = gaiMouseAroundAcross[uiMove % 8] * iStep;
	*piDown = gaiMouseAroundDown[uiMove % 8] * iStep;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalFrames::Kill(void)
{
	free(mpuiKernal);
	free(mpuiUser);
	masNodes.Kill();
	maszNames.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The functions of the driver the kernal has loaded from the file szName,
// from its map szMap, moved from where the map has its first to where the
// kernal put it.  With no map it is one function.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalFrames::AddDriver(const char* szName, const char* szMap)
{
	SHCP65DebugDriver*	psDriver;
	size				ui;

	for (ui = 0; ui < mpcHCP65->GetDebugPort()->NumDrivers(); ui++)
	{
		psDriver = mpcHCP65->GetDebugPort()->GetDriver(ui);
		if (strstr(psDriver->szName, szName))
		{
			AddFunction(mpuiKernal, szName, psDriver->uiAddress, psDriver->uiSize);
			if (szMap)
			{
				AssertTrue(ReadMap(mpuiKernal, szMap, psDriver->uiAddress));
			}
			return;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The code of a map's "0xADDRESS 0xSIZE text.Label (file)" lines; if
// uiMove isn't 0 the first is moved there and the rest with it.  The
// seldom code, whose addresses there are offsets, is left out.
//
//////////////////////////////////////////////////////////////////////////
bool CTestKernalFrames::ReadMap(uint32* puiFunctions, const char* szMap, uint32 uiMove)
{
	FILE*			pFile;
	char			szLine[1024];
	char			szSection[768];
	unsigned int	uiStart;
	unsigned int	uiSize;
	uint32			uiOffset;
	bool			bAny;

	pFile = fopen(szMap, "r");
	if (!pFile)
	{
		return false;
	}
	bAny = false;
	uiOffset = 0;
	while (fgets(szLine, sizeof(szLine), pFile) && (strncmp(szLine, TEST_FRAMES_SELDOM, strlen(TEST_FRAMES_SELDOM)) != 0))
	{
		if ((sscanf(szLine, " 0x%x 0x%x %767[^\r\n]", &uiStart, &uiSize, szSection) == 3) && (strncmp(szSection, "text", 4) == 0) && (uiSize != 0))
		{
			if (!bAny && (uiMove != 0))
			{
				uiOffset = uiMove - uiStart;
			}
			bAny = true;
			AddFunction(puiFunctions, (szSection[4] == '.') ? &szSection[5] : szSection, uiStart + uiOffset, uiSize);
		}
	}
	fclose(pFile);
	return bAny;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalFrames::AddFunction(uint32* puiFunctions, const char* szName, uint32 uiStart, uint32 uiSize)
{
	uint32	ui;

	for (ui = uiStart; (ui < uiStart + uiSize) && (ui < TEST_FRAMES_ADDRESSES); ui++)
	{
		puiFunctions[ui] = (uint32)maszNames.NumElements();
	}
	maszNames.Add(szName);
}


//////////////////////////////////////////////////////////////////////////
//
// A node of no cycles, the first of iParent's (-1: the root).
//
//////////////////////////////////////////////////////////////////////////
int32 CTestKernalFrames::AddNode(int32 iParent, uint32 uiKind, uint32 uiFunction)
{
	STestFramesNode*	psNode;
	int32				iNode;

	iNode = (int32)masNodes.NumElements();
	psNode = masNodes.Add();
	if (psNode == NULL)
	{
		return -1;
	}
	memset(psNode, 0, sizeof(STestFramesNode));
	psNode->uiKind = uiKind;
	psNode->uiFunction = uiFunction;
	psNode->iParent = iParent;
	psNode->iFirstChild = -1;
	psNode->iNext = -1;
	if (iParent >= 0)
	{
		psNode->iNext = masNodes.Get(iParent)->iFirstChild;
		masNodes.Get(iParent)->iFirstChild = iNode;
	}
	return iNode;
}


//////////////////////////////////////////////////////////////////////////
//
// The node below iParent for a function, made if there is none.  A
// function's call of itself stays in its node.
//
//////////////////////////////////////////////////////////////////////////
int32 CTestKernalFrames::Child(int32 iParent, uint32 uiKind, uint32 uiFunction)
{
	STestFramesNode*	psNode;
	int32				iChild;

	psNode = masNodes.Get(iParent);
	if ((psNode->uiKind == uiKind) && (psNode->uiFunction == uiFunction))
	{
		return iParent;
	}
	for (iChild = psNode->iFirstChild; iChild >= 0; iChild = psNode->iNext)
	{
		psNode = masNodes.Get(iChild);
		if ((psNode->uiKind == uiKind) && (psNode->uiFunction == uiFunction))
		{
			return iChild;
		}
	}
	return AddNode(iParent, uiKind, uiFunction);
}


//////////////////////////////////////////////////////////////////////////
//
// The program's node at uiAddress, the calls that have returned (S is
// above theirs) dropped first.
//
//////////////////////////////////////////////////////////////////////////
int32 CTestKernalFrames::UserNode(uint32 uiAddress, uint16 uiS)
{
	while ((muiCalls > 0) && (uiS > mauiCallS[muiCalls - 1]))
	{
		muiCalls--;
	}
	return Child((muiCalls > 0) ? maiCallers[muiCalls - 1] : 0, TEST_FRAMES_USER, mpuiUser[uiAddress]);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CTestKernalFrames::IsCoprocessorRunning(void)
{
	int	i;

	for (i = 0; mpcCoprocessors && (i < mpcCoprocessors->NumFitted()); i++)
	{
		if (mpcCoprocessors->IsRunning(i))
		{
			return true;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// What each coprocessor was doing for the last uiCycles.  Its job is over
// once it has touched the main processor, whose driver may clear that long
// before it is stopped.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalFrames::AddCoprocessors(uint64 uiCycles)
{
	int	i;

	for (i = 0; mpcCoprocessors && (i < mpcCoprocessors->NumFitted()); i++)
	{
		if (!mpcCoprocessors->IsRunning(i))
		{
			mabDone[i] = false;
			continue;
		}
		mabDone[i] = mabDone[i] || mpcCoprocessors->IsInterruptSet(i);
		if (mabDone[i])
		{
			maulliDone[i] += uiCycles;
		}
		else
		{
			maulliWorking[i] += uiCycles;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Where the program's function whose name in the map is szFunction, then
// the file, starts.  TEST_FRAMES_ADDRESSES if there is none.
//
//////////////////////////////////////////////////////////////////////////
uint32 CTestKernalFrames::FindFunction(const char* szFunction)
{
	const char*	szName;
	size		uiLength;
	uint32		ui;

	uiLength = strlen(szFunction);
	for (ui = 0; ui < TEST_FRAMES_ADDRESSES; ui++)
	{
		if (mpuiUser[ui] != TEST_FRAMES_NO_FUNCTION)
		{
			szName = maszNames.GetText(mpuiUser[ui]);
			if ((strncmp(szName, szFunction, uiLength) == 0) && (szName[uiLength] == ' '))
			{
				return ui;
			}
		}
	}
	return TEST_FRAMES_ADDRESSES;
}


//////////////////////////////////////////////////////////////////////////
//
// uiFrames frames of the program running as uiProcess: a frame starts
// with a call of szFunction (its label in the map, before any space).
// The first call seen isn't counted, so that the calls kept by then go
// down to the loop that makes it.  False if they weren't all run in
// uiMaxCycles.
//
//////////////////////////////////////////////////////////////////////////
bool CTestKernalFrames::Run(const char* szFunction, uint8 uiProcess, uint32 uiFrames, uint64 uiMaxCycles)
{
	CFastW65C816*	pcMPU;
	uint8*			puiOpcode;
	uint64			uiStart;
	uint64			uiBefore;
	uint64			uiCycles;
	uint64			uiNextMove;
	int				iAcross;
	int				iDown;
	uint32			uiFrameStart;
	uint32			uiAddress;
	uint32			uiKernalKind;
	uint32			uiCalls;
	int32			iUser;
	int32			iNode;
	uint8			uiOpcode;
	uint16			uiS;
	bool			bUser;
	bool			bWasUser;
	bool			bCall;
	bool			bRunning;

	uiFrameStart = FindFunction(szFunction);
	AssertTrue(uiFrameStart < TEST_FRAMES_ADDRESSES);

	AddNode(-1, TEST_FRAMES_ROOT, TEST_FRAMES_NO_FUNCTION);
	pcMPU = mpcHCP65->GetMPU();
	uiKernalKind = TEST_FRAMES_INTERRUPT;
	uiCalls = 0;
	iUser = 0;
	uiS = 0;
	uiOpcode = 0;
	bWasUser = false;
	uiStart = mpcHCP65->NumCycles();
	uiNextMove = uiStart + mulliMouseEvery;
	while ((mpcHCP65->NumCycles() - uiStart < uiMaxCycles) && !mpcHCP65->IsStopped())
	{
		bUser = !mpcHCP65->IsKernelMode() && (mpcHCP65->GetProcessID() == uiProcess);
		uiAddress = pcMPU->GetProgramAddress();
		if (bUser && (uiAddress == uiFrameStart) && pcMPU->IsInstructionNext())
		{
			if (uiCalls == uiFrames + 1)
			{
				muiFrames = uiFrames;
				return true;
			}
			uiCalls++;
		}

		//Where it is.  What isn't the program's is below where the program last was, which may be waiting for it.
		bCall = false;
		if (bUser)
		{
			uiS = pcMPU->GetS();
			iUser = UserNode(uiAddress, uiS);
			iNode = iUser;
			puiOpcode = mpcHCP65->MemoryAt(uiAddress, false);
			uiOpcode = puiOpcode ? *puiOpcode : 0xFF;
			bCall = (uiOpcode == TEST_FRAMES_JSR) || (uiOpcode == TEST_FRAMES_JSL) || (uiOpcode == TEST_FRAMES_JSR_INDIRECT);
		}
		else if (mpcHCP65->IsKernelMode())
		{
			if (bWasUser)
			{
				uiKernalKind = (uiOpcode == TEST_FRAMES_COP) ? TEST_FRAMES_CALL : TEST_FRAMES_INTERRUPT;
			}
			iNode = Child(iUser, uiKernalKind, mpuiKernal[uiAddress]);
		}
		else
		{
			iNode = Child(iUser, mpcHCP65->GetDebugPort()->IsCopier(mpcHCP65->GetProcessID()) ? TEST_FRAMES_COPIER : TEST_FRAMES_OTHER, TEST_FRAMES_NO_FUNCTION);
		}
		bWasUser = bUser;

		bRunning = IsCoprocessorRunning();
		uiBefore = mpcHCP65->NumCycles();
		mpcHCP65->Run(1);
		uiCycles = (uiCalls > 1) ? (mpcHCP65->NumCycles() - uiBefore) : 0;
		mulliCycles += uiCycles;
		masNodes.Get(iNode)->ulliCycles += uiCycles;
		if (bRunning)
		{
			masNodes.Get(iNode)->ulliCoprocessors += uiCycles;
		}
		AddCoprocessors(uiCycles);
		if (mpcMouse && (mpcHCP65->NumCycles() >= uiNextMove))
		{
			if (mbMouseAround)
			{
				TestKernalMouseAround(muiMouseMoves, miMouseAcross, &iAcross, &iDown);
				mpcMouse->Move(iAcross, iDown);
			}
			else if ((muiMouseMoves & 1) == 0)
			{
				mpcMouse->Move(miMouseAcross, miMouseDown);
			}
			else
			{
				mpcMouse->Move(-miMouseAcross, -miMouseDown);
			}
			muiMouseMoves++;
			uiNextMove += mulliMouseEvery;
		}

		//A call made, unless an interrupt came in its place.
		bCall = bCall && !mpcHCP65->IsKernelMode() && (pcMPU->GetS() < uiS) && (muiCalls < TEST_FRAMES_MAX_CALLS);
		if (bCall)
		{
			maiCallers[muiCalls] = iUser;
			mauiCallS[muiCalls] = pcMPU->GetS();
			muiCalls++;
		}
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Each node's totals: its own cycles and those of the nodes below.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalFrames::AddTotals(void)
{
	STestFramesNode*	psNode;
	STestFramesNode*	psParent;
	size				ui;

	for (ui = 0; ui < masNodes.NumElements(); ui++)
	{
		psNode = masNodes.Get(ui);
		psNode->ulliTotal = psNode->ulliCycles;
		psNode->ulliTotalCoprocessors = psNode->ulliCoprocessors;
	}
	for (ui = masNodes.NumElements() - 1; ui > 0; ui--)
	{
		psNode = masNodes.Get(ui);
		psParent = masNodes.Get(psNode->iParent);
		psParent->ulliTotal += psNode->ulliTotal;
		psParent->ulliTotalCoprocessors += psNode->ulliTotalCoprocessors;
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
const char* CTestKernalFrames::Name(STestFramesNode* psNode)
{
	switch (psNode->uiKind)
	{
	case TEST_FRAMES_ROOT:
		return "(a frame)";
	case TEST_FRAMES_COPIER:
		return "(the copier)";
	case TEST_FRAMES_OTHER:
		return "(another process)";
	}
	return (psNode->uiFunction == TEST_FRAMES_NO_FUNCTION) ? "(not in a map)" : maszNames.GetText(psNode->uiFunction);
}


//////////////////////////////////////////////////////////////////////////
//
// iNode's child after iAfter (-1: the first), the costliest first and
// equal ones by their number.  -1 if there are no more.
//
//////////////////////////////////////////////////////////////////////////
int32 CTestKernalFrames::NextChild(int32 iNode, int32 iAfter)
{
	STestFramesNode*	psChild;
	STestFramesNode*	psAfter;
	STestFramesNode*	psBest;
	int32				iChild;
	int32				iBest;

	iBest = -1;
	psBest = NULL;
	psAfter = (iAfter >= 0) ? masNodes.Get(iAfter) : NULL;
	for (iChild = masNodes.Get(iNode)->iFirstChild; iChild >= 0; iChild = psChild->iNext)
	{
		psChild = masNodes.Get(iChild);
		if (psAfter && ((psChild->ulliTotal > psAfter->ulliTotal) || ((psChild->ulliTotal == psAfter->ulliTotal) && (iChild <= iAfter))))
		{
			continue;
		}
		if (!psBest || (psChild->ulliTotal > psBest->ulliTotal) || ((psChild->ulliTotal == psBest->ulliTotal) && (iChild < iBest)))
		{
			iBest = iChild;
			psBest = psChild;
		}
	}
	return iBest;
}


//////////////////////////////////////////////////////////////////////////
//
// Thousands of cycles a frame: with what's below, those of them while a
// coprocessor ran, and the function's own.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalFrames::WriteNode(FILE* pFile, int32 iNode, int iDepth, uint64 ulliLeast)
{
	STestFramesNode*	psNode;
	const char*			szKind;
	int32				iChild;

	psNode = masNodes.Get(iNode);
	szKind = "";
	if (psNode->uiKind == TEST_FRAMES_CALL)
	{
		szKind = "kernal: ";
	}
	else if (psNode->uiKind == TEST_FRAMES_INTERRUPT)
	{
		szKind = "interrupt: ";
	}
	fprintf(pFile, "%10.1f %10.1f %10.1f  %*s%s%s\n", psNode->ulliTotal / 1000.0 / muiFrames, psNode->ulliTotalCoprocessors / 1000.0 / muiFrames, psNode->ulliCycles / 1000.0 / muiFrames,
		iDepth * 2, "", szKind, Name(psNode));
	for (iChild = NextChild(iNode, -1); (iChild >= 0) && (masNodes.Get(iChild)->ulliTotal >= ulliLeast); iChild = NextChild(iNode, iChild))
	{
		WriteNode(pFile, iChild, iDepth + 1, ulliLeast);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Each function's own cycles wherever it was called from, the costliest
// first: the program's, or (bKernal) the kernal's and the drivers'.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalFrames::WriteFunctions(FILE* pFile, bool bKernal, uint64 ulliLeast)
{
	STestFramesNode*	psNode;
	uint64*				pulliCycles;
	size				uiFunctions;
	size				uiBest;
	size				ui;
	bool				bKernalNode;

	//The last is for what's in no function.
	uiFunctions = maszNames.NumElements() + 1;
	pulliCycles = (uint64*)calloc(uiFunctions, sizeof(uint64));
	for (ui = 0; ui < masNodes.NumElements(); ui++)
	{
		psNode = masNodes.Get(ui);
		bKernalNode = (psNode->uiKind == TEST_FRAMES_CALL) || (psNode->uiKind == TEST_FRAMES_INTERRUPT);
		if (bKernal ? bKernalNode : (psNode->uiKind == TEST_FRAMES_USER))
		{
			pulliCycles[(psNode->uiFunction == TEST_FRAMES_NO_FUNCTION) ? (uiFunctions - 1) : psNode->uiFunction] += psNode->ulliCycles;
		}
	}
	for (;;)
	{
		uiBest = 0;
		for (ui = 1; ui < uiFunctions; ui++)
		{
			if (pulliCycles[ui] > pulliCycles[uiBest])
			{
				uiBest = ui;
			}
		}
		if ((pulliCycles[uiBest] == 0) || (pulliCycles[uiBest] < ulliLeast))
		{
			break;
		}
		fprintf(pFile, "%10.1f  %s\n", pulliCycles[uiBest] / 1000.0 / muiFrames, (uiBest == uiFunctions - 1) ? "(not in a map)" : maszNames.GetText(uiBest));
		pulliCycles[uiBest] = 0;
	}
	free(pulliCycles);
}


//////////////////////////////////////////////////////////////////////////
//
// Each coprocessor's frame: at its job, waiting for the program to see it
// is over, and stopped, as while its memory is read and written.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalFrames::WriteCoprocessors(FILE* pFile)
{
	float64	fFrames;
	int		i;

	if (!mpcCoprocessors)
	{
		return;
	}
	fFrames = (float64)muiFrames * 1000.0;
	fprintf(pFile, "\nThe coprocessors, thousands of the main processor's cycles a frame: working, done, stopped\n");
	for (i = 0; i < mpcCoprocessors->NumFitted(); i++)
	{
		fprintf(pFile, "%10.1f %10.1f %10.1f  coprocessor %d\n", (float64)maulliWorking[i] / fFrames, (float64)maulliDone[i] / fFrames, (float64)(mulliCycles - maulliWorking[i] - maulliDone[i]) / fFrames, i);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The frames run, averaged, to szReport: the call tree, and each
// function's own cycles, leaving out what is less than one uiPart-th of
// a frame.
//
//////////////////////////////////////////////////////////////////////////
bool CTestKernalFrames::WriteReport(const char* szReport, uint32 uiPart)
{
	FILE*	pFile;

	if ((masNodes.NumElements() == 0) || (muiFrames == 0))
	{
		return false;
	}
	pFile = fopen(szReport, "w");
	if (!pFile)
	{
		return false;
	}
	AddTotals();
	fprintf(pFile, "%u frames, %llu cycles\n", (unsigned int)muiFrames, (unsigned long long)mulliCycles);
	if (mpcMouse)
	{
		fprintf(pFile, "The mouse moved %d across and %d down, and back, every %llu cycles: %u moves\n", miMouseAcross, miMouseDown, (unsigned long long)mulliMouseEvery, (unsigned int)muiMouseMoves);
	}
	fprintf(pFile, "\nThousands of cycles a frame: in all, while a coprocessor ran, the function's own\n");
	WriteNode(pFile, 0, 0, mulliCycles / uiPart);
	fprintf(pFile, "\nThe program's functions' own\n");
	WriteFunctions(pFile, false, mulliCycles / uiPart);
	fprintf(pFile, "\nThe kernal's and the drivers' functions' own\n");
	WriteFunctions(pFile, true, mulliCycles / uiPart);
	WriteCoprocessors(pFile);
	fclose(pFile);
	return true;
}

