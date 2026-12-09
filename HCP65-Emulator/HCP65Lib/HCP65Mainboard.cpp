#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BaseLib/ConstructorCall.h"
#include "BaseLib/PointerFunctions.h"
#include "BaseLib/FileUtil.h"
#include "BaseLib/XMLFile.h"
#include "BaseLib/MarkupTag.h"
#include "BaseLib/XMLWriter.h"
#include "HCP65Audio.h"
#include "HCP65SDCard.h"
#include "HCP65UART.h"
#include "HCP65VIA.h"
#include "HCP65PS2.h"
#include "HCP65Video.h"
#include "HCP65Blitter.h"
#include "HCP65Graphics.h"
#include "HCP65LCD.h"
#include "HCP65MemoryBoard.h"
#include "HCP65Coprocessor.h"
#include "HCP65Mainboard.h"


//The mainboards' Type attributes, in EHCP65Mainboard order from HMB_Any.
static const char*	gaszHCP65MainboardTypes[] = { "Any", "Small", "Full" };

//The boards CreateBoard makes.
static const char*	gaszHCP65BoardTypes[] = { HCP65_SD_NAME, HCP65_UART_NAME, HCP65_AUDIO_NAME, HCP65_MEMORY_BOARD_NAME, HCP65_VIA_BOARD_NAME, HCP65_PS2_BOARD_NAME, HCP65_VIDEO_BOARD_NAME, HCP65_BLITTER_NAME, HCP65_GRAPHICS_NAME, HCP65_LCD_BOARD_NAME, HCP65_COPROCESSOR_BOARD_NAME };


//////////////////////////////////////////////////////////////////////////
//
// pszError is szMessage and szDetail, then pcTag and its line.  Always
// false.
//
//////////////////////////////////////////////////////////////////////////
bool HCP65XMLError(CChars* pszError, CMarkupTag* pcTag, const char* szMessage, const char* szDetail)
{
	char	szLine[96];

	pszError->Set(szMessage);
	if (szDetail)
	{
		pszError->Append(szDetail);
	}
	snprintf(szLine, sizeof(szLine), " (<%s> line %lld)", pcTag->GetName(), (long long)pcTag->GetLine() + 1);
	pszError->Append(szLine);
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The number in pcTag's szName attribute (decimal or 0x hexadecimal), up
// to uiMax; uiDefault if the attribute isn't there and isn't required.
//
//////////////////////////////////////////////////////////////////////////
bool HCP65XMLNumber(CMarkupTag* pcTag, const char* szName, bool bRequired, uint32 uiMax, uint32 uiDefault, uint32* puiValue, CChars* pszError)
{
	char*		szValue;
	char*		szEnd;
	long long	lli;

	szValue = pcTag->GetStringAttribute(szName);
	if (szValue == NULL)
	{
		if (bRequired)
		{
			return HCP65XMLError(pszError, pcTag, "Missing ", szName);
		}
		*puiValue = uiDefault;
		return true;
	}
	lli = strtoll(szValue, &szEnd, 0);
	if ((*szValue == '\0') || (*szEnd != '\0') || (lli < 0) || (lli > (long long)uiMax))
	{
		return HCP65XMLError(pszError, pcTag, "Bad number in ", szName);
	}
	*puiValue = (uint32)lli;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// No boards, and no mainboard until one is read.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Mainboard::Init(void)
{
	int		i;

	meType = HMB_Unknown;
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		mapcBoards[i] = NULL;
		maszTypes[i] = NULL;
	}
	masSpares.Init();
	mszCard.Init();
	maszComments.Init();
}


//////////////////////////////////////////////////////////////////////////
//
// Kills and frees the boards: the HCP65 they were plugged into must be
// killed first.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Mainboard::Kill(void)
{
	int		i;
	size	uiSpare;

	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		SafeKill(mapcBoards[i]);
		maszTypes[i] = NULL;
	}
	for (uiSpare = 0; uiSpare < masSpares.NumElements(); uiSpare++)
	{
		SafeKill(masSpares.Get(uiSpare)->pcBoard);
	}
	masSpares.Kill();
	mszCard.Kill();
	maszComments.Kill();
	meType = HMB_Unknown;
}


//////////////////////////////////////////////////////////////////////////
//
// The disk image the first SD Card Board gets in card socket 0 in place
// of its socket 0 <Card> (the emulator's --card).  Call it before reading.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Mainboard::SetCard(const char* szImageFilename)
{
	mszCard.Set(szImageFilename);
}


//////////////////////////////////////////////////////////////////////////
//
// The boards described by the XML file szFilename (see HCP65Mainboard.h),
// and the comments before them.  False, with pszError saying why, if it
// can't be read or is wrong.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::Read(const char* szFilename, CChars* pszError)
{
	CXMLFile	cFile;
	CFileUtil	cFileUtil;
	CChars		szName;
	CChars		szDirectory;
	CChars		szError;
	CMarkupTag*	pcRoot;
	bool		bResult;
	size		i;

	szName.Init();
	szDirectory.Init();
	cFileUtil.SplitPath(szFilename, &szName, &szDirectory);
	if (szDirectory.Empty())
	{
		szDirectory.Set(".");
	}

	cFile.Init();
	pcRoot = NULL;
	if (cFileUtil.Exists(szFilename) && cFile.Read(szName.Text(), szDirectory.Text()) && cFile.mcMarkup.mpcDoc)
	{
		pcRoot = cFile.mcMarkup.mpcDoc->GetRootTag();
	}
	if (!pcRoot)
	{
		pszError->Set("Could not read the mainboard description ");
		pszError->Append(szFilename);
		bResult = false;
	}
	else
	{
		maszComments.ReInit();
		for (i = 0; i < cFile.mcMarkup.mpcDoc->NumComments(); i++)
		{
			maszComments.Add(cFile.mcMarkup.mpcDoc->GetComment(i));
		}
		szError.Init();
		bResult = LoadXML(pcRoot, szDirectory.Text(), &szError);
		if (!bResult)
		{
			pszError->Set(szFilename);
			pszError->Append(": ");
			pszError->Append(szError.Text());
		}
		szError.Kill();
	}

	cFile.Kill();
	szDirectory.Kill();
	szName.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The boards from a <Mainboard> tag, whose files are relative to
// szDirectory.  False, with pszError saying why, if it's wrong.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::LoadXML(CMarkupTag* pcTag, const char* szDirectory, CChars* pszError)
{
	char*			szType;
	CMarkupTag*		pcProcessor;
	STagIterator	sIterator;
	bool			abSeen[HCP65_MAINBOARD_MAX_PROCESSORS];
	int				i;

	if (strcmp(pcTag->GetName(), HCP65_MAINBOARD_XML_TAG) != 0)
	{
		return HCP65XMLError(pszError, pcTag, "Expected <" HCP65_MAINBOARD_XML_TAG ">", NULL);
	}
	szType = pcTag->GetStringAttribute("Type");
	if (szType == NULL)
	{
		return HCP65XMLError(pszError, pcTag, "Missing Type", NULL);
	}
	meType = HMB_Unknown;
	for (i = 0; i < (int)(sizeof(gaszHCP65MainboardTypes) / sizeof(gaszHCP65MainboardTypes[0])); i++)
	{
		if (strcmp(szType, gaszHCP65MainboardTypes[i]) == 0)
		{
			meType = (EHCP65Mainboard)(HMB_Any + i);
		}
	}
	if (meType == HMB_Unknown)
	{
		return HCP65XMLError(pszError, pcTag, "Type must be Any, Small or Full, not ", szType);
	}
	if (meType == HMB_Full)
	{
		return HCP65XMLError(pszError, pcTag, "The Full Mainboard isn't emulated yet", NULL);
	}

	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		abSeen[i] = false;
	}
	for (pcProcessor = pcTag->GetTag(&sIterator); pcProcessor; pcProcessor = pcTag->GetNextTag(&sIterator))
	{
		if (!LoadProcessor(pcProcessor, szDirectory, abSeen, pszError))
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A <Processor> tag's boards.  pbSeen says which processors have had
// theirs.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::LoadProcessor(CMarkupTag* pcTag, const char* szDirectory, bool* pbSeen, CChars* pszError)
{
	uint32			uiIndex;
	CMarkupTag*		pcBoard;
	STagIterator	sIterator;

	if (strcmp(pcTag->GetName(), HCP65_MAINBOARD_PROCESSOR_TAG) != 0)
	{
		return HCP65XMLError(pszError, pcTag, "Expected <" HCP65_MAINBOARD_PROCESSOR_TAG ">", NULL);
	}
	if (!HCP65XMLNumber(pcTag, "Index", false, HCP65_MAINBOARD_MAX_PROCESSORS - 1, 0, &uiIndex, pszError))
	{
		return false;
	}
	if ((int)uiIndex >= NumProcessors(meType))
	{
		return HCP65XMLError(pszError, pcTag, "This mainboard has no such processor socket", NULL);
	}
	if (pbSeen[uiIndex])
	{
		return HCP65XMLError(pszError, pcTag, "The processor is described twice", NULL);
	}
	pbSeen[uiIndex] = true;

	for (pcBoard = pcTag->GetTag(&sIterator); pcBoard; pcBoard = pcTag->GetNextTag(&sIterator))
	{
		if (!LoadBoard(pcBoard, uiIndex, szDirectory, pszError))
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A <Board> tag: the board is made, set up from the tag, and kept for its
// socket.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::LoadBoard(CMarkupTag* pcTag, int iProcessor, const char* szDirectory, CChars* pszError)
{
	uint32			uiSocket;
	char*			szType;
	const char*		szKnownType;
	CHCP65Device*	pcBoard;

	if (strcmp(pcTag->GetName(), HCP65_MAINBOARD_BOARD_TAG) != 0)
	{
		return HCP65XMLError(pszError, pcTag, "Expected <" HCP65_MAINBOARD_BOARD_TAG ">", NULL);
	}
	if (!HCP65XMLNumber(pcTag, "Socket", true, HCP65_NUM_DEVICE_SLOTS - 1, 0, &uiSocket, pszError))
	{
		return false;
	}
	if (!HasSocket(meType, iProcessor, uiSocket))
	{
		return HCP65XMLError(pszError, pcTag, "This mainboard has no such device socket", NULL);
	}
	if (mapcBoards[uiSocket])
	{
		return HCP65XMLError(pszError, pcTag, "A board is in this socket already: ", maszTypes[uiSocket]);
	}
	szType = pcTag->GetStringAttribute("Type");
	if (szType == NULL)
	{
		return HCP65XMLError(pszError, pcTag, "Missing Type", NULL);
	}
	pcBoard = CreateBoard(szType, &szKnownType);
	if (pcBoard == NULL)
	{
		return HCP65XMLError(pszError, pcTag, "Unknown board Type: ", szType);
	}
	mapcBoards[uiSocket] = pcBoard;
	maszTypes[uiSocket] = szKnownType;

	if (pcBoard->GetMinimumSlotSize() > GetSocketSize(uiSocket))
	{
		return HCP65XMLError(pszError, pcTag, "The board needs a 128KB socket (16 to 19): ", szType);
	}

	//--card's image goes in the first SD Card Board, in place of its Card.
	if (!mszCard.Empty() && (strcmp(szKnownType, HCP65_SD_NAME) == 0) && (FindBoard(HCP65_SD_NAME) == pcBoard))
	{
		if (!((CHCP65SDCard*)pcBoard)->InsertCard(mszCard.Text(), false))
		{
			return HCP65XMLError(pszError, pcTag, "Could not insert the SD card ", mszCard.Text());
		}
	}
	return pcBoard->LoadXML(pcTag, szDirectory, pszError);
}


//////////////////////////////////////////////////////////////////////////
//
// The boards in their sockets as a description to szFilename, after the
// comments Read read, indented with tabs.  Its cards' files stay relative
// to where they were read from, so it should be the file that was read or
// one beside it.  False, with pszError saying why, if it can't be written.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::Write(const char* szFilename, CChars* pszError)
{
	CXMLWriter	cWriter;
	bool		bResult;
	size		i;

	cWriter.Init();
	cWriter.SetIndent("\t");
	for (i = 0; i < maszComments.NumElements(); i++)
	{
		cWriter.Comment(maszComments.GetText(i));
	}
	SaveXML(&cWriter);
	bResult = cWriter.Write(szFilename);
	cWriter.Kill();
	if (!bResult)
	{
		pszError->Set("Could not write the mainboard description ");
		pszError->Append(szFilename);
	}
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// What LoadXML reads.  Only one processor is emulated.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Mainboard::SaveXML(CXMLWriter* pcWriter)
{
	int		i;

	pcWriter->Begin(HCP65_MAINBOARD_XML_TAG);
	pcWriter->Attribute("Type", gaszHCP65MainboardTypes[meType - HMB_Any]);
	pcWriter->Begin(HCP65_MAINBOARD_PROCESSOR_TAG);
	pcWriter->Attribute("Index", (int32)0);
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (mapcBoards[i])
		{
			pcWriter->Begin(HCP65_MAINBOARD_BOARD_TAG);
			pcWriter->Attribute("Socket", (int32)i);
			pcWriter->Attribute("Type", maszTypes[i]);
			mapcBoards[i]->SaveXML(pcWriter);
			pcWriter->End();
		}
	}
	pcWriter->End();
	pcWriter->End();
}


//////////////////////////////////////////////////////////////////////////
//
// A new board whose device ROM names it szType (its Init'd), and the type's
// own name in pszType (a string that lasts as long as the mainboard); NULL
// if there's no such board.
//
//////////////////////////////////////////////////////////////////////////
CHCP65Device* CHCP65Mainboard::CreateBoard(const char* szType, const char** pszType)
{
	CHCP65Audio*		pcAudio;
	CHCP65SDCard*		pcSDCard;
	CHCP65UARTBoard*	pcUART;
	CHCP65MemoryBoard*	pcMemory;
	CHCP65VIABoard*		pcVIA;
	CHCP65PS2Board*		pcPS2;
	CHCP65VideoBoard*	pcVideo;
	CHCP65BlitterBoard*	pcBlitter;
	CHCP65GraphicsBoard*	pcGraphics;
	CHCP65LCDBoard*		pcLCD;
	CHCP65CoprocessorBoard*	pcCoprocessor;

	if (strcmp(szType, HCP65_AUDIO_NAME) == 0)
	{
		pcAudio = NewMalloc<CHCP65Audio>();
		pcAudio->Init();
		*pszType = HCP65_AUDIO_NAME;
		return pcAudio;
	}
	if (strcmp(szType, HCP65_SD_NAME) == 0)
	{
		pcSDCard = NewMalloc<CHCP65SDCard>();
		pcSDCard->Init();
		*pszType = HCP65_SD_NAME;
		return pcSDCard;
	}
	if (strcmp(szType, HCP65_UART_NAME) == 0)
	{
		pcUART = NewMalloc<CHCP65UARTBoard>();
		pcUART->Init();
		*pszType = HCP65_UART_NAME;
		return pcUART;
	}
	if (strcmp(szType, HCP65_MEMORY_BOARD_NAME) == 0)
	{
		pcMemory = NewMalloc<CHCP65MemoryBoard>();
		pcMemory->Init();
		*pszType = HCP65_MEMORY_BOARD_NAME;
		return pcMemory;
	}
	if (strcmp(szType, HCP65_VIA_BOARD_NAME) == 0)
	{
		pcVIA = NewMalloc<CHCP65VIABoard>();
		pcVIA->Init();
		*pszType = HCP65_VIA_BOARD_NAME;
		return pcVIA;
	}
	if (strcmp(szType, HCP65_PS2_BOARD_NAME) == 0)
	{
		pcPS2 = NewMalloc<CHCP65PS2Board>();
		pcPS2->Init();
		*pszType = HCP65_PS2_BOARD_NAME;
		return pcPS2;
	}
	if (strcmp(szType, HCP65_VIDEO_BOARD_NAME) == 0)
	{
		pcVideo = NewMalloc<CHCP65VideoBoard>();
		pcVideo->Init();
		*pszType = HCP65_VIDEO_BOARD_NAME;
		return pcVideo;
	}
	if (strcmp(szType, HCP65_BLITTER_NAME) == 0)
	{
		pcBlitter = NewMalloc<CHCP65BlitterBoard>();
		pcBlitter->Init();
		*pszType = HCP65_BLITTER_NAME;
		return pcBlitter;
	}
	if (strcmp(szType, HCP65_GRAPHICS_NAME) == 0)
	{
		pcGraphics = NewMalloc<CHCP65GraphicsBoard>();
		pcGraphics->Init();
		*pszType = HCP65_GRAPHICS_NAME;
		return pcGraphics;
	}
	if (strcmp(szType, HCP65_LCD_BOARD_NAME) == 0)
	{
		pcLCD = NewMalloc<CHCP65LCDBoard>();
		pcLCD->Init();
		*pszType = HCP65_LCD_BOARD_NAME;
		return pcLCD;
	}
	if (strcmp(szType, HCP65_COPROCESSOR_BOARD_NAME) == 0)
	{
		pcCoprocessor = NewMalloc<CHCP65CoprocessorBoard>();
		pcCoprocessor->Init();
		*pszType = HCP65_COPROCESSOR_BOARD_NAME;
		return pcCoprocessor;
	}
	*pszType = NULL;
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// Puts each board in its socket of pcHCP65.  False if one wouldn't go in
// (LoadXML has checked they all will).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::PlugIn(CHCP65* pcHCP65)
{
	int		i;
	bool	bResult;

	bResult = true;
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (mapcBoards[i])
		{
			bResult = pcHCP65->SetDevice(i, mapcBoards[i]) && bResult;
		}
	}
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Makes the sockets hold aszTypes (HCP65_NUM_DEVICE_SLOTS of them, NULL
// for empty).  If a type won't go in its socket nothing changes and it's
// false, with pszError saying why.  Every board leaving is out before any
// goes in, so one can move to another socket, or two swap, and keep what
// is on them.  A board that isn't changing isn't touched.  Reset the
// HCP65 straight after (see the class).
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::ChangeBoards(CHCP65* pcHCP65, const char** aszTypes, CChars* pszError)
{
	int		i;
	bool	bResult;

	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (aszTypes[i] && !CanHold(i, aszTypes[i]))
		{
			pszError->Set("Socket ");
			pszError->Append(i);
			pszError->Append(" can't hold a ");
			pszError->Append(aszTypes[i]);
			return false;
		}
	}

	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (mapcBoards[i] && (!aszTypes[i] || (strcmp(aszTypes[i], maszTypes[i]) != 0)))
		{
			TakeOutBoard(pcHCP65, i);
		}
	}

	bResult = true;
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (aszTypes[i] && !mapcBoards[i] && !PlugInBoard(pcHCP65, i, aszTypes[i]))
		{
			pszError->Set("Could not plug a ");
			pszError->Append(aszTypes[i]);
			pszError->Append(" into socket ");
			pszError->Append(i);
			bResult = false;
		}
	}
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The board in iSocket goes out, as it is, to be used again.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Mainboard::TakeOutBoard(CHCP65* pcHCP65, int iSocket)
{
	SHCP65SpareBoard*	psSpare;

	pcHCP65->SetDevice(iSocket, NULL);
	psSpare = masSpares.Add();
	psSpare->pcBoard = mapcBoards[iSocket];
	psSpare->szType = maszTypes[iSocket];
	mapcBoards[iSocket] = NULL;
	maszTypes[iSocket] = NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// A board of szType into the empty iSocket: one that was taken out, or
// else a new one.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::PlugInBoard(CHCP65* pcHCP65, int iSocket, const char* szType)
{
	CHCP65Device*	pcBoard;
	const char*		szKnownType;
	size			i;

	pcBoard = NULL;
	szKnownType = NULL;
	for (i = 0; i < masSpares.NumElements(); i++)
	{
		if (strcmp(masSpares.Get(i)->szType, szType) == 0)
		{
			pcBoard = masSpares.Get(i)->pcBoard;
			szKnownType = masSpares.Get(i)->szType;
			masSpares.RemoveAt(i);
			break;
		}
	}
	if (pcBoard == NULL)
	{
		pcBoard = CreateBoard(szType, &szKnownType);
		if (pcBoard == NULL)
		{
			return false;
		}
	}

	mapcBoards[iSocket] = pcBoard;
	maszTypes[iSocket] = szKnownType;
	return pcHCP65->SetDevice(iSocket, pcBoard);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the emulated processor's iSocket can hold a board of szType: it
// is one of the mainboard's sockets and big enough.  The board's size is
// its own (CHCP65Device::Init), so one is made to ask it.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::CanHold(int iSocket, const char* szType)
{
	CHCP65Device*	pcBoard;
	const char*		szKnownType;
	bool			bResult;

	if (!HasSocket(meType, 0, iSocket))
	{
		return false;
	}
	pcBoard = CreateBoard(szType, &szKnownType);
	if (pcBoard == NULL)
	{
		return false;
	}
	bResult = pcBoard->GetMinimumSlotSize() <= GetSocketSize(iSocket);
	SafeKill(pcBoard);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The boards there are, in the order to offer them.
//
//////////////////////////////////////////////////////////////////////////
size CHCP65Mainboard::NumBoardTypes(void)
{
	return sizeof(gaszHCP65BoardTypes) / sizeof(gaszHCP65BoardTypes[0]);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
const char* CHCP65Mainboard::GetBoardTypeName(size uiIndex)
{
	return gaszHCP65BoardTypes[uiIndex];
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
EHCP65Mainboard CHCP65Mainboard::GetType(void) const
{
	return meType;
}


//////////////////////////////////////////////////////////////////////////
//
// The board in the emulated processor's iSocket, or NULL.
//
//////////////////////////////////////////////////////////////////////////
CHCP65Device* CHCP65Mainboard::GetBoard(int iSocket)
{
	if ((iSocket < 0) || (iSocket >= HCP65_NUM_DEVICE_SLOTS))
	{
		return NULL;
	}
	return mapcBoards[iSocket];
}


//////////////////////////////////////////////////////////////////////////
//
// The Type of the board in iSocket (the name in its device ROM), or NULL.
//
//////////////////////////////////////////////////////////////////////////
const char* CHCP65Mainboard::GetBoardType(int iSocket)
{
	if ((iSocket < 0) || (iSocket >= HCP65_NUM_DEVICE_SLOTS))
	{
		return NULL;
	}
	return maszTypes[iSocket];
}


//////////////////////////////////////////////////////////////////////////
//
// The board of szType in the lowest socket, or NULL if there's none.  It
// is the class CreateBoard makes for szType.
//
//////////////////////////////////////////////////////////////////////////
CHCP65Device* CHCP65Mainboard::FindBoard(const char* szType)
{
	int		i;

	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (maszTypes[i] && (strcmp(maszTypes[i], szType) == 0))
		{
			return mapcBoards[i];
		}
	}
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether processor iProcessor of an eType mainboard has device socket
// iSocket for a board.  0 is the processor board's registers and 1 the
// main memory channel on every mainboard; the Small Mainboard has its
// status and clock devices in 2 and its processor reset device in 7, and
// nothing connects 5 and 6.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::HasSocket(EHCP65Mainboard eType, int iProcessor, int iSocket)
{
	switch (eType)
	{
	case HMB_Any:
		return (iProcessor == 0) && (((iSocket >= 2) && (iSocket <= 7)) || ((iSocket >= 16) && (iSocket <= 19)));
	case HMB_Small:
		return (iProcessor == 0) && ((iSocket == 3) || (iSocket == 4) || ((iSocket >= 16) && (iSocket <= 19)));
	case HMB_Full:
		if (iProcessor == 0)
		{
			return ((iSocket >= 3) && (iSocket <= 6)) || ((iSocket >= 16) && (iSocket <= 19));
		}
		return ((iProcessor == 1) || (iProcessor == 2)) && ((iSocket == 16) || (iSocket == 17));
	default:
		return false;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// How many processor sockets an eType mainboard has.
//
//////////////////////////////////////////////////////////////////////////
int CHCP65Mainboard::NumProcessors(EHCP65Mainboard eType)
{
	switch (eType)
	{
	case HMB_Any:
	case HMB_Small:
		return 1;
	case HMB_Full:
		return HCP65_MAINBOARD_MAX_PROCESSORS;
	default:
		return 0;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The size of device socket iSocket's slot.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65Mainboard::GetSocketSize(int iSocket)
{
	return (iSocket >= 16) ? HCP65_LARGE_SLOT_SIZE : HCP65_SMALL_SLOT_SIZE;
}
