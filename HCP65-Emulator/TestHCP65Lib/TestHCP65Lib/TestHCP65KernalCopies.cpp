#include <stdlib.h>
#include <string.h>
#include "BaseLib/FatImageFile.h"
#include "HCP65Lib/HCP65.h"
#include "HCP65Lib/HCP65Machine.h"
#include "HCP65Lib/HCP65Blitter.h"
#include "TestLib/Assert.h"
#include "HCP65ExeBuilder.h"
#include "TestHCP65Kernal.h"
#include "TestHCP65KernalCopies.h"
#include "Programs/CopyTimes/CopyTimes.h"


#define TEST_COPIES_CARD_IMAGE		TestKernalOutput("CopiesCard.img")
#define TEST_COPIES_PROGRAM			"Programs" _FS_ "CopyTimes" _FS_ "CopyTimes.vcxproj"
#define TEST_COPIES_PATH			"\\copies.exe"
#define TEST_COPIES_STARTUP			TEST_COPIES_PATH "\r\nconsole uart\r\n"
#define TEST_COPIES_MACHINE			TEST_HCP65_MACHINES _FS_ "Copies.xml"
#define TEST_COPIES_THREE_MACHINE	TEST_HCP65_MACHINES _FS_ "CopiesThree.xml"
#define TEST_COPIES_RUNS			12000			//Of TEST_UART_RUN_CYCLES: two minutes.

#define TEST_COPIES_SCALED_COUNT	42				//SKernalScaledRows's uiCount,
#define TEST_COPIES_ROWS_COUNT		14				//and SKernalCopyRows's.


static const uint16	gauiTestCopiesSizes[TEST_COPIES_SIZES] = { 64, 256, 512, 1024, 2048, 4096 };

static const char*	gaszTestCopiesStages[COPY_TIMES_NUM_STAGES] =
{
	"a call, no copy",
	"memory, 512 bytes",
	"memory, 4096 bytes",
	"memory, 61440 bytes",
	"picture, 320 by 240",
	"picture, direct",
	"window, 160 by 100",
	"sprite, 32 by 32",
	"fill, 320 by 240",
	"fill, 160 by 100",
	"scaled to 320 by 240",
	"mirrored, 160 by 100",
	"coprocessor, 4096 in",
	"coprocessor, 25600 out",
};


//////////////////////////////////////////////////////////////////////////
//
// The last value a program on pcHCP65 put (KernalPutValue), read alone as
// it is looked for after every instruction.
//
//////////////////////////////////////////////////////////////////////////
uint16 TestKernalCopiesUserValue(CHCP65* pcHCP65)
{
	uint8*	puiValue;

	puiValue = &pcHCP65->GetMPURAM()[TEST_KERNAL_STATUS_ADDRESS + TEST_COPIES_USER_VALUE];
	return (uint16)(puiValue[0] | (puiValue[1] << 8));
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalCopies::Init(CHCP65* pcHCP65, CHCP65BlitterBoard* pcBoard, STestKernal* psKernal)
{
	mpcHCP65 = pcHCP65;
	mpcBoard = pcBoard;
	muiCopy = psKernal->uiMainCopy;
	muiScaledCopy = psKernal->uiMainScaledCopy;
	muiScaledRows = psKernal->uiMainScaledRows;
	muiCopyRows = psKernal->uiMainCopyRows;
	Start();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalCopies::Start(void)
{
	memset(&msCopies, 0, sizeof(STestCopies));
	mbInCopy = false;
	muiStart = mpcHCP65->NumCycles();
	muiStartBytes = mpcBoard ? mpcBoard->NumBytesCopied() : 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalCopies::Stop(STestCopies* psCopies)
{
	msCopies.uiCycles = mpcHCP65->NumCycles() - muiStart;
	msCopies.uiBoardBytes = mpcBoard ? (mpcBoard->NumBytesCopied() - muiStartBytes) : 0;
	memcpy(psCopies, &msCopies, sizeof(STestCopies));
}


//////////////////////////////////////////////////////////////////////////
//
// The driver whose code uiAddress is in.
//
//////////////////////////////////////////////////////////////////////////
int CTestKernalCopies::Caller(uint32 uiAddress)
{
	SHCP65DebugDriver*	psDriver;
	size				ui;

	for (ui = 0; ui < mpcHCP65->GetDebugPort()->NumDrivers(); ui++)
	{
		psDriver = mpcHCP65->GetDebugPort()->GetDriver(ui);
		if ((uiAddress >= psDriver->uiAddress) && (uiAddress < psDriver->uiAddress + psDriver->uiSize))
		{
			if (strstr(psDriver->szName, "VIDEO.DRV"))
			{
				return TEST_COPIES_VIDEO;
			}
			return strstr(psDriver->szName, "COPROC.DRV") ? TEST_COPIES_COPROCESSOR : TEST_COPIES_OTHER;
		}
	}
	return TEST_COPIES_OTHER;
}


//////////////////////////////////////////////////////////////////////////
//
// Before an instruction of MPU0's: whether it is a copy's first, or the
// one after its last.  A copy's count is in Y, a scaled copy's above its
// return address and source, and rows' in their block.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalCopies::Look(void)
{
	CFastW65C816*	pcMPU;
	uint8*			puiStack;
	uint8*			puiBlock;
	uint32			uiAddress;

	pcMPU = mpcHCP65->GetMPU();
	if (mbInCopy)
	{
		if (mpcHCP65->IsKernelMode() && (pcMPU->GetS() > muiCopyS) && pcMPU->IsInstructionNext())
		{
			EndCopy();
		}
		return;
	}
	uiAddress = pcMPU->GetProgramAddress();
	if (((uiAddress != muiCopy) && (uiAddress != muiScaledCopy) && (uiAddress != muiScaledRows) && (uiAddress != muiCopyRows)) || !mpcHCP65->IsKernelMode() || !pcMPU->IsInstructionNext())
	{
		return;
	}

	mbInCopy = true;
	mbCopyRows = (uiAddress == muiScaledRows) || (uiAddress == muiCopyRows);
	muiCopyS = pcMPU->GetS();
	muiCopyStart = mpcHCP65->NumCycles();
	muiCopyBoardBytes = mpcBoard ? mpcBoard->NumBytesCopied() : 0;
	puiStack = &mpcHCP65->GetMPURAM()[muiCopyS + 1];
	miCaller = Caller((uint32)puiStack[0] | ((uint32)puiStack[1] << 8) | ((uint32)puiStack[2] << 16));
	if (uiAddress == muiCopy)
	{
		muiCopyCount = pcMPU->GetY();
	}
	else if (uiAddress == muiScaledCopy)
	{
		muiCopyCount = (uint16)(puiStack[7] | (puiStack[8] << 8));
	}
	else
	{
		puiBlock = mpcHCP65->MemoryAt((((uint32)pcMPU->GetX() << 16) | pcMPU->GetC()) + ((uiAddress == muiScaledRows) ? TEST_COPIES_SCALED_COUNT : TEST_COPIES_ROWS_COUNT), true);
		muiCopyCount = puiBlock ? (uint16)(puiBlock[0] | (puiBlock[1] << 8)) : 0;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Rows are as many copies as the board's bytes make.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalCopies::EndCopy(void)
{
	uint64	uiBytes;
	uint64	uiCopies;
	int		iSize;

	mbInCopy = false;
	uiBytes = muiCopyCount;
	uiCopies = 1;
	if (mbCopyRows)
	{
		uiBytes = mpcBoard ? (mpcBoard->NumBytesCopied() - muiCopyBoardBytes) : 0;
		uiCopies = (muiCopyCount != 0) ? (uiBytes / muiCopyCount) : 0;
	}
	for (iSize = 0; (iSize < TEST_COPIES_SIZES - 1) && (muiCopyCount > gauiTestCopiesSizes[iSize]); iSize++)
	{
	}
	msCopies.aauiCopies[miCaller][iSize] += uiCopies;
	msCopies.auiBytes[miCaller] += uiBytes;
	msCopies.auiCopyCycles[miCaller] += mpcHCP65->NumCycles() - muiCopyStart;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalCopies::WriteHeadings(FILE* pFile)
{
	int	iSize;

	fprintf(pFile, "%-30s %9s %8s %8s %9s %5s |", "one operation", "cycles", "bytes", "board", "in copies", "part");
	for (iSize = 0; iSize < TEST_COPIES_SIZES; iSize++)
	{
		fprintf(pFile, " to%5d", gauiTestCopiesSizes[iSize]);
	}
	fprintf(pFile, "\n");
}


//////////////////////////////////////////////////////////////////////////
//
// A line for each caller that copied (one with no copies if none did):
// an operation's share of uiOperations.  "part" is the copies' of all the
// cycles, and the last columns how many copies there are of each size.
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalCopies::Write(FILE* pFile, const char* szName, const STestCopies* psCopies, uint32 uiOperations)
{
	static const char*	aszCallers[TEST_COPIES_CALLERS] = { "", " (coprocessor)", " (shared)" };
	char				szLine[64];
	double				dOperations;
	int					iCaller;
	int					iSize;
	bool				bAny;

	dOperations = (double)uiOperations;
	bAny = false;
	for (iCaller = 0; iCaller < TEST_COPIES_CALLERS; iCaller++)
	{
		if ((psCopies->auiCopyCycles[iCaller] == 0) && (bAny || (iCaller != TEST_COPIES_CALLERS - 1)))
		{
			continue;
		}
		snprintf(szLine, sizeof(szLine), "%s%s", szName, (psCopies->auiCopyCycles[iCaller] != 0) ? aszCallers[iCaller] : "");
		fprintf(pFile, "%-30s %9.0f %8.0f %8.0f %9.0f %4.0f%% |", szLine, psCopies->uiCycles / dOperations, psCopies->auiBytes[iCaller] / dOperations,
				psCopies->uiBoardBytes / dOperations, psCopies->auiCopyCycles[iCaller] / dOperations, 100.0 * psCopies->auiCopyCycles[iCaller] / psCopies->uiCycles);
		for (iSize = 0; iSize < TEST_COPIES_SIZES; iSize++)
		{
			fprintf(pFile, " %7.1f", psCopies->aauiCopies[iCaller][iSize] / dOperations);
		}
		fprintf(pFile, "\n");
		bAny = true;
	}
	fflush(pFile);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalCopyTimes::Init(STestKernal* psKernal, FILE* pFile)
{
	mpsKernal = psKernal;
	mpFile = pFile;
	muiStages = 0;
	memset(mauiValues, 0, sizeof(mauiValues));
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalCopyTimes::Attach(CHCP65Mainboard* pcMainboard, CHCP65* pacHCP65)
{
	mapcHCP65[0] = &pacHCP65[0];
	mapcHCP65[1] = &pacHCP65[1];
	mcCopies.Init(&pacHCP65[0], (CHCP65BlitterBoard*)pcMainboard->GetBoard(TEST_HCP65_GRAPHICS_SOCKET, 0), mpsKernal);
	CTestKernalCopies::WriteHeadings(mpFile);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTestKernalCopyTimes::Run(CHCP65Machine* pcMachine, uint64 uiCycles)
{
	STestCopies	sCopies;
	char		szName[64];
	uint64		uiEnd;
	uint16		uiValue;
	int			i;

	uiEnd = pcMachine->NumCycles() + uiCycles;
	while ((pcMachine->NumCycles() < uiEnd) && !mapcHCP65[0]->IsStopped())
	{
		mcCopies.Look();
		pcMachine->Run(1);
		for (i = 0; i < 2; i++)
		{
			uiValue = TestKernalCopiesUserValue(mapcHCP65[i]);
			if (uiValue == mauiValues[i])
			{
				continue;
			}
			mauiValues[i] = uiValue;
			if ((uiValue >= COPY_TIMES_BEGIN) && (uiValue < COPY_TIMES_BEGIN + COPY_TIMES_NUM_STAGES))
			{
				mcCopies.Start();
			}
			else if ((uiValue >= COPY_TIMES_END) && (uiValue < COPY_TIMES_END + COPY_TIMES_NUM_STAGES))
			{
				mcCopies.Stop(&sCopies);
				snprintf(szName, sizeof(szName), "MPU%d %s", i, gaszTestCopiesStages[uiValue - COPY_TIMES_END]);
				CTestKernalCopies::Write(mpFile, szName, &sCopies, COPY_TIMES_OPS);
				//Every copy was seen, and was the board's.
				AssertTrue(sCopies.uiBoardBytes == sCopies.auiBytes[TEST_COPIES_VIDEO] + sCopies.auiBytes[TEST_COPIES_COPROCESSOR] + sCopies.auiBytes[TEST_COPIES_OTHER]);
				muiStages++;
			}
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint16 CTestKernalCopyTimes::NumStages(void)
{
	return muiStages;
}


//////////////////////////////////////////////////////////////////////////
//
// What the Video and Coprocessor Boards' drivers copy in main memory
// (Kernal/BlitterSharingPlan.txt A1), with the program that asks on MPU0
// and on MPU1: copies.exe's stages, a line each (CTestKernalCopies::Write)
// to the file TEST_HCP65_COPIES names.  It is a measurement, so without
// that it isn't run.  With TEST_HCP65_COPIES_THREE every processor has a
// board, and the copies counted are MPU0's own.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalCopies(STestKernal* psKernal)
{
	CTestKernalCopyTimes	cTimes;
	FILE*					pFile;
	FILE*					pfConsole;

	if (!getenv("TEST_HCP65_COPIES"))
	{
		return;
	}
	if (!TestKernalPutCoprocessorFiles(TEST_COPIES_CARD_IMAGE, TEST_COPIES_PATH, TEST_COPIES_PROGRAM, NULL, NULL, NULL, TEST_HCP65_UART_DRIVER, TEST_HCP65_UART_DRIVER_PATH) ||
		!TestKernalPutDriver(TEST_COPIES_CARD_IMAGE, TEST_HCP65_VIDEO_DRIVER_PATH, TEST_HCP65_VIDEO_DRIVER) ||
		!TestKernalPutDriver(TEST_COPIES_CARD_IMAGE, TEST_HCP65_GRAPHICS_DRIVER_PATH, TEST_HCP65_GRAPHICS_DRIVER) ||
		!TestKernalPutDriver(TEST_COPIES_CARD_IMAGE, TEST_HCP65_BLITTER_DRIVER_PATH, TEST_HCP65_BLITTER_DRIVER) ||
		!FatPutFileOnImage(TEST_COPIES_CARD_IMAGE, TEST_HCP65_STARTUP_PATH, (uint8*)TEST_COPIES_STARTUP, strlen(TEST_COPIES_STARTUP)))
	{
		AssertTrue(false);
		return;
	}
	pFile = fopen(getenv("TEST_HCP65_COPIES"), "w");
	pfConsole = tmpfile();
	AssertNotNull(pFile);
	AssertNotNull(pfConsole);
	if (pFile && pfConsole)
	{
		cTimes.Init(psKernal, pFile);
		AssertInt(0, TestKernalRunFull(psKernal, getenv("TEST_HCP65_COPIES_THREE") ? TEST_COPIES_THREE_MACHINE : TEST_COPIES_MACHINE, pfConsole, TEST_COPIES_RUNS, &cTimes));
		AssertInt(2 * COPY_TIMES_NUM_STAGES, cTimes.NumStages());
	}
	if (pfConsole)
	{
		fclose(pfConsole);
	}
	if (pFile)
	{
		fclose(pFile);
	}
}

