#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BaseLib/StringHelper.h"
#include "BaseLib/FileUtil.h"
#include "BaseLib/PointerFunctions.h"
#include "BaseLib/ConstructorCall.h"
#include "BaseLib/MarkupTag.h"
#include "BaseLib/XMLWriter.h"
#include "BaseLib/MemoryDrive.h"
#include "HCP65.h"
#include "HCP65Mainboard.h"
#include "HCP65SDCard.h"


#define HCP65_SD_SECTOR_SIZE		512
#define HCP65_SD_WRITE_NYBBLES		1042		//Start, 1024 data, 16 CRC and end nybbles.
#define HCP65_SD_ACCESS_CLOCKS		8			//SD clocks from Read Start to the data's start bit (Nac).
#define HCP65_SD_RESPONSE_DELAY		2			//SD clocks between a command's end bit and its response (Ncr).
#define HCP65_SD_RCA				0x1234
#define HCP65_SD_WRITE_BUSY			4			//SD clocks a card is busy after a block, unless a test sets them.

//Card status bits (R1).
#define HCP65_SD_OUT_OF_RANGE		0x80000000
#define HCP65_SD_COM_CRC_ERROR		0x00800000
#define HCP65_SD_ILLEGAL_COMMAND	0x00400000
#define HCP65_SD_READY_FOR_DATA		0x00000100
#define HCP65_SD_APP_CMD			0x00000020
#define HCP65_SD_CLEARED_ON_READ	(HCP65_SD_OUT_OF_RANGE | HCP65_SD_COM_CRC_ERROR | HCP65_SD_ILLEGAL_COMMAND)


static const uint8 gauiHCP65SDCID[15] = { 0x03, 'H', 'C', 'H', 'C', 'P', '6', '5', 0x10, 0x00, 0x00, 0x00, 0x01, 0x01, 0xA4 };


//////////////////////////////////////////////////////////////////////////
//
// The sockets start empty.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::Init(void)
{
	int		i;

	CHCP65Device::Init(HCP65_SMALL_SLOT_SIZE);
	mcROM.Init(HCP65_SD_NAME, HCP65_DEVICE_MANUFACTURER, 0, DEVICE_BUS_32KB, DEVICE_MAIN_BUS_MASTER, HCP65_SD_DRIVER);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_ADDRESS_LOW, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_ADDRESS_HIGH, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_ADDRESS_BANK, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_GPIO, DEVICE_REGISTER_READ);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_GPIO, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_DATA_COUNT_LOW, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_DATA_COUNT_HIGH, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_CRC_COUNT_LOW, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_CRC_COUNT_HIGH, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_CLEAR_INTERRUPT, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_READ_START, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_FLAGS, DEVICE_REGISTER_READ);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_FLAGS, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_WRITE_DATA_LOW, DEVICE_REGISTER_WRITE);
	mcROM.AddRegister(HCP65_SD_REGISTERS + HCP65_SD_WRITE_DATA_HIGH, DEVICE_REGISTER_WRITE);

	for (i = 0; i < HCP65_SD_NUM_SOCKETS; i++)
	{
		masSockets[i].pcDrive = NULL;
		masSockets[i].pcImage = NULL;
		masSockets[i].uiNumSectors = 0;
		masSockets[i].bWriteBack = false;
		masSockets[i].szFilename.Init();
		masSockets[i].szXMLFile.Init();
		masSockets[i].uiWriteBusy = HCP65_SD_WRITE_BUSY;
	}
	mpsCard = &masSockets[0];
	mpsReading = NULL;
	muiGPIO = 0;
	muiAddress = 0;
	muiDataCount = 0;
	muiCRCCount = 0;
	muiSectorsRead = 0;
	muiSectorsWritten = 0;
	muiWriteRuns = 0;
	Reset();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::Kill(void)
{
	int		i;

	for (i = 0; i < HCP65_SD_NUM_SOCKETS; i++)
	{
		RemoveCard(i);
		masSockets[i].szFilename.Kill();
		masSockets[i].szXMLFile.Kill();
	}
	CHCP65Device::Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Each <Card Socket="0" File="SDCard.img"/> is the disk image (relative to
// szDirectory) in one of the board's four card sockets, unless a card is
// in it already (the emulator's --card, in socket 0).  Sockets without a
// <Card> are empty.  Cards aren't written back.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65SDCard::LoadXML(CMarkupTag* pcTag, const char* szDirectory, CChars* pszError)
{
	CMarkupTag*		pcCard;
	STagIterator	sIterator;
	bool			abSeen[HCP65_SD_NUM_SOCKETS];
	uint32			uiSocket;
	int				i;

	for (i = 0; i < HCP65_SD_NUM_SOCKETS; i++)
	{
		abSeen[i] = false;
	}
	for (pcCard = pcTag->GetTag(&sIterator); pcCard; pcCard = pcTag->GetNextTag(&sIterator))
	{
		if (StringCompare(pcCard->GetName(), HCP65_SD_CARD_XML_TAG) != 0)
		{
			return pcCard->Error(pszError, "Expected <" HCP65_SD_CARD_XML_TAG ">", NULL);
		}
		if (!HCP65XMLNumber(pcCard, "Socket", true, HCP65_SD_NUM_SOCKETS - 1, 0, &uiSocket, pszError))
		{
			return false;
		}
		if (abSeen[uiSocket])
		{
			return pcCard->Error(pszError, "A card is in this socket already", NULL);
		}
		abSeen[uiSocket] = true;
		if ((masSockets[uiSocket].pcDrive == NULL) && !LoadCardXML(pcCard, uiSocket, szDirectory, pszError))
		{
			return false;
		}

		//Remembered even when a card is in the socket already: --card's image only lasts this run.
		if (pcCard->GetStringAttribute("File"))
		{
			masSockets[uiSocket].szXMLFile.Kill();
			masSockets[uiSocket].szXMLFile.Init(pcCard->GetStringAttribute("File"));
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A <Card> for each card that came from one, its File as it was written.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::SaveXML(CXMLWriter* pcWriter)
{
	int		i;

	for (i = 0; i < HCP65_SD_NUM_SOCKETS; i++)
	{
		if (!masSockets[i].szXMLFile.Empty())
		{
			pcWriter->Begin(HCP65_SD_CARD_XML_TAG);
			pcWriter->Attribute("Socket", (int32)i);
			pcWriter->Attribute("File", masSockets[i].szXMLFile.Text());
			pcWriter->End();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The disk image a <Card> tag's File names (relative to szDirectory) into
// iSocket.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65SDCard::LoadCardXML(CMarkupTag* pcTag, int iSocket, const char* szDirectory, CChars* pszError)
{
	CFileUtil	cFileUtil;
	CChars		szPath;
	char*		szFile;
	bool		bResult;

	szFile = pcTag->GetStringAttribute("File");
	if ((szFile == NULL) || (szFile[0] == '\0'))
	{
		return pcTag->Error(pszError, "Missing File", NULL);
	}

	szPath.Init();
	if (!cFileUtil.IsAbsolutePath(szFile))
	{
		szPath.Set(szDirectory);
	}
	cFileUtil.AppendToPath(&szPath, szFile);
	bResult = InsertCard(szPath.Text(), false, iSocket);
	if (!bResult)
	{
		pcTag->Error(pszError, "Could not insert the SD card ", szPath.Text());
	}
	szPath.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The board is disabled with socket 0 selected; the cards go back to idle
// (a reset of the system doesn't power cycle them, but a card is only used
// after CMD0).  The GPIO latch and the address and count latches are not
// reset.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::Reset(void)
{
	int		i;

	muiFlags = 0;
	mbEnabled = false;
	mbInterrupt = false;
	mbReading = false;
	mpsReading = NULL;
	muiReadDone = 0;
	muiNumWriteNybbles = 0;
	mbPreviousCLK = true;
	mpsCard = &masSockets[0];
	for (i = 0; i < HCP65_SD_NUM_SOCKETS; i++)
	{
		ResetCard(&masSockets[i]);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::ResetCard(SHCP65SDCardSocket* psCard)
{
	psCard->eState = HSDCS_Idle;
	psCard->bApplicationCommand = false;
	psCard->uiRCA = 0;
	psCard->uiStatus = 0;
	psCard->bWideBus = false;
	psCard->uiCommandBits = 0;
	psCard->uiResponseBits = 0;
	psCard->uiResponseSent = 0;
	psCard->uiResponseDelay = 0;
	psCard->uiReadSector = 0;
	psCard->bReadPending = false;
	psCard->bReadMultiple = false;
	psCard->uiWriteSector = 0;
	psCard->bWritePending = false;
	psCard->bWriteMultiple = false;
	psCard->bWriteFailed = false;
	psCard->uiNumDAT0Bits = 0;
	psCard->uiDAT0Sent = 0;
	psCard->uiBusy = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The image file szImageFilename as the card in iSocket (0 to 3), its
// sectors read from the file as the card is read, and those written kept
// until Flush writes them into the file (bWriteBack) or the card is taken
// out (CImageFileDrive).  Never read whole: a 512MB card needs no 512MB
// block, which a 32-bit process often hasn't.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65SDCard::InsertCard(const char* szImageFilename, bool bWriteBack, int iSocket)
{
	CFileUtil			cFileUtil;
	filePos				iSize;
	SHCP65SDCardSocket*	psCard;

	if ((iSocket < 0) || (iSocket >= HCP65_SD_NUM_SOCKETS))
	{
		return false;
	}
	RemoveCard(iSocket);
	iSize = cFileUtil.Size(szImageFilename);
	if ((iSize <= 0) || (iSize % HCP65_SD_SECTOR_SIZE != 0))
	{
		return false;
	}
	psCard = &masSockets[iSocket];
	psCard->pcImage = NewMalloc<CImageFileDrive>();
	if (!psCard->pcImage->Init(szImageFilename, HCP65_SD_SECTOR_SIZE))
	{
		SafeKill(psCard->pcImage);
		return false;
	}
	psCard->pcDrive = psCard->pcImage;
	psCard->uiNumSectors = (uint32)(iSize / HCP65_SD_SECTOR_SIZE);
	psCard->bWriteBack = bWriteBack;
	psCard->szFilename.Kill();
	psCard->szFilename.Init(szImageFilename);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A copy of uiSize bytes of puiImage as the card in iSocket.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65SDCard::InsertCard(uint8* puiImage, uint32 uiSize, int iSocket)
{
	SHCP65SDCardSocket*	psCard;
	CMemoryDrive*		pcMemory;

	if ((iSocket < 0) || (iSocket >= HCP65_SD_NUM_SOCKETS))
	{
		return false;
	}
	RemoveCard(iSocket);
	if ((uiSize == 0) || (uiSize % HCP65_SD_SECTOR_SIZE != 0))
	{
		return false;
	}
	psCard = &masSockets[iSocket];
	pcMemory = NewMalloc<CMemoryDrive>();
	if (!pcMemory->Init(uiSize, HCP65_SD_SECTOR_SIZE))
	{
		SafeKill(pcMemory);
		return false;
	}
	memcpy(pcMemory->GetMemory(), puiImage, uiSize);
	psCard->pcDrive = pcMemory;
	psCard->uiNumSectors = uiSize / HCP65_SD_SECTOR_SIZE;
	psCard->bWriteBack = false;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::RemoveCard(int iSocket)
{
	SHCP65SDCardSocket*	psCard;

	if ((iSocket < 0) || (iSocket >= HCP65_SD_NUM_SOCKETS))
	{
		return;
	}
	psCard = &masSockets[iSocket];
	if (mpsReading == psCard)
	{
		mbReading = false;
		mpsReading = NULL;
	}
	FlushCard(psCard);
	SafeKill(psCard->pcDrive);
	psCard->pcImage = NULL;
	psCard->uiNumSectors = 0;
	psCard->bWriteBack = false;
	psCard->szXMLFile.Kill();
	psCard->szXMLFile.Init();
	ResetCard(psCard);
}


//////////////////////////////////////////////////////////////////////////
//
// Writes the sectors changed into each card's image file if it was
// inserted with bWriteBack.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65SDCard::Flush(void)
{
	bool	bResult;
	int		i;

	bResult = true;
	for (i = 0; i < HCP65_SD_NUM_SOCKETS; i++)
	{
		bResult &= FlushCard(&masSockets[i]);
	}
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65SDCard::FlushCard(SHCP65SDCardSocket* psCard)
{
	if (!psCard->pcImage || !psCard->bWriteBack || psCard->szFilename.Empty())
	{
		return true;
	}
	return psCard->pcImage->Save(psCard->szFilename.Text());
}


//////////////////////////////////////////////////////////////////////////
//
// The card in iSocket as it is now written to the file szImageFilename,
// made or replaced: a copy of what the HCP65 wrote, its own file left as
// it was (an emulator's --keep-card).  False if there is no card there or
// the file can't be written.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65SDCard::SaveCard(const char* szImageFilename, int iSocket)
{
	SHCP65SDCardSocket*	psCard;

	if ((iSocket < 0) || (iSocket >= HCP65_SD_NUM_SOCKETS) || !masSockets[iSocket].pcDrive)
	{
		return false;
	}
	psCard = &masSockets[iSocket];
	if (psCard->pcImage)
	{
		//A copy of its file with the sectors written (CImageFileDrive::Save), which it keeps.
		return psCard->pcImage->Save(szImageFilename);
	}
	return WriteMemoryImage(psCard, szImageFilename);
}


//////////////////////////////////////////////////////////////////////////
//
// The whole image of psCard, a card put in from memory, written to
// szImageFilename, made or replaced.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65SDCard::WriteMemoryImage(SHCP65SDCardSocket* psCard, const char* szImageFilename)
{
	FILE*	pcFile;
	size_t	uiSize;
	bool	bResult;

	pcFile = fopen(szImageFilename, "wb");
	if (!pcFile)
	{
		return false;
	}
	uiSize = (size_t)psCard->uiNumSectors * HCP65_SD_SECTOR_SIZE;
	bResult = fwrite(((CMemoryDrive*)psCard->pcDrive)->GetMemory(), 1, uiSize, pcFile) == uiSize;
	bResult = (fclose(pcFile) == 0) && bResult;
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the bus reaches a card: the board is enabled and the selected
// socket has one.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65SDCard::HasCard(void) const
{
	return mbEnabled && (mpsCard->pcDrive != NULL);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
//noinspection DuplicatedCode: CHCP65BlitterBoard's: each board has its own ROM and registers, which CHCP65Device doesn't.
uint8 CHCP65SDCard::Read(uint32 uiOffset)
{
	if (uiOffset < DEVICE_ROM_SIZE)
	{
		return mcROM.Read(uiOffset);
	}
	if (uiOffset < 0x800)
	{
		return ReadRegister(uiOffset & 0x1F);
	}
	return 0xFF;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::Write(uint32 uiOffset, uint8 uiValue)
{
	if ((uiOffset >= DEVICE_ROM_SIZE) && (uiOffset < 0x800))
	{
		WriteRegister(uiOffset & 0x1F, uiValue);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The levels the card drives (CMD while responding, DAT0 after a write);
// a line nothing drives is pulled up.
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65SDCard::CardDrivenLines(void)
{
	uint8	uiLines;
	uint8	uiByte;
	uint8	uiBit;

	uiLines = HCP65_SD_GPIO_CLK | HCP65_SD_GPIO_CMD | HCP65_SD_GPIO_DAT0 | HCP65_SD_GPIO_DAT3;
	if (!HasCard())
	{
		return uiLines;
	}
	if ((mpsCard->uiResponseBits != 0) && (mpsCard->uiResponseDelay == 0) && (mpsCard->uiResponseSent < mpsCard->uiResponseBits))
	{
		uiByte = mpsCard->auiResponse[mpsCard->uiResponseSent / 8];
		uiBit = (uint8)((uiByte >> (7 - (mpsCard->uiResponseSent % 8))) & 1);
		if (!uiBit)
		{
			uiLines &= ~HCP65_SD_GPIO_CMD;
		}
	}
	if (mpsCard->uiDAT0Sent < mpsCard->uiNumDAT0Bits)
	{
		if (!mpsCard->auiDAT0Bits[mpsCard->uiDAT0Sent])
		{
			uiLines &= ~HCP65_SD_GPIO_DAT0;
		}
	}
	else if (mpsCard->uiBusy != 0)
	{
		uiLines &= ~HCP65_SD_GPIO_DAT0;
	}
	return uiLines;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65SDCard::ReadRegister(uint32 uiRegister)
{
	uint8	uiDriven;
	uint8	uiLines;
	uint8	uiValue;

	switch (uiRegister)
	{
	case HCP65_SD_GPIO:
		uiLines = CardDrivenLines();
		if (mbEnabled)
		{
			uiDriven = (uint8)(muiGPIO >> 4);
			uiLines = (uint8)((uiLines & ~uiDriven) | (muiGPIO & uiDriven));
		}
		return (uint8)(uiLines & 0x0F);

	case HCP65_SD_FLAGS:
		uiValue = (uint8)(muiFlags & 0x3F);
		if (mbEnabled)
		{
			uiValue |= HCP65_SD_FLAG_ENABLE;
		}
		if (mbInterrupt)
		{
			uiValue |= HCP65_SD_FLAG_INTERRUPT;
		}
		return uiValue;
	}
	return 0xFF;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::WriteRegister(uint32 uiRegister, uint8 uiValue)
{
	switch (uiRegister)
	{
	case HCP65_SD_ADDRESS_LOW:
		muiAddress = (muiAddress & 0xFFFF00) | uiValue;
		break;
	case HCP65_SD_ADDRESS_HIGH:
		muiAddress = (muiAddress & 0xFF00FF) | ((uint32)uiValue << 8);
		break;
	case HCP65_SD_ADDRESS_BANK:
		muiAddress = (muiAddress & 0x00FFFF) | ((uint32)uiValue << 16);
		break;
	case HCP65_SD_GPIO:
		WriteGPIO(uiValue);
		break;
	case HCP65_SD_DATA_COUNT_LOW:
		muiDataCount = (uint16)((muiDataCount & 0xF00) | uiValue);
		break;
	case HCP65_SD_DATA_COUNT_HIGH:
		muiDataCount = (uint16)((muiDataCount & 0x0FF) | ((uiValue & 0x0F) << 8));
		break;
	case HCP65_SD_CRC_COUNT_LOW:
		muiCRCCount = (uint16)((muiCRCCount & 0xF00) | uiValue);
		break;
	case HCP65_SD_CRC_COUNT_HIGH:
		muiCRCCount = (uint16)((muiCRCCount & 0x0FF) | ((uiValue & 0x0F) << 8));
		break;
	case HCP65_SD_CLEAR_INTERRUPT:
		mbInterrupt = false;
		break;
	case HCP65_SD_READ_START:
		StartRead();
		break;
	case HCP65_SD_FLAGS:
		WriteFlags(uiValue);
		break;
	case HCP65_SD_WRITE_DATA_LOW:
	case HCP65_SD_WRITE_DATA_HIGH:
		WriteStream(uiValue);
		break;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// D6 enables the board (the bus switch to the selected socket and the GPIO
// drivers); it can't while the board is held in reset.  Disabling stops a
// read.  The interrupt is cleared while interrupts are disabled.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::WriteFlags(uint8 uiValue)
{
	bool	bPreviousCLK;

	bPreviousCLK = (ReadRegister(HCP65_SD_GPIO) & HCP65_SD_GPIO_CLK) != 0;
	muiFlags = (uint8)(uiValue & ~HCP65_SD_FLAG_ENABLE);
	mpsCard = &masSockets[muiFlags & HCP65_SD_FLAG_CARD];
	mbEnabled = ((uiValue & HCP65_SD_FLAG_ENABLE) != 0) && !mbHeldInReset;
	if (!mbEnabled)
	{
		mbReading = false;
	}
	if (!mbEnabled || !(muiFlags & HCP65_SD_FLAG_INTERRUPT))
	{
		mbInterrupt = false;
	}
	mbPreviousCLK = bPreviousCLK;
	WriteGPIO(muiGPIO);
}


//////////////////////////////////////////////////////////////////////////
//
// The card sees a clock edge when the level on SD CLK changes.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::WriteGPIO(uint8 uiValue)
{
	bool	bCLK;

	muiGPIO = uiValue;
	bCLK = (ReadRegister(HCP65_SD_GPIO) & HCP65_SD_GPIO_CLK) != 0;
	if (bCLK != mbPreviousCLK)
	{
		mbPreviousCLK = bCLK;
		if (HasCard())
		{
			if (bCLK)
			{
				RisingEdge();
			}
			else
			{
				FallingEdge();
			}
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The card samples CMD.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::RisingEdge(void)
{
	bool	bCMD;

	if ((mpsCard->uiResponseBits != 0) && (mpsCard->uiResponseSent < mpsCard->uiResponseBits))
	{
		//Busy sending; the card doesn't listen while it responds.
		return;
	}
	bCMD = (ReadRegister(HCP65_SD_GPIO) & HCP65_SD_GPIO_CMD) != 0;
	ReceiveCommandBit(bCMD);
}


//////////////////////////////////////////////////////////////////////////
//
// The card moves its outputs on.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::FallingEdge(void)
{
	if (mpsCard->uiResponseBits != 0)
	{
		if (mpsCard->uiResponseDelay > 0)
		{
			mpsCard->uiResponseDelay--;
		}
		else if (mpsCard->uiResponseSent < mpsCard->uiResponseBits)
		{
			mpsCard->uiResponseSent++;
		}
	}
	if (mpsCard->uiDAT0Sent < mpsCard->uiNumDAT0Bits)
	{
		mpsCard->uiDAT0Sent++;
	}
	else if (mpsCard->uiBusy != 0)
	{
		mpsCard->uiBusy--;
		if ((mpsCard->uiBusy == 0) && (mpsCard->eState == HSDCS_Programming))
		{
			FinishProgramming();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Commands are 48 bits: 0, 1, the 6 bit index, the 32 bit argument, CRC7
// and 1.  The card waits for a start bit, and ignores a command whose
// framing or CRC is wrong.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::ReceiveCommandBit(bool bBit)
{
	uint8	uiIndex;
	uint32	uiArgument;

	if ((mpsCard->uiCommandBits == 0) && bBit)
	{
		return;
	}
	if (mpsCard->uiCommandBits % 8 == 0)
	{
		mpsCard->auiCommand[mpsCard->uiCommandBits / 8] = 0;
	}
	if (bBit)
	{
		mpsCard->auiCommand[mpsCard->uiCommandBits / 8] |= (uint8)(0x80 >> (mpsCard->uiCommandBits % 8));
	}
	mpsCard->uiCommandBits++;
	if (mpsCard->uiCommandBits < 48)
	{
		return;
	}
	mpsCard->uiCommandBits = 0;

	if (((mpsCard->auiCommand[0] & 0xC0) != 0x40) || ((mpsCard->auiCommand[5] & 1) != 1))
	{
		return;
	}
	if ((mpsCard->auiCommand[5] >> 1) != CRC7(mpsCard->auiCommand, 5))
	{
		mpsCard->uiStatus |= HCP65_SD_COM_CRC_ERROR;
		return;
	}

	uiIndex = (uint8)(mpsCard->auiCommand[0] & 0x3F);
	uiArgument = ((uint32)mpsCard->auiCommand[1] << 24) | ((uint32)mpsCard->auiCommand[2] << 16) | ((uint32)mpsCard->auiCommand[3] << 8) | mpsCard->auiCommand[4];
	if (mpsCard->bApplicationCommand)
	{
		mpsCard->bApplicationCommand = false;
		ApplicationCommand(uiIndex, uiArgument);
	}
	else
	{
		Command(uiIndex, uiArgument);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::Command(uint8 uiIndex, uint32 uiArgument)
{
	uint8	auiCSD[16];
	uint8	auiCID[16];
	uint32	uiSize;

	switch (uiIndex)
	{
	case 0:
		//A reset: an error from before it (a command refused) isn't in the next response.
		mpsCard->eState = HSDCS_Idle;
		mpsCard->uiStatus = 0;
		mpsCard->uiRCA = 0;
		mpsCard->bWideBus = false;
		mpsCard->bReadPending = false;
		mpsCard->bReadMultiple = false;
		mpsCard->bWritePending = false;
		mpsCard->bWriteMultiple = false;
		mpsCard->uiNumDAT0Bits = 0;
		mpsCard->uiBusy = 0;
		return;

	case 8:
		//Interface condition: echo the voltage and check pattern.
		if (mpsCard->eState == HSDCS_Idle)
		{
			Respond48(8, uiArgument & 0xFFF, true);
		}
		return;

	case 55:
		RespondR1(55);
		mpsCard->bApplicationCommand = true;
		return;

	case 2:
		if (mpsCard->eState == HSDCS_Ready)
		{
			memcpy(auiCID, gauiHCP65SDCID, 15);
			auiCID[15] = (uint8)((CRC7(auiCID, 15) << 1) | 1);
			RespondR2(auiCID);
			mpsCard->eState = HSDCS_Identification;
		}
		return;

	case 3:
		if ((mpsCard->eState == HSDCS_Identification) || (mpsCard->eState == HSDCS_StandBy))
		{
			mpsCard->uiRCA = HCP65_SD_RCA;
			mpsCard->eState = HSDCS_StandBy;
			Respond48(3, ((uint32)mpsCard->uiRCA << 16) | ((StateBits() >> 0) & 0x1FFF), true);
		}
		return;

	case 9:
		if ((mpsCard->eState == HSDCS_StandBy) && ((uiArgument >> 16) == mpsCard->uiRCA))
		{
			//CSD version 2: C_SIZE is the capacity in 512KB units, less one.
			memset(auiCSD, 0, sizeof(auiCSD));
			uiSize = (mpsCard->uiNumSectors / 1024) - 1;
			auiCSD[0] = 0x40;
			auiCSD[1] = 0x0E;
			auiCSD[3] = 0x32;
			auiCSD[4] = 0x5B;
			auiCSD[5] = 0x59;
			auiCSD[7] = (uint8)((uiSize >> 16) & 0x3F);
			auiCSD[8] = (uint8)(uiSize >> 8);
			auiCSD[9] = (uint8)uiSize;
			auiCSD[10] = 0x7F;
			auiCSD[11] = 0x80;
			auiCSD[12] = 0x0A;
			auiCSD[13] = 0x40;
			auiCSD[15] = (uint8)((CRC7(auiCSD, 15) << 1) | 1);
			RespondR2(auiCSD);
		}
		return;

	case 7:
		if ((uiArgument >> 16) == mpsCard->uiRCA)
		{
			RespondR1(7);
			mpsCard->eState = HSDCS_Transfer;
		}
		else
		{
			mpsCard->eState = HSDCS_StandBy;
		}
		return;

	case 13:
		if ((uiArgument >> 16) == mpsCard->uiRCA)
		{
			RespondR1(13);
		}
		return;

	case 16:
		if (mpsCard->eState == HSDCS_Transfer)
		{
			RespondR1(16);
		}
		return;

	case 12:
		if (mpsCard->bWriteMultiple)
		{
			//The end of a run of blocks: it is busy after it.
			RespondR1(12);
			mpsCard->bWriteMultiple = false;
			StartProgramming();
			return;
		}
		if ((mpsCard->eState == HSDCS_SendingData) || (mpsCard->eState == HSDCS_ReceivingData))
		{
			mpsCard->bReadPending = false;
			mpsCard->bReadMultiple = false;
			mpsCard->bWritePending = false;
			mpsCard->eState = HSDCS_Transfer;
		}
		RespondR1(12);
		return;

	case 17:
	case 18:
	case 24:
	case 25:
		if (mpsCard->eState != HSDCS_Transfer)
		{
			mpsCard->uiStatus |= HCP65_SD_ILLEGAL_COMMAND;
			return;
		}
		if (uiArgument >= mpsCard->uiNumSectors)
		{
			mpsCard->uiStatus |= HCP65_SD_OUT_OF_RANGE;
			RespondR1(uiIndex);
			return;
		}
		RespondR1(uiIndex);
		if ((uiIndex == 17) || (uiIndex == 18))
		{
			mpsCard->uiReadSector = uiArgument;
			mpsCard->bReadPending = true;
			mpsCard->bReadMultiple = uiIndex == 18;
			mpsCard->eState = HSDCS_SendingData;
		}
		else
		{
			mpsCard->uiWriteSector = uiArgument;
			mpsCard->bWritePending = true;
			mpsCard->bWriteMultiple = uiIndex == 25;
			mpsCard->bWriteFailed = false;
			if (mpsCard->bWriteMultiple)
			{
				muiWriteRuns++;
			}
			muiNumWriteNybbles = 0;
			mpsCard->eState = HSDCS_ReceivingData;
		}
		return;
	}

	mpsCard->uiStatus |= HCP65_SD_ILLEGAL_COMMAND;
}


//////////////////////////////////////////////////////////////////////////
//
// After CMD55.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::ApplicationCommand(uint8 uiIndex, uint32 uiArgument)
{
	switch (uiIndex)
	{
	case 41:
		//The first ACMD41 finds the card still busy initialising; after that it's ready.  The OCR: bit 31 ready,
		//bit 30 high capacity, 2.7V to 3.6V.  R3 has no CRC.
		if (mpsCard->eState == HSDCS_Idle)
		{
			Respond48(0x3F, 0x40FF8000, false);
			mpsCard->eState = HSDCS_Ready;
		}
		else if (mpsCard->eState == HSDCS_Ready)
		{
			Respond48(0x3F, 0xC0FF8000, false);
		}
		return;

	case 6:
		if (mpsCard->eState == HSDCS_Transfer)
		{
			mpsCard->bWideBus = (uiArgument & 3) == 2;
			RespondR1(6);
		}
		return;
	}
	Command(uiIndex, uiArgument);
}


//////////////////////////////////////////////////////////////////////////
//
// The card's state, ready for data and app command bits.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65SDCard::StateBits(void)
{
	uint32	uiState;

	switch (mpsCard->eState)
	{
	case HSDCS_Idle:			uiState = 0;	break;
	case HSDCS_Ready:			uiState = 1;	break;
	case HSDCS_Identification:	uiState = 2;	break;
	case HSDCS_StandBy:			uiState = 3;	break;
	case HSDCS_Transfer:		uiState = 4;	break;
	case HSDCS_SendingData:		uiState = 5;	break;
	case HSDCS_Programming:		uiState = 7;	break;
	default:					uiState = 6;	break;
	}
	return (uiState << 9) | HCP65_SD_READY_FOR_DATA | (mpsCard->bApplicationCommand ? HCP65_SD_APP_CMD : 0);
}


//////////////////////////////////////////////////////////////////////////
//
// R1: the card status.  Its error bits are cleared by sending them.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::RespondR1(uint8 uiIndex)
{
	if (uiIndex == 55)
	{
		Respond48(uiIndex, mpsCard->uiStatus | StateBits() | HCP65_SD_APP_CMD, true);
	}
	else
	{
		Respond48(uiIndex, mpsCard->uiStatus | StateBits(), true);
	}
	mpsCard->uiStatus &= ~HCP65_SD_CLEARED_ON_READ;
}


//////////////////////////////////////////////////////////////////////////
//
// A 48 bit response: 0, 0, the 6 bit index, 32 bits of content, CRC7 (or
// all ones) and 1.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::Respond48(uint8 uiIndex, uint32 uiContent, bool bCRC)
{
	mpsCard->auiResponse[0] = (uint8)(uiIndex & 0x3F);
	mpsCard->auiResponse[1] = (uint8)(uiContent >> 24);
	mpsCard->auiResponse[2] = (uint8)(uiContent >> 16);
	mpsCard->auiResponse[3] = (uint8)(uiContent >> 8);
	mpsCard->auiResponse[4] = (uint8)uiContent;
	mpsCard->auiResponse[5] = bCRC ? (uint8)((CRC7(mpsCard->auiResponse, 5) << 1) | 1) : 0xFF;
	mpsCard->uiResponseBits = 48;
	mpsCard->uiResponseSent = 0;
	mpsCard->uiResponseDelay = HCP65_SD_RESPONSE_DELAY;
}


//////////////////////////////////////////////////////////////////////////
//
// A 136 bit response: 0, 0, 111111, then the CID or CSD's 127 bits and 1
// (its 16th byte is its CRC7 and end bit).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::RespondR2(uint8* puiRegister)
{
	mpsCard->auiResponse[0] = 0x3F;
	memcpy(&mpsCard->auiResponse[1], puiRegister, 16);
	mpsCard->uiResponseBits = 136;
	mpsCard->uiResponseSent = 0;
	mpsCard->uiResponseDelay = HCP65_SD_RESPONSE_DELAY;
}


//////////////////////////////////////////////////////////////////////////
//
// Read Start: the board clocks the card until its data starts, stores Data
// Count bytes and clocks the CRC bytes through.  The card only sends a
// block after a read command; without one the board waits for ever.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::StartRead(void)
{
	uint64	uiClocks;

	mbInterrupt = false;
	if (!mbEnabled || !mpcHCP65)
	{
		return;
	}
	mbReading = true;
	mpsReading = mpsCard;
	if (HasCard() && mpsCard->bReadPending)
	{
		uiClocks = HCP65_SD_ACCESS_CLOCKS + 1 + 2 * ((uint64)muiDataCount + muiCRCCount) + 1;
		muiReadDone = mpcHCP65->NumCycles() + uiClocks;
		mpcHCP65->SetMainMemoryBusy(muiReadDone);
	}
	else
	{
		muiReadDone = HCP65_NEVER;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The block is in main memory.  More than 512 bytes takes the CRC bytes and
// then the bus floating high.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::FinishRead(void)
{
	uint8*	puiSector;
	uint8	auiSector[HCP65_SD_SECTOR_SIZE];
	uint64	uiCRC;
	uint32	i;
	uint8	uiByte;
	SHCP65SDCardSocket*	psCard;

	mbReading = false;
	psCard = mpsReading;
	mpsReading = NULL;
	//A sector the image file won't give (an error reading it) is sent as none: the read times out.
	if (!psCard || !psCard->pcDrive || !psCard->pcDrive->Read(psCard->uiReadSector, auiSector))
	{
		return;
	}
	puiSector = auiSector;

	uiCRC = LinesCRC16(puiSector, HCP65_SD_SECTOR_SIZE);
	for (i = 0; i < muiDataCount; i++)
	{
		if (i < HCP65_SD_SECTOR_SIZE)
		{
			uiByte = puiSector[i];
		}
		else if (i < HCP65_SD_SECTOR_SIZE + 8)
		{
			uiByte = (uint8)(uiCRC >> (56 - (i - HCP65_SD_SECTOR_SIZE) * 8));
		}
		else
		{
			uiByte = 0xFF;
		}
		mpcHCP65->WriteMainAsMaster((muiAddress + i) & 0xFFFFFF, uiByte);
	}
	muiAddress = (muiAddress + muiDataCount) & 0xFFFFFF;
	muiSectorsRead++;

	//CMD18 goes on to the next sector (until CMD12, or the card's end); CMD17's one block is done.
	psCard->uiReadSector++;
	if (!psCard->bReadMultiple || (psCard->uiReadSector >= psCard->uiNumSectors))
	{
		psCard->bReadPending = false;
		psCard->bReadMultiple = false;
		psCard->eState = HSDCS_Transfer;
	}
	if (muiFlags & HCP65_SD_FLAG_INTERRUPT)
	{
		mbInterrupt = true;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Each byte stored to Write Data is two nybbles on DAT3-DAT0, high first.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::WriteStream(uint8 uiValue)
{
	if (!HasCard() || !mpsCard->bWritePending)
	{
		return;
	}
	if (muiNumWriteNybbles < HCP65_SD_WRITE_NYBBLES)
	{
		mauiWriteNybbles[muiNumWriteNybbles++] = (uint8)(uiValue >> 4);
	}
	if (muiNumWriteNybbles < HCP65_SD_WRITE_NYBBLES)
	{
		mauiWriteNybbles[muiNumWriteNybbles++] = (uint8)(uiValue & 0xF);
	}
	if (muiNumWriteNybbles == HCP65_SD_WRITE_NYBBLES)
	{
		FinishWrite();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Checks the start and end nybbles and each line's CRC16, writes the
// sector, and gives DAT0's CRC status (0, 010 accepted or 101 CRC error,
// 1) two clocks later, then its clocks of busy (0), in which it refuses to
// read or write.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::FinishWrite(void)
{
	uint32	i;
	uint64	uiSent;
	bool	bGood;
	uint8	auiSector[HCP65_SD_SECTOR_SIZE];

	for (i = 0; i < HCP65_SD_SECTOR_SIZE; i++)
	{
		auiSector[i] = (uint8)((mauiWriteNybbles[1 + i * 2] << 4) | mauiWriteNybbles[2 + i * 2]);
	}
	uiSent = 0;
	for (i = 0; i < 16; i++)
	{
		uiSent = (uiSent << 4) | mauiWriteNybbles[1 + HCP65_SD_SECTOR_SIZE * 2 + i];
	}
	bGood = (mauiWriteNybbles[0] == 0) && (mauiWriteNybbles[HCP65_SD_WRITE_NYBBLES - 1] == 0xF) && (LinesCRC16(auiSector, HCP65_SD_SECTOR_SIZE) == uiSent);

	if (bGood)
	{
		//A sector the drive won't take is answered as one with a CRC error: the driver sees the write fail.  So is one of
		//a run past the card's end, and CMD12's response has the error too.
		if (mpsCard->uiWriteSector >= mpsCard->uiNumSectors)
		{
			mpsCard->uiStatus |= HCP65_SD_OUT_OF_RANGE;
			bGood = false;
		}
		bGood = bGood && (mpsCard->pcDrive != NULL) && mpsCard->pcDrive->Write(mpsCard->uiWriteSector, auiSector);
		if (bGood)
		{
			muiSectorsWritten++;
			mpsCard->uiWriteSector++;
		}
	}
	mpsCard->bWriteFailed = !bGood;

	//Two clocks high (Ncrc), then the status token.
	mpsCard->uiNumDAT0Bits = 0;
	mpsCard->auiDAT0Bits[mpsCard->uiNumDAT0Bits++] = 1;
	mpsCard->auiDAT0Bits[mpsCard->uiNumDAT0Bits++] = 1;
	mpsCard->auiDAT0Bits[mpsCard->uiNumDAT0Bits++] = 0;
	mpsCard->auiDAT0Bits[mpsCard->uiNumDAT0Bits++] = bGood ? 0 : 1;
	mpsCard->auiDAT0Bits[mpsCard->uiNumDAT0Bits++] = bGood ? 1 : 0;
	mpsCard->auiDAT0Bits[mpsCard->uiNumDAT0Bits++] = bGood ? 0 : 1;
	mpsCard->auiDAT0Bits[mpsCard->uiNumDAT0Bits++] = 1;
	mpsCard->uiDAT0Sent = 0;
	StartProgramming();
}


//////////////////////////////////////////////////////////////////////////
//
// The card is busy: DAT0 is low for uiWriteBusy clocks.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::StartProgramming(void)
{
	muiNumWriteNybbles = 0;
	mpsCard->bWritePending = false;
	mpsCard->uiBusy = mpsCard->uiWriteBusy;
	mpsCard->eState = HSDCS_Programming;
	if (mpsCard->uiBusy == 0)
	{
		FinishProgramming();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The card isn't busy any more: it waits for a run's next block, unless it
// refused one, or for a command.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::FinishProgramming(void)
{
	mpsCard->bWritePending = mpsCard->bWriteMultiple && !mpsCard->bWriteFailed;
	mpsCard->eState = mpsCard->bWriteMultiple ? HSDCS_ReceivingData : HSDCS_Transfer;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::CatchUp(uint64 uiCycle)
{
	if (mbReading && (muiReadDone != HCP65_NEVER) && (uiCycle >= muiReadDone))
	{
		FinishRead();
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65SDCard::NextEvent(void)
{
	if (mbReading)
	{
		return muiReadDone;
	}
	return HCP65_NEVER;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65SDCard::IsInterrupting(void)
{
	return mbInterrupt;
}


//////////////////////////////////////////////////////////////////////////
//
// x^7 + x^3 + 1, over whole bytes.
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65SDCard::CRC7(uint8* puiData, uint32 uiLength)
{
	uint8	uiCRC;
	uint32	i;
	int		iBit;
	uint8	uiIn;

	uiCRC = 0;
	for (i = 0; i < uiLength; i++)
	{
		for (iBit = 7; iBit >= 0; iBit--)
		{
			uiIn = (uint8)(((puiData[i] >> iBit) & 1) ^ ((uiCRC >> 6) & 1));
			uiCRC = (uint8)((uiCRC << 1) & 0x7F);
			if (uiIn)
			{
				uiCRC ^= 0x09;
			}
		}
	}
	return uiCRC;
}


//////////////////////////////////////////////////////////////////////////
//
// The CRC16 (x^16 + x^12 + x^5 + 1, starting at 0) of each of the four DAT
// lines, over uiLength bytes sent as two nybbles each, high first.  The 16
// nybbles of the result, top first, are what the lines send after the
// data: bit 15 of the four CRCs, then bit 14, down to bit 0.
//
// Kept interleaved so, the four CRCs are one CRC of the bytes, with the
// polynomial x^64 + x^48 + x^20 + 1.  Its table's entry for a byte would be
// the byte itself at three places, so there is no table.
// TestHCP65SDCardCRC checks it against each line's CRC16 a bit at a time.
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65SDCard::LinesCRC16(uint8* puiData, uint32 uiLength)
{
	uint64	uiCRC;
	uint64	uiTop;
	uint32	i;

	uiCRC = 0;
	for (i = 0; i < uiLength; i++)
	{
		uiTop = (uiCRC >> 56) ^ puiData[i];
		uiCRC = (uiCRC << 8) ^ uiTop ^ (uiTop << 20) ^ (uiTop << 48);
	}
	return uiCRC;
}


//////////////////////////////////////////////////////////////////////////
//
// How many SD clocks iSocket's card is busy for after each block written
// to it from now on, for tests: a real card takes a time that varies, and
// the emulated one next to none.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65SDCard::SetWriteBusy(uint32 uiClocks, int iSocket)
{
	if ((iSocket >= 0) && (iSocket < HCP65_SD_NUM_SOCKETS))
	{
		masSockets[iSocket].uiWriteBusy = uiClocks;
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65SDCard::NumSectors(int iSocket)
{
	return ((iSocket >= 0) && (iSocket < HCP65_SD_NUM_SOCKETS)) ? masSockets[iSocket].uiNumSectors : 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65SDCard::NumSectorsRead(void) const
{
	return muiSectorsRead;
}


//////////////////////////////////////////////////////////////////////////
//
// Where in main memory (a physical address) the next block read's DMA
// writes: the address registers as the driver last set them, moved on past
// each block read since.  The board's registers are write only; a debugger
// or a test reads it here.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65SDCard::GetDMAAddress(void) const
{
	return muiAddress;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65SDCard::NumSectorsWritten(void) const
{
	return muiSectorsWritten;
}


//////////////////////////////////////////////////////////////////////////
//
// How many runs of blocks (CMD25) the cards have been sent.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65SDCard::NumWriteRuns(void) const
{
	return muiWriteRuns;
}
