#include <stddef.h>
#include <string.h>
#include "HCP65User.h"
#include "HCP65CoprocessorBoard.h"
#include "../CoprocTest/CoprocTest.h"


//CoprocessorPlan.txt's first milestone.  TestHCP65KernalCoprocessorMatrix runs this (\coprocmatrix.exe) as its start up
//program with a Coprocessor Board that has four coprocessors fitted and \coproc.cop (CoprocTest) on the card.  It
//multiplies two COPROC_TEST_SIZE square matrices: each coprocessor is given both and a band of C's rows, the four run
//side by side, and the bands read back make C, which is checked against the product worked out here.  It exits 0 if
//all was as it should be, else the number of the check that failed.
#define COPROC_MATRIX_PROGRAM	"\\coproc.cop"
#define COPROC_MATRIX_UNITS		4
#define COPROC_MATRIX_ROWS		(COPROC_TEST_SIZE / COPROC_MATRIX_UNITS)
#define COPROC_MATRIX_TICKS		(KERNAL_DEVICE_TICKS_PER_SECOND * 8)


CCoprocessor	gacCoprocMatrix[COPROC_MATRIX_UNITS];
int32			gaiCoprocMatrixA[COPROC_TEST_SIZE * COPROC_TEST_SIZE];
int32			gaiCoprocMatrixB[COPROC_TEST_SIZE * COPROC_TEST_SIZE];
int32			gaiCoprocMatrixC[COPROC_TEST_SIZE * COPROC_TEST_SIZE];


//////////////////////////////////////////////////////////////////////////
//
// A and B, from a seed as TestHCP65Coprocessor.cpp makes them.
//
//////////////////////////////////////////////////////////////////////////
void CoprocMatrixMake(int32 iSeed)
{
	int		i;

	for (i = 0; i < COPROC_TEST_SIZE * COPROC_TEST_SIZE; i++)
	{
		gaiCoprocMatrixA[i] = iSeed * (i + 1) - 7;
		gaiCoprocMatrixB[i] = (i * 37 + iSeed) % 101 - 50;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Whether C is A x B, worked out on the main processor.
//
//////////////////////////////////////////////////////////////////////////
bool CoprocMatrixCheck(void)
{
	int		iRow;
	int		iColumn;
	int		i;
	int32	iSum;

	for (iRow = 0; iRow < COPROC_TEST_SIZE; iRow++)
	{
		for (iColumn = 0; iColumn < COPROC_TEST_SIZE; iColumn++)
		{
			iSum = 0;
			for (i = 0; i < COPROC_TEST_SIZE; i++)
			{
				iSum += gaiCoprocMatrixA[iRow * COPROC_TEST_SIZE + i] * gaiCoprocMatrixB[i * COPROC_TEST_SIZE + iColumn];
			}
			if (gaiCoprocMatrixC[iRow * COPROC_TEST_SIZE + iColumn] != iSum)
			{
				return false;
			}
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A multiply split across the four: A, B and its band of rows written to
// each, all started, then each finished and its band read into C
// through the pointer the program left (pC, a TCoprocPointer).
//
//////////////////////////////////////////////////////////////////////////
uint16 CoprocMatrixMultiply(void)
{
	TCoprocPointer<int32>	pC;
	uint16	auiRows[2];
	uint32	uiBand;
	uint16	i;

	for (i = 0; i < COPROC_MATRIX_UNITS; i++)
	{
		auiRows[0] = (uint16)(i * COPROC_MATRIX_ROWS);
		auiRows[1] = COPROC_MATRIX_ROWS;
		if ((gacCoprocMatrix[i].WriteJob(offsetof(SCoprocTestJob, aiA), gaiCoprocMatrixA, sizeof(gaiCoprocMatrixA)) != KERNAL_DEVICE_SUCCESS) ||
			(gacCoprocMatrix[i].WriteJob(offsetof(SCoprocTestJob, aiB), gaiCoprocMatrixB, sizeof(gaiCoprocMatrixB)) != KERNAL_DEVICE_SUCCESS) ||
			(gacCoprocMatrix[i].WriteJob(offsetof(SCoprocTestJob, uiFirstRow), auiRows, sizeof(auiRows)) != KERNAL_DEVICE_SUCCESS))
		{
			return 1;
		}
		if (gacCoprocMatrix[i].Start(COPROC_TEST_MULTIPLY) != KERNAL_DEVICE_SUCCESS)
		{
			return 2;
		}
	}
	memset(gaiCoprocMatrixC, 0, sizeof(gaiCoprocMatrixC));
	uiBand = (uint32)COPROC_MATRIX_ROWS * COPROC_TEST_SIZE;
	for (i = 0; i < COPROC_MATRIX_UNITS; i++)
	{
		if (gacCoprocMatrix[i].Finish(COPROC_MATRIX_TICKS) != KERNAL_DEVICE_SUCCESS)
		{
			return 3;
		}
		if (gacCoprocMatrix[i].ReadJob(offsetof(SCoprocTestJob, pC), &pC, sizeof(pC)) != KERNAL_DEVICE_SUCCESS)
		{
			return 4;
		}
		if (gacCoprocMatrix[i].Read(pC.GetAddress(i * uiBand), &gaiCoprocMatrixC[i * uiBand], uiBand * sizeof(int32)) != KERNAL_DEVICE_SUCCESS)
		{
			return 6;
		}
	}
	return CoprocMatrixCheck() ? 0 : 5;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	uint16	i;
	uint16	uiResult;

	for (i = 0; i < COPROC_MATRIX_UNITS; i++)
	{
		gacCoprocMatrix[i].Init();
	}
	if (CCoprocessor::Allocate(gacCoprocMatrix, COPROC_MATRIX_UNITS) != KERNAL_DEVICE_SUCCESS)
	{
		return 10;
	}
	for (i = 0; i < COPROC_MATRIX_UNITS; i++)
	{
		if (gacCoprocMatrix[i].Load(COPROC_MATRIX_PROGRAM, COPROC_TEST_ID, COPROC_TEST_VERSION, sizeof(SCoprocTestJob), COPROC_MATRIX_TICKS) != KERNAL_DEVICE_SUCCESS)
		{
			return 11;
		}
	}

	//Two multiplies: the program stays loaded between them.
	CoprocMatrixMake(3);
	uiResult = CoprocMatrixMultiply();
	if (uiResult)
	{
		return 20 + uiResult;
	}
	CoprocMatrixMake(-11);
	uiResult = CoprocMatrixMultiply();
	if (uiResult)
	{
		return 30 + uiResult;
	}

	for (i = 0; i < COPROC_MATRIX_UNITS; i++)
	{
		gacCoprocMatrix[i].Kill();
	}
	return 0;
}
