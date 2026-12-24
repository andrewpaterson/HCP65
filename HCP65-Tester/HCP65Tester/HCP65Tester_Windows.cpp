#ifdef _WIN32
#include <windows.h>
#include "BaseLib/LeakDetector.h"
#include "BaseLib/Logger.h"
#include "BaseLib/FileUtil.h"
#include "BaseLib/TypeNames.h"
#include "BaseLib/TypeConverter.h"
#include "BaseLib/GlobalMemory.h"
#include "BaseLib/GlobalMemoryAllocator.h"
#include "BaseLib/GlobalDataTypesIO.h"
#include "BaseLib/DebugOutput.h"
#include "StandardLib/Objects.h"
#include "WinGdiLib/WinGDIWindowFactory.h"
#include "TesterApp.h"

#include "WindowsCOM.h"
#include "BoardPins.h"
#include "UART.h"
#include "AddressDecodeBoard.h"
#include "TestBoard.h"


#define USend(u, c) 	if (!(u)->Send(c)) \
{ \
	return false; \
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool SetupCommands(CBoardPins* pcBoard, CUART* pcUART)
{
	CChars		szOutputCommand;
	CChars		szWriteCommand;
	CChars		szPowerCommand;
	CChars		szReadCommand;

	szPowerCommand.Init();
	pcBoard->GeneratePower(&szPowerCommand);
	if (!szPowerCommand.Empty())
	{
		szPowerCommand.Dump();
		USend(pcUART, szPowerCommand.Text());
		EngineOutput("\n");
	}
	szPowerCommand.Kill();

	szReadCommand.Init();
	pcBoard->GenerateRead(&szReadCommand);
	szReadCommand.Dump();
	USend(pcUART, szReadCommand.Text());
	EngineOutput("\n");
	szReadCommand.Kill();

	szOutputCommand.Init();
	pcBoard->GenerateOutput(&szOutputCommand);
	szOutputCommand.Dump();
	USend(pcUART, szOutputCommand.Text());
	EngineOutput("\n");
	USend(pcUART, szOutputCommand.Text());
	szOutputCommand.Kill();

	szWriteCommand.Init();
	pcBoard->GenerateWrite(&szWriteCommand);
	szWriteCommand.Dump();
	USend(pcUART, szWriteCommand.Text());
	EngineOutput("\n");
	szWriteCommand.Kill();

	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool TestBoardLoop(char* szComPort, size uiBoardPins)
{
	bool		bSuccess;
	CBoardPins  cBoard;
	CUART		cUART;

	cUART.Init(szComPort);
	if (!cUART.Open())
	{
		cUART.Kill();
		return false;
	}

	USend(&cUART, "POW");
	USend(&cUART, "PGa1Gb15a1");

	cBoard.Init();
	//SetupAddressDecode(&cBoard);
	SetupTestBoard(&cBoard, uiBoardPins);

	if (!SetupCommands(&cBoard, &cUART))
	{
		cBoard.Kill();
		cUART.Close();
		cUART.Kill();
		return false;
	}

	EngineOutput("\n");

	bSuccess = true;
	while (bSuccess)
	{
		bSuccess = TestTestBoard(&cUART, &cBoard);
	}

	USend(&cUART, "POW");
	cUART.Close();
	cUART.Kill();

	cBoard.Kill();

	return bSuccess;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int PASCAL WinMain(HINSTANCE hInstance,	HINSTANCE hPrevInstance, LPTSTR lpCmdLine, int nCmdShow)
{
	BreakOnAllocation(0);

	gcLogger.Init();
	TypesInit();
	TypeConverterInit();
	MemoryInit();
	DataIOInit();
	ObjectsInit();

	bool bResult;

	bResult = true;
	//bResult = TestBoardLoop("COM3", 64);

	{
		Ptr<CWinGDIWindowFactory>	pNativeFactory;
		Ptr<CTesterApp>				pApp;

		//Rooted while the tester runs.  Its windows hold it too, so it's freed after the last of them.
		pNativeFactory = OTMalloc<CWinGDIWindowFactory>(&gcMemoryAllocator,
			hInstance,
			hPrevInstance,
			nCmdShow,
			"HCP65Tester");
		ORoot()->Add(pNativeFactory);

		//The app (and its window) is held by the root while it runs.
		pApp = OTMallocHeldByRoot<CTesterApp>();
		if (pApp->Setup(&pNativeFactory))
		{
			pApp->Run();
		}
		ORoot()->Remove(pApp);
		pApp = NULL;

		ORoot()->Remove(pNativeFactory);
		pNativeFactory = NULL;
	}


	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
	MemoryKill();
	TypeConverterKill();
	TypesKill();

	gcLogger.Kill();

	LeakDetection();

	if (bResult)
	{
		return 0;
	}
	else
	{
		return 1;
	}
}


#endif // _WIN32

