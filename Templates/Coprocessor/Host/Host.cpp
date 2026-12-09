#include <stddef.h>
#include "UserLib/HCP65User.h"
#include "../SquaresJob.h"


#define SQUARES_TICKS	(KERNAL_DEVICE_TICKS_PER_SECOND * 4)


//////////////////////////////////////////////////////////////////////////
//
// Loads squares.cop into the first Coprocessor Board's first
// coprocessor, gives it one job and checks what it did.  Returns 0 if
// every value was squared, otherwise the step that went wrong.
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	CCoprocessor	cCoprocessor;
	int32			aiValues[SQUARES_COUNT];
	uint16			uiCount;
	uint16			i;
	int				iResult;

	uiCount = SQUARES_COUNT;
	for (i = 0; i < uiCount; i++)
	{
		aiValues[i] = (int32)i - 20;
	}

	cCoprocessor.Init();
	iResult = 0;
	if (cCoprocessor.Open(0, 0) != KERNAL_DEVICE_SUCCESS)
	{
		iResult = 1;
	}
	else if (cCoprocessor.Load("\\squares.cop", SQUARES_ID, SQUARES_VERSION, sizeof(SSquaresJob), SQUARES_TICKS) != KERNAL_DEVICE_SUCCESS)
	{
		iResult = 2;
	}
	else
	{
		cCoprocessor.WriteJob(offsetof(SSquaresJob, uiCount), &uiCount, sizeof(uiCount));
		cCoprocessor.WriteJob(offsetof(SSquaresJob, aiValues), aiValues, sizeof(aiValues));
		if ((cCoprocessor.Start(SQUARES_RUN) != KERNAL_DEVICE_SUCCESS) || (cCoprocessor.Finish(SQUARES_TICKS) != KERNAL_DEVICE_SUCCESS))
		{
			iResult = 3;
		}
		else
		{
			cCoprocessor.ReadJob(offsetof(SSquaresJob, aiValues), aiValues, sizeof(aiValues));
			for (i = 0; (i < uiCount) && (iResult == 0); i++)
			{
				if (aiValues[i] != ((int32)i - 20) * ((int32)i - 20))
				{
					iResult = 4;
				}
			}
		}
	}
	cCoprocessor.Close();
	cCoprocessor.Kill();
	return iResult;
}

