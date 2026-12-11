#ifndef __KERNAL_VOLUMES_H__
#define __KERNAL_VOLUMES_H__
#include "BaseLib/FatVolume.h"
#include "BaseLib/FatFile.h"
#include "UserLib/HCP65User.h"
#include "KernalSDCard.h"
#include "KernalProcess.h"


//Every SD card is a volume (Kernal/SeldomCodePlan.txt E).  The system card, the one the kernal was booted from, is
//gcKernalVolume and its root is \.  Each other card is a directory of the root: \SDn for the card in socket n of the
//first SD Card Board, \SDb.n for socket n of board b (from 1).  Its volume is mounted the first time a path reaches it,
//and stays mounted until KernalUnmount takes it down (so the card can be taken out).  A card's volume and its caches
//are on the kernal's heap.
#define KERNAL_NUM_CARD_VOLUMES		(KERNAL_SD_MAX_BOARDS * KERNAL_SD_NUM_SOCKETS)
#define KERNAL_CARD_NAME_LENGTH		6		//"SDb.n" and its end.
#define KERNAL_CARD_BOARD(uiCard)	((uint16)((uiCard) >> 2))		//A card's number is its board times KERNAL_SD_NUM_SOCKETS (4)
#define KERNAL_CARD_SOCKET(uiCard)	((uint16)((uiCard) & 3))		//and its socket.
#if KERNAL_SD_NUM_SOCKETS != 4
#error KERNAL_CARD_BOARD and KERNAL_CARD_SOCKET take a card's number apart as four sockets a board.
#endif


KERNAL_NO_INLINE CFatVolume*	KernalPathVolume(const char** pszPath);
void							KernalFlushVolumes(void);
EFatCode						KernalOpenPath(CFatFile* pcFile, const char* szPath, uint8 uiAccessFlags);
void							KernalMountReadyCards(void);
uint16							KernalCardDirectoryEntry(uint16 uiIndex, char* szName);
bool							KernalIsMountedCardName(const char* szName);
uint16							KernalVolumeCall(const char* szPath, uint16 uiIndex, uint32 uiAddress);
uint16							KernalFormatCall(const char* szPath, uint32 uiLabel);

//Seldom entries (Kernal.h): KernalPathVolume's lookup of a card and its mounting, in main memory, and the unmount call
//(reached only from seldom code, so seldom too).
extern "C" KERNAL_NO_INLINE CFatVolume*	KernalCardVolume(const char** pszPath);
extern "C" KERNAL_NO_INLINE uint16		KernalUnmountCall(const char* szPath);

#endif // __KERNAL_VOLUMES_H__
