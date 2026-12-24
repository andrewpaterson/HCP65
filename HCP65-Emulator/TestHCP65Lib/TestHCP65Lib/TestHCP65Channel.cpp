#include <stdio.h>
#ifdef _WIN32
#include <process.h>
#define TestHCP65Process	_getpid
#else
#include <unistd.h>
#define TestHCP65Process	getpid
#endif
#include "ThreadLib/SharedMemoryChannel.h"
#include "TestHCP65Channel.h"


//////////////////////////////////////////////////////////////////////////
//
// A debug server's end of the shared memory channel szName, created, and
// its client's, connected to it, both initialised already.  The PC's
// process ID is added to the name: every process on the PC shares the
// names, and another run of the tests may be using it.
//
//////////////////////////////////////////////////////////////////////////
bool TestHCP65ConnectChannel(CSharedMemoryChannel* pcServer, CSharedMemoryChannel* pcClient, const char* szName)
{
	char	szChannel[SHARED_MEMORY_NAME_SIZE];

	snprintf(szChannel, sizeof(szChannel), "%s.%d", szName, (int)TestHCP65Process());
	return pcServer->Create(szChannel) && pcClient->Connect(szChannel);
}

