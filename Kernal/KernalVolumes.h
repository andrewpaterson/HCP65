#ifndef __KERNAL_VOLUMES_H__
#define __KERNAL_VOLUMES_H__
#include "BaseLib/FatVolume.h"
#include "BaseLib/FatFile.h"
#include "User/HCP65User.h"
#include "KernalSDCard.h"
#include "KernalProcess.h"


//Every SD card is a volume.  The system card, the one the kernal was booted from, is gcKernalVolume and its root is \.
//Each other card is a directory of the root: \SDn for the card in socket n of the first SD Card Board, \SDb.n for socket
//n of board b (from 1).  Its volume is mounted the first time a path reaches it, and stays mounted until KernalUnmount
//takes it down (so the card can be taken out).  A card's volume and its caches are on the kernal's heap.
#define KERNAL_NUM_CARD_VOLUMES		(KERNAL_SD_MAX_BOARDS * KERNAL_SD_NUM_SOCKETS)
#define KERNAL_CARD_NAME_LENGTH					KERNAL_VOLUME_NAME_LENGTH		//"SDb.n" and its end, as SKernalVolumeInfo has it.
#define KERNAL_CARD(uiBoard, uiSocket)			((uint16)(((uiBoard) << 2) | (uiSocket)))		//A card's number is its board times
#define KERNAL_CARD_BOARD(uiCard)				((uint16)((uiCard) >> 2))						//KERNAL_SD_NUM_SOCKETS (4) and its
#define KERNAL_CARD_SOCKET(uiCard)				((uint16)((uiCard) & 3))						//socket.
#if KERNAL_SD_NUM_SOCKETS != 4
#error KERNAL_CARD, KERNAL_CARD_BOARD and KERNAL_CARD_SOCKET make a card's number as four sockets a board.
#endif


KERNAL_NO_INLINE CFatVolume*	KernalPathVolume(const char** pszPath);
void							KernalFlushVolumes(void);
EFatCode						KernalOpenOn(CFatFile* pcFile, CFatVolume* pcVolume, const char* szPath, uint8 uiAccessFlags);
EFatCode						KernalOpenPath(CFatFile* pcFile, const char* szPath, uint8 uiAccessFlags);
EFatCode						KernalOpenUnused(CFatFile* pcFile, const char* szPath, uint8 uiAccessFlags);
uint16							KernalOpenResult(EFatCode eResult, uint16 uiResult);
void							KernalMountReadyCards(void);
uint16							KernalCardDirectoryEntry(uint16 uiIndex, char* szName);
bool							KernalIsListedCardName(const char* szName);
uint16							KernalUnmountCall(const char* szPath);
uint16							KernalVolumeCall(const char* szPath, uint16 uiIndex, uint32 uiAddress);
uint16							KernalFormatCall(const char* szPath, uint32 uiLabel);

//A seldom entry (HCP65Kernal.vcxproj's SeldomEntries): KernalPathVolume's lookup of a card and its mounting.
extern "C" KERNAL_NO_INLINE CFatVolume*	KernalCardVolume(const char** pszPath);

#endif // __KERNAL_VOLUMES_H__
