#include "TestBoard.h"
#include "BaseLib/DebugOutput.h"
#include "BaseLib/LogString.h"
#include "UART.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void SetupTestBoard(CBoardPins* pcBoard, size uiNumPins)
{
	size	i;
	CChars	sz;

	sz.Init("Test Board ");
	sz.Append(uiNumPins);
	pcBoard->SetName(sz.Text());
	sz.Kill();

	pcBoard->SetVersion("V1");

	for (i = 1; i <= uiNumPins; i++)
	{
		pcBoard->AddSignal(i, SizeToString(i), PD_Input, PS_Normal);  //Remember PD_Input is from the board under tests point of view not the testers point of view.
	}
	for (i = 1; i <= uiNumPins; i++)
	{
		pcBoard->GroupBus("Board", SizeToString(i), (int)i - 1);
	}


	pcBoard->Done();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void GenerateBoardTestWrite(CBoardPins* pcBoard, size uiStep, size uiOffset)
{
	size	uiNumPins;
	size	i;
	size	bState;
	size	uiSwap;

	uiNumPins = pcBoard->NumPins();

	bState = false;
	uiSwap = uiStep - uiOffset;
	for (i = 0; i < uiNumPins; i++)
	{
		if (i == uiSwap)
		{
			bState = !bState;
			uiSwap += uiStep;
		}

		pcBoard->Set(i + 1, bState);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Whether every pin was read as it was written.  Those that weren't are
// printed.  Pin by pin, not by GetBus: the board can have 64 pins and a
// bus's value has 32 bits.
//
//////////////////////////////////////////////////////////////////////////
bool CheckTestBoard(CBoardPins* pcBoard)
{
	CChars	sz;
	size	i;
	bool	bSame;

	bSame = true;
	sz.Init("Test board pins read back wrongly:");
	for (i = 1; i <= pcBoard->NumPins(); i++)
	{
		if (pcBoard->Get(i) != pcBoard->GetWrite(i))
		{
			bSame = false;
			sz.Append(" ");
			sz.Append(i);
			sz.Append(pcBoard->GetWrite(i) ? " (wrote 1)" : " (wrote 0)");
		}
	}
	if (!bSame)
	{
		sz.AppendNewLine();
		EngineOutput(sz.Text());
	}
	sz.Kill();
	return bSame;
}


//////////////////////////////////////////////////////////////////////////
//
// The board's pins read, and compared with what was written.
//
//////////////////////////////////////////////////////////////////////////
static bool ReadTestBoard(CUART* pcUART, CBoardPins* pcBoard)
{
	CChars	szResult;
	bool	bResult;

	szResult.Init();
	bResult = pcUART->Send("RR", &szResult);
	if (bResult)
	{
		pcBoard->UpdateRead(&szResult);
		bResult = CheckTestBoard(pcBoard);
	}
	szResult.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// One pattern written to the board and read back twice: false if it can't
// be sent, or either read isn't what was written.
//
//////////////////////////////////////////////////////////////////////////
bool TestTestBoard(CUART* pcUART, CBoardPins* pcBoard, size uiStep, size uiOffset)
{
	CChars	szResult;
	CChars	szWriteCommand;
	bool	bResult;

	GenerateBoardTestWrite(pcBoard, uiStep, uiOffset);

	szWriteCommand.Init();
	pcBoard->GenerateWrite(&szWriteCommand);
	szResult.Init();
	bResult = pcUART->Send(szWriteCommand.Text(), &szResult);
	szResult.Kill();
	szWriteCommand.Kill();
	return bResult && ReadTestBoard(pcUART, pcBoard) && ReadTestBoard(pcUART, pcBoard);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool TestTestBoard(CUART* pcUART, CBoardPins* pcBoard, size uiStep)
{
	int		i;
	bool	bResult;

	for (i = 0; i <= (int)uiStep; i++)
	{
		bResult = TestTestBoard(pcUART, pcBoard, uiStep, i);
		if (!bResult)
		{
			return false;
		}
	}

	for (i = (int)uiStep - 1; i > 0; i--)
	{
		bResult = TestTestBoard(pcUART, pcBoard, uiStep, i);
		if (!bResult)
		{
			return false;
		}
	}

	return true;
}

//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool TestTestBoard(CUART* pcUART, CBoardPins* pcBoard)
{
	//TestTestBoard(pcUART, pcBoard, 1);
	//TestTestBoard(pcUART, pcBoard, 2);
	//TestTestBoard(pcUART, pcBoard, 4);
	return TestTestBoard(pcUART, pcBoard, 8);
}

