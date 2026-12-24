#ifndef __KERNAL_FILES_H__
#define __KERNAL_FILES_H__
#include "BaseLib/PrimitiveTypes.h"
#include "BaseLib/FatVolume.h"
#include "KernalProcess.h"


//The file calls (COP 16: HCP65User.h's SKernalFileCall): the SD card's files by handle, KERNAL_MAX_OPEN_FILES of them
//open at once among all the processes.  Each open file is a CFatFile with its cluster's buffer after it
//(CFatFile::SetCache), in the kernal's main memory heap (KernalMainMalloc), not its 64KB heap in MPU RAM: a 32GB card's
//clusters are 16KB (the user, 2026-12-03).  A handle is its slot plus one, and only the process that opened it can use
//it; the kernal closes a process's files when it ends (KernalRunExecutable).  Deleting a file, making a directory and
//listing one are system calls (KernalSystemCalls.h).
uint16	KernalCallFile(uint32 uiAddress);
//A seldom entry (Kernal.h): the path calls after open (rename, removing a directory, touch and find), in main memory.
extern "C" KERNAL_NO_INLINE uint16	KernalSeldomFileCall(SKernalFileCall* psCall);
void	KernalCloseFiles(uint16 uiCaller);
bool	KernalVolumeHasOpenFiles(CFatVolume* pcVolume);
//A file is open any number of times for reading or once for writing: whether a use of it must wait for a program to
//close it (KERNAL_RESULT_IN_USE).  KernalOpenPath asks for the files it opens.
bool	KernalFileInUse(CFatVolume* pcVolume, const SFatDirectoryEntry* psEntry, bool bChange);
bool	KernalPathInUse(CFatVolume* pcVolume, const char* szPath);


#endif // __KERNAL_FILES_H__

