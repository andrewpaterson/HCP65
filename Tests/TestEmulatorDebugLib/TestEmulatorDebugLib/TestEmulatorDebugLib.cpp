#include "BaseLib/TypeConverter.h"
#include "BaseLib/Socket.h"
#include "TestLib/Assert.h"
#include "TestLib/AssertStatistics.h"


void TestDebugServer(void);
void TestDebugLaunch(void);
void TestW65C816DebugDecoder(void);


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int __cdecl main(void)
{
	int iResult;

	InitTotalStatistics();
	TypeConverterInit();
	SocketsInit();

	TestDebugServer();
	TestDebugLaunch();
	TestW65C816DebugDecoder();

	SocketsKill();
	TypeConverterKill();
	iResult = TestTotalStatistics();
	return iResult;
}
