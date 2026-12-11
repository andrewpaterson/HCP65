#include <stdlib.h>
#include <string.h>
#include "Kernal.h"
#include "KernalDevices.h"
#include "KernalDriver.h"
#include "KernalFiles.h"
#include "KernalProcess.h"
#include "KernalStartUp.h"
#include "KernalVolumes.h"
#include "BaseLib/FatFormat.h"


static CFatVolume*	gapcKernalCards[KERNAL_NUM_CARD_VOLUMES];		//Each card's volume while it is mounted, else NULL.
static uint16		guiKernalCardsTried;		//Bit n set: card n came up but had no volume, so a listing of the root
												//doesn't try it again; a path naming it does (it may have been changed).
static uint16		guiKernalVolumesCounted;	//Bit n set: card n's free clusters counted since it was mounted (the
												//volume keeps the count since); bit KERNAL_NUM_CARD_VOLUMES the system card's.


//////////////////////////////////////////////////////////////////////////
//
// The volume the kernal path *pszPath is on, with *pszPath moved on to
// its path on that volume: a path starting \SDn or \SDb.n is on that
// card (KernalCardVolume), every other on the system card.  NULL if it
// names a card that isn't there or has no volume.  Early code: only a
// path that may name a card goes to the seldom code.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE CFatVolume* KernalPathVolume(const char** pszPath)
{
	const char*	szPath;

	szPath = *pszPath;
	if ((szPath[0] == '\\') && ((szPath[1] & 0xDF) == 'S') && ((szPath[2] & 0xDF) == 'D') && (szPath[3] >= '0') && (szPath[3] <= '9'))
	{
		return KernalCardVolume(pszPath);
	}
	return &gcKernalVolume;
}


//////////////////////////////////////////////////////////////////////////
//
// Opens the file szPath, a kernal path on any card, as pcFile with FAT's
// uiAccessFlags.  If it can't be opened it is closed again: Open takes its
// cluster's cache before it looks for the file, and only Close gives it
// back.
//
//////////////////////////////////////////////////////////////////////////
EFatCode KernalOpenPath(CFatFile* pcFile, const char* szPath, uint8 uiAccessFlags)
{
	CFatVolume*	pcVolume;
	EFatCode	eResult;

	pcVolume = KernalPathVolume(&szPath);
	pcFile->Init(pcVolume ? pcVolume : &gcKernalVolume);
	if (!pcVolume)
	{
		return FAT_FILE_NOT_FOUND;
	}
	eResult = pcFile->Open(szPath, uiAccessFlags);
	if (eResult != FAT_SUCCESS)
	{
		pcFile->Close();
	}
	return eResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Writes what is in the sector caches of the system card's and every
// mounted card's volume to its card.
//
//////////////////////////////////////////////////////////////////////////
void KernalFlushVolumes(void)
{
	uint16	i;

	gcKernalVolume.Flush();
	for (i = 0; i < KERNAL_NUM_CARD_VOLUMES; i++)
	{
		if (gapcKernalCards[i])
		{
			gapcKernalCards[i]->Flush();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// SD Card Board uiBoard (from 0, in the order their drivers started), or
// NULL if there isn't one.
//
//////////////////////////////////////////////////////////////////////////
static CKernalSDCardBoard* KernalCardBoard(uint16 uiBoard)
{
	return (CKernalSDCardBoard*)KernalFindDriver(KERNAL_DEVICE_MANUFACTURER, KERNAL_SD_CARD_NAME, uiBoard);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether szName starts with a card's name, SDn or SDb.n (any case), of a
// socket on a board there is that isn't the system card's: the card's
// number (its board times KERNAL_SD_NUM_SOCKETS and its socket) in
// *puiCard and the name's length in *puiLength.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static bool KernalParseCardName(const char* szName, uint16* puiCard, uint16* puiLength)
{
	uint16	uiBoard;
	uint16	uiSocket;

	if (((szName[0] & 0xDF) != 'S') || ((szName[1] & 0xDF) != 'D') || (szName[2] < '0') || (szName[2] > '9'))
	{
		return false;
	}
	if (szName[3] == '.')
	{
		//\SD0.n isn't a name: the first board's cards are \SDn.
		uiBoard = (uint16)(szName[2] - '0');
		if ((uiBoard == 0) || (szName[4] < '0') || (szName[4] > '9'))
		{
			return false;
		}
		uiSocket = (uint16)(szName[4] - '0');
		*puiLength = 5;
	}
	else
	{
		uiBoard = 0;
		uiSocket = (uint16)(szName[2] - '0');
		*puiLength = 3;
	}
	if ((uiBoard >= KERNAL_SD_MAX_BOARDS) || (uiSocket >= KERNAL_SD_NUM_SOCKETS) || !KernalCardBoard(uiBoard))
	{
		return false;
	}
	if ((uiBoard == 0) && (uiSocket == gsKernalStatus.uiSDSocket))
	{
		return false;
	}
	*puiCard = (uint16)((uiBoard << 2) | uiSocket);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Card uiCard's name, SDn or SDb.n, in szName (KERNAL_CARD_NAME_LENGTH).
//
//////////////////////////////////////////////////////////////////////////
static void KernalCardName(uint16 uiCard, char* szName)
{
	uint16	uiBoard;

	uiBoard = KERNAL_CARD_BOARD(uiCard);
	szName[0] = 'S';
	szName[1] = 'D';
	if (uiBoard == 0)
	{
		szName[2] = (char)('0' + uiCard);
		szName[3] = '\0';
	}
	else
	{
		szName[2] = (char)('0' + uiBoard);
		szName[3] = '.';
		szName[4] = (char)('0' + KERNAL_CARD_SOCKET(uiCard));
		szName[5] = '\0';
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Brings the card in uiSocket up again (it may have been put in, or
// changed, since the board's driver started): whether it came up.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalSDCardBoard::BringUpCard(uint16 uiSocket)
{
	macCards[uiSocket].Kill();
	if (macCards[uiSocket].Init(mpuiRegisters, (uint8)uiSocket) == KERNAL_SD_SUCCESS)
	{
		muiReadyCards = (uint16)(muiReadyCards | (1 << uiSocket));
		return true;
	}
	muiReadyCards = (uint16)(muiReadyCards & ~(1 << uiSocket));
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// Lets the card in uiSocket go, so it can be taken out.
//
//////////////////////////////////////////////////////////////////////////
void CKernalSDCardBoard::TakeDownCard(uint16 uiSocket)
{
	macCards[uiSocket].Kill();
	muiReadyCards = (uint16)(muiReadyCards & ~(1 << uiSocket));
}


//////////////////////////////////////////////////////////////////////////
//
// Card uiCard's volume, mounted if it isn't.  With bBringUp (a path named
// it) a card that didn't come up, or had no volume, is brought up again
// first; without it (a listing of the root) only a card that came up
// and hasn't been tried is.  NULL if it can't be mounted.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static CFatVolume* KernalMountCard(uint16 uiCard, bool bBringUp)
{
	CKernalSDCardBoard*	pcBoard;
	CFatVolume*			pcVolume;
	uint16				uiSocket;
	uint16				uiBit;

	if (gapcKernalCards[uiCard])
	{
		return gapcKernalCards[uiCard];
	}
	pcBoard = KernalCardBoard(KERNAL_CARD_BOARD(uiCard));
	if (!pcBoard)
	{
		return NULL;
	}
	uiSocket = KERNAL_CARD_SOCKET(uiCard);
	uiBit = (uint16)(1 << uiCard);
	if (!(pcBoard->GetReadyCards() & (1 << uiSocket)) || (guiKernalCardsTried & uiBit))
	{
		if (!bBringUp || !pcBoard->BringUpCard(uiSocket))
		{
			return NULL;
		}
	}

	pcVolume = (CFatVolume*)malloc(sizeof(CFatVolume));
	if (!pcVolume)
	{
		return NULL;
	}
	memset(pcVolume, 0, sizeof(CFatVolume));
	if (pcVolume->Mount(pcBoard->GetCard(uiSocket)) != FAT_SUCCESS)
	{
		pcVolume->Unmount();
		free(pcVolume);
		guiKernalCardsTried = (uint16)(guiKernalCardsTried | uiBit);
		return NULL;
	}
	guiKernalCardsTried = (uint16)(guiKernalCardsTried & ~uiBit);
	gapcKernalCards[uiCard] = pcVolume;
	return pcVolume;
}


//////////////////////////////////////////////////////////////////////////
//
// KernalPathVolume's seldom part, for a path starting \SD and a digit: the
// card's volume (mounted the first time) and *pszPath its path on it,
// or the system card's if it isn't a card's name.  Seldom code.
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE CFatVolume* KernalCardVolume(const char** pszPath)
{
	const char*	szPath;
	CFatVolume*	pcVolume;
	uint16		uiCard;
	uint16		uiLength;

	szPath = *pszPath;
	if (!KernalParseCardName(&szPath[1], &uiCard, &uiLength) || ((szPath[1 + uiLength] != '\0') && (szPath[1 + uiLength] != '\\')))
	{
		return &gcKernalVolume;
	}
	pcVolume = KernalMountCard(uiCard, true);
	if (pcVolume)
	{
		*pszPath = (szPath[1 + uiLength] == '\0') ? "\\" : &szPath[1 + uiLength];
	}
	return pcVolume;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a listing of the root shows card uiCard: it is mounted, or it
// came up and hasn't failed to mount.  Nothing is read off the card and
// nothing mounted: a path into it mounts it (KernalCardVolume), and one
// that finds no volume leaves it out of listings until it is brought up
// again.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalCardListed(uint16 uiCard)
{
	CKernalSDCardBoard*	pcBoard;
	uint16				uiSocket;

	if (gapcKernalCards[uiCard])
	{
		return true;
	}
	uiSocket = KERNAL_CARD_SOCKET(uiCard);
	if ((KERNAL_CARD_BOARD(uiCard) == 0) && (uiSocket == gsKernalStatus.uiSDSocket))
	{
		return false;		//The system card, the root itself.
	}
	pcBoard = KernalCardBoard(KERNAL_CARD_BOARD(uiCard));
	return pcBoard && (pcBoard->GetReadyCards() & (1 << uiSocket)) && !(guiKernalCardsTried & (1 << uiCard));
}


//////////////////////////////////////////////////////////////////////////
//
// Mounts each card that came up and hasn't been tried, for df without a
// path, which reports every mounted volume.
//
//////////////////////////////////////////////////////////////////////////
void KernalMountReadyCards(void)
{
	char	szName[KERNAL_CARD_NAME_LENGTH];
	uint16	uiCard;
	uint16	uiLength;
	uint16	i;

	for (i = 0; i < KERNAL_NUM_CARD_VOLUMES; i++)
	{
		KernalCardName(i, szName);
		if (KernalParseCardName(szName, &uiCard, &uiLength))
		{
			KernalMountCard(i, false);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The uiIndex'th listed card's name to szName (KERNAL_CARD_NAME_LENGTH),
// for a listing of the root after the system card's own entries.
// KERNAL_RESULT_END after the last.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalCardDirectoryEntry(uint16 uiIndex, char* szName)
{
	uint16	i;

	for (i = 0; i < KERNAL_NUM_CARD_VOLUMES; i++)
	{
		if (KernalCardListed(i))
		{
			if (uiIndex == 0)
			{
				KernalCardName(i, szName);
				return KERNAL_RESULT_SUCCESS;
			}
			uiIndex--;
		}
	}
	return KERNAL_RESULT_END;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether szName, an entry of the system card's root, is the name of a
// listed card, which hides it.
//
//////////////////////////////////////////////////////////////////////////
bool KernalIsListedCardName(const char* szName)
{
	uint16	uiCard;
	uint16	uiLength;

	return KernalParseCardName(szName, &uiCard, &uiLength) && (szName[uiLength] == '\0') && KernalCardListed(uiCard);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether szPath is a card's own name, \SDn or \SDb.n with or without a
// \ after it, and its card in *puiCard.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalCardOfPath(const char* szPath, uint16* puiCard)
{
	uint16	uiLength;

	return (szPath[0] == '\\') && KernalParseCardName(&szPath[1], puiCard, &uiLength) &&
		((szPath[1 + uiLength] == '\0') || ((szPath[1 + uiLength] == '\\') && (szPath[2 + uiLength] == '\0')));
}


//////////////////////////////////////////////////////////////////////////
//
// Unmounts the card szPath names (\SDn or \SDb.n): what its volume has
// cached is written, and the card let go so it can be taken out; a path
// naming it mounts it again.  KERNAL_RESULT_IN_USE while a file on it is
// open, KERNAL_RESULT_NOT_FOUND if it isn't a card's name.  Seldom code.
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE uint16 KernalUnmountCall(const char* szPath)
{
	CFatVolume*	pcVolume;
	EFatCode	eResult;
	uint16		uiCard;

	if (!KernalCardOfPath(szPath, &uiCard))
	{
		return KERNAL_RESULT_NOT_FOUND;
	}
	pcVolume = gapcKernalCards[uiCard];
	eResult = FAT_SUCCESS;
	if (pcVolume)
	{
		if (KernalVolumeHasOpenFiles(pcVolume))
		{
			return KERNAL_RESULT_IN_USE;
		}
		eResult = pcVolume->Unmount();		//FAT32's free count, then what is cached, written.
		free(pcVolume);
		gapcKernalCards[uiCard] = NULL;
	}
	guiKernalCardsTried = (uint16)(guiKernalCardsTried & ~(1 << uiCard));
	guiKernalVolumesCounted = (uint16)(guiKernalVolumesCounted & ~(1 << uiCard));
	KernalCardBoard(KERNAL_CARD_BOARD(uiCard))->TakeDownCard(KERNAL_CARD_SOCKET(uiCard));
	return (eResult == FAT_SUCCESS) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_FILE;
}


//////////////////////////////////////////////////////////////////////////
//
// KernalVolumeInfo: the details of the volume szPath is on, or with szPath
// empty of the uiIndex'th volume (the system card's, then each mounted
// card's in socket order), to the SKernalVolumeInfo at uiAddress in the
// running process's memory.  The free clusters are counted from the FAT
// the first time after a volume is mounted: FAT32's own count may be stale
// and FAT16 has none.  Seldom code.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalVolumeCall(const char* szPath, uint16 uiIndex, uint32 uiAddress)
{
	SKernalVolumeInfo	sInfo;
	CFatVolume*			pcVolume;
	uint16				uiVolume;
	uint16				uiBit;
	uint32				uiFree;

	if (szPath[0] != '\0')
	{
		pcVolume = KernalPathVolume(&szPath);
		if (!pcVolume)
		{
			return KERNAL_RESULT_NOT_FOUND;
		}
		for (uiVolume = 0; (uiVolume < KERNAL_NUM_CARD_VOLUMES) && (gapcKernalCards[uiVolume] != pcVolume); uiVolume++)
		{
		}
	}
	else
	{
		KernalMountReadyCards();
		uiVolume = KERNAL_NUM_CARD_VOLUMES;
		if (uiIndex > 0)
		{
			for (uiVolume = 0; uiVolume < KERNAL_NUM_CARD_VOLUMES; uiVolume++)
			{
				if (gapcKernalCards[uiVolume])
				{
					uiIndex--;
					if (uiIndex == 0)
					{
						break;
					}
				}
			}
			if (uiVolume == KERNAL_NUM_CARD_VOLUMES)
			{
				return KERNAL_RESULT_END;
			}
		}
		pcVolume = (uiVolume < KERNAL_NUM_CARD_VOLUMES) ? gapcKernalCards[uiVolume] : &gcKernalVolume;
	}

	uiBit = (uint16)(1 << uiVolume);
	if (!(guiKernalVolumesCounted & uiBit))
	{
		if (pcVolume->CountFreeClusters(&uiFree) != FAT_SUCCESS)
		{
			return KERNAL_RESULT_BAD_FILE;
		}
		guiKernalVolumesCounted = (uint16)(guiKernalVolumesCounted | uiBit);
	}

	memset(&sInfo, 0, sizeof(SKernalVolumeInfo));
	if (uiVolume < KERNAL_NUM_CARD_VOLUMES)
	{
		KernalCardName(uiVolume, sInfo.szName);
	}
	strncpy(sInfo.szLabel, pcVolume->GetLabel(), KERNAL_VOLUME_LABEL_LENGTH - 1);
	sInfo.uiClusterSize = pcVolume->GetClusterSize();
	sInfo.uiClusters = pcVolume->GetNumClusters();
	sInfo.uiFreeClusters = pcVolume->GetTotalFreeClusters();
	sInfo.uiFileSystem = (pcVolume->GetFileSystemType() == FAT_FS_TYPE_FAT32) ? KERNAL_VOLUME_FAT32 : KERNAL_VOLUME_FAT16;
	return KernalCopyToUser(uiAddress, (uint8*)&sInfo, sizeof(SKernalVolumeInfo)) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_ADDRESS;
}


//////////////////////////////////////////////////////////////////////////
//
// KernalFormat: formats the card szPath names (\SDn or \SDb.n), labelled
// with the string at uiLabel in the running process's memory (0: none),
// and mounts it.  FAT32, or FAT16 on a card too small for FAT32.  Never
// the system card, which has no such name; a mounted card is unmounted
// first, unless a file on it is open.  Seldom code.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalFormatCall(const char* szPath, uint32 uiLabel)
{
	char				szLabel[KERNAL_VOLUME_LABEL_LENGTH * 2];
	CKernalSDCardBoard*	pcBoard;
	CFatVolume*			pcVolume;
	EFatCode			eResult;
	uint16				uiCard;
	uint16				uiSocket;
	uint16				uiBit;

	if (!KernalCardOfPath(szPath, &uiCard))
	{
		return KERNAL_RESULT_NOT_FOUND;
	}
	szLabel[0] = '\0';
	if (uiLabel && !KernalUserString(uiLabel, szLabel, sizeof(szLabel)))
	{
		return KERNAL_RESULT_BAD_ADDRESS;
	}
	if (strlen(szLabel) >= KERNAL_VOLUME_LABEL_LENGTH)
	{
		return KERNAL_RESULT_BAD_FILE;
	}

	pcVolume = gapcKernalCards[uiCard];
	if (pcVolume)
	{
		if (KernalVolumeHasOpenFiles(pcVolume))
		{
			return KERNAL_RESULT_IN_USE;
		}
		pcVolume->Unmount();		//What it had cached is written, though it is about to go.
		free(pcVolume);
		gapcKernalCards[uiCard] = NULL;
	}
	uiBit = (uint16)(1 << uiCard);
	guiKernalCardsTried = (uint16)(guiKernalCardsTried & ~uiBit);
	guiKernalVolumesCounted = (uint16)(guiKernalVolumesCounted & ~uiBit);

	pcBoard = KernalCardBoard(KERNAL_CARD_BOARD(uiCard));
	uiSocket = KERNAL_CARD_SOCKET(uiCard);
	if (!pcBoard->BringUpCard(uiSocket))		//Always: the card may have been changed since it came up.
	{
		return KERNAL_RESULT_NOT_FOUND;		//No card in the socket.
	}
	eResult = FatFormat(FAT_FS_TYPE_FAT32, szLabel, 0, pcBoard->GetCard(uiSocket));
	if (eResult == FAT_INVALID_FORMAT_PARAMETERS)
	{
		eResult = FatFormat(FAT_FS_TYPE_UNSPECIFIED, szLabel, 0, pcBoard->GetCard(uiSocket));		//Under 32.5MB: FAT16.
	}
	if (eResult != FAT_SUCCESS)
	{
		return KERNAL_RESULT_BAD_FILE;
	}
	return KernalMountCard(uiCard, false) ? KERNAL_RESULT_SUCCESS : KERNAL_RESULT_BAD_FILE;
}
