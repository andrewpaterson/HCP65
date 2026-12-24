#ifndef __TEST_HCP65_CHANNEL_H__
#define __TEST_HCP65_CHANNEL_H__


class CSharedMemoryChannel;


bool TestHCP65ConnectChannel(CSharedMemoryChannel* pcServer, CSharedMemoryChannel* pcClient, const char* szName);


#endif // __TEST_HCP65_CHANNEL_H__

