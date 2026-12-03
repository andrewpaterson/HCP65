#ifndef __KERNAL_FILES_H__
#define __KERNAL_FILES_H__
#include "BaseLib/PrimitiveTypes.h"


//The file calls (COP 16: HCP65User.h's SKernalFileCall): the SD card's files by handle, KERNAL_MAX_OPEN_FILES of them
//open at once among all the processes (HCP65-IDE's TestBaseLibOnHCP65Plan.txt T4).  Each open file is a CFatFile with
//its cluster's buffer after it (CFatFile::SetCache), in the kernal's main memory heap (KernalMainMalloc), not its
//64KB heap in MPU RAM: a 32GB card's clusters are 16KB (the user, 2026-12-03).  A handle is its slot plus one, and
//only the process that opened it can use it; the kernal closes a process's files when it ends (KernalRunExecutable).
//Deleting a file, making a directory and listing one are system calls (KernalSystemCalls.h).
uint16	KernalCallFile(uint32 uiAddress);
void	KernalCloseFiles(uint8 uiProcess);


#endif // __KERNAL_FILES_H__

