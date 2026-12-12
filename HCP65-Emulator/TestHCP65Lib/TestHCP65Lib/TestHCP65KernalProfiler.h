#ifndef __TEST_HCP65_KERNAL_PROFILER_H__
#define __TEST_HCP65_KERNAL_PROFILER_H__
#include "BaseLib/TextFile.h"
#include "AssemblerLib/AsmDebugInfo.h"
#include "AssemblerLib/AsmProfile.h"
#include "Assembler65Lib/Asm65ProfileRecorder.h"
#include "Assembler65Lib/Asm65ProfiledCore.h"
#include "ThreadLib/SharedMemoryChannel.h"
#include "EmulatorDebugLib/DebugServer.h"
#include "EmulatorDebugLib/DebugClient.h"
#include "HCP65Lib/HCP65DebugTarget.h"


class CHCP65;


//A program profiled in its process over the debug protocol, as the Window, DRGView and Profile kernal tests do: the
//debug server on the machine and a client over shared memory, the program's debug records and map read into a
//recorder, and the counting started when the program's process starts.
class CTestKernalProfiler
{
protected:
	CHCP65DebugTarget		mcTarget;
	CSharedMemoryChannel	mcServerChannel;
	CSharedMemoryChannel	mcClientChannel;
	CDebugServer			mcServer;
	CDebugClient			mcClient;
	CAsmDebugInfo			mcDebug;
	CTextFile				mcMap;
	CAsmProfile				mcProfile;
	CAsm65ProfileRecorder	mcRecorder;
	const char*				mszPath;
	uint32					muiUser;
	bool					mbProfiled;
	uint64					mulliCountedCycles;

public:
	void			Init(CHCP65* pcHCP65, const char* szDebug, const char* szMap, const char* szChannel, const char* szPath);
	void			Kill(void);

	void			Tick(uint32 uiCycles);
	bool			Counts(void);
	void			WriteReport(const char* szProfile, size uiMost, uint64 ulliPart);

	CDebugClient*	GetClient(void);
	CAsmProfile*	GetProfile(void);
	bool			IsProfiled(void);
	uint64			NumCountedCycles(void);
};


#endif // __TEST_HCP65_KERNAL_PROFILER_H__

