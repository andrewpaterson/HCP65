#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BaseLib/StringHelper.h"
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
#include "HCP65Machine.h"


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
	memset(maapcBoards, 0, sizeof(maapcBoards));
	memset(maaszTypes, 0, sizeof(maaszTypes));
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		mabFitted[i] = false;
		mapcSmallDevices[i] = NULL;
	}
	mpcFullDevice = NULL;
	mpcClockDevice = NewMalloc<CHCP65ClockDevice>();
	mpcClockDevice->Init();
	miClockDefault = HCP65_CLOCK_DEFAULT_START;
	miClockStart = HCP65_CLOCK_DEFAULT_START;
	mbClockDescribed = false;
	mbClockFlat = false;
	muiBurst = 0;
	muiClockRate = 0;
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
	int		iProcessor;
	size	uiSpare;

	for (iProcessor = 0; iProcessor < HCP65_MAINBOARD_MAX_PROCESSORS; iProcessor++)
	{
		for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
		{
			SafeKill(maapcBoards[iProcessor][i]);
			maaszTypes[iProcessor][i] = NULL;
		}
		SafeKill(mapcSmallDevices[iProcessor]);
	}
	SafeKill(mpcFullDevice);
	SafeKill(mpcClockDevice);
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
	uint32			uiBurst;
	uint32			uiClockRate;

	if (StringCompare(pcTag->GetName(), HCP65_MAINBOARD_XML_TAG) != 0)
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
		if (StringCompare(szType, gaszHCP65MainboardTypes[i]) == 0)
		{
			meType = (EHCP65Mainboard)(HMB_Any + i);
		}
	}
	if (meType == HMB_Unknown)
	{
		return HCP65XMLError(pszError, pcTag, "Type must be Any, Small or Full, not ", szType);
	}
	muiClockRate = 0;
	if (pcTag->GetStringAttribute("ClockRate"))
	{
		if (!HCP65XMLNumber(pcTag, "ClockRate", true, 0xFFFFFFFF, 0, &uiClockRate, pszError))
		{
			return false;
		}
		if (uiClockRate == 0)
		{
			return HCP65XMLError(pszError, pcTag, "Bad number in ", "ClockRate");
		}
		muiClockRate = uiClockRate;
	}
	muiBurst = 0;
	szType = pcTag->GetStringAttribute("Interleave");
	if (szType)
	{
		if (meType != HMB_Full)
		{
			return HCP65XMLError(pszError, pcTag, "Only the Full Mainboard has processors to interleave", NULL);
		}
		if (StringCompare(szType, "Instruction") == 0)
		{
			muiBurst = HCP65_MACHINE_INSTRUCTION;
		}
		else if (!HCP65XMLNumber(pcTag, "Interleave", true, 1000000, 0, &uiBurst, pszError) || (uiBurst == 0))
		{
			return HCP65XMLError(pszError, pcTag, "Interleave must be Instruction or a burst of cycles, not ", szType);
		}
		else
		{
			muiBurst = uiBurst;
		}
	}
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		abSeen[i] = false;
		mabFitted[i] = (i == 0);
	}
	mbClockDescribed = false;
	mbClockFlat = false;
	for (pcProcessor = pcTag->GetTag(&sIterator); pcProcessor; pcProcessor = pcTag->GetNextTag(&sIterator))
	{
		if (StringCompare(pcProcessor->GetName(), HCP65_MAINBOARD_CLOCK_TAG) == 0)
		{
			if (!LoadClock(pcProcessor, pszError))
			{
				return false;
			}
		}
		else if (!LoadProcessor(pcProcessor, szDirectory, abSeen, pszError))
		{
			return false;
		}
	}
	if (meType == HMB_Full)
	{
		MakeProcessorDevices();
	}
	StartClock();
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Mainboard Full's Processor Full Device and Processor Small Devices.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Mainboard::MakeProcessorDevices(void)
{
	int		i;

	if (mpcFullDevice == NULL)
	{
		mpcFullDevice = NewMalloc<CHCP65ProcessorFullDevice>();
		mpcFullDevice->Init();
	}
	for (i = 1; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		if (mapcSmallDevices[i] == NULL)
		{
			mapcSmallDevices[i] = NewMalloc<CHCP65ProcessorSmallDevice>();
			mapcSmallDevices[i]->Init();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The mainboard's own board in processor iProcessor's device 7: Mainboard
// Full's Processor Full Device (MPU0) or a Processor Small Device; NULL on
// the other mainboards.
//
//////////////////////////////////////////////////////////////////////////
CHCP65Device* CHCP65Mainboard::GetProcessorDevice(int iProcessor)
{
	if (!IsProcessor(iProcessor) || (mpcFullDevice == NULL))
	{
		return NULL;
	}
	if (iProcessor == 0)
	{
		return mpcFullDevice;
	}
	return mapcSmallDevices[iProcessor];
}


//////////////////////////////////////////////////////////////////////////
//
// The <Clock> tag: Start, a UTC date and time as 2026-12-11T14:35:02, and
// Battery, Good (the default) or Flat.  Only Small and Full have the
// Clock Device.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::LoadClock(CMarkupTag* pcTag, CChars* pszError)
{
	char*	szStart;
	char*	szBattery;
	int		iYear;
	int		iMonth;
	int		iDay;
	int		iHour;
	int		iMinute;
	int		iSecond;
	char	cEnd;

	if ((meType != HMB_Small) && (meType != HMB_Full))
	{
		return HCP65XMLError(pszError, pcTag, "Only the Small and Full Mainboards have the Clock Device", NULL);
	}
	if (mbClockDescribed)
	{
		return HCP65XMLError(pszError, pcTag, "The clock is described twice", NULL);
	}
	mbClockDescribed = true;
	miClockStart = miClockDefault;
	szStart = pcTag->GetStringAttribute("Start");
	if (szStart)
	{
		if ((sscanf(szStart, "%d-%d-%dT%d:%d:%d%c", &iYear, &iMonth, &iDay, &iHour, &iMinute, &iSecond, &cEnd) != 6) ||
			(iYear < 1) || (iYear > 9999) || (iMonth < 1) || (iMonth > 12) || (iDay < 1) || (iDay > CHCP65ClockDevice::DaysInMonth(iYear, iMonth)) ||
			(iHour < 0) || (iHour > 23) || (iMinute < 0) || (iMinute > 59) || (iSecond < 0) || (iSecond > 59))
		{
			return HCP65XMLError(pszError, pcTag, "Start must be a date and time as 2026-12-11T14:35:02, not ", szStart);
		}
		miClockStart = CHCP65ClockDevice::TimeFromCivil(iYear, iMonth, iDay, iHour, iMinute, iSecond);
	}
	szBattery = pcTag->GetStringAttribute("Battery");
	if (szBattery)
	{
		if (StringCompare(szBattery, "Flat") == 0)
		{
			mbClockFlat = true;
		}
		else if (StringCompare(szBattery, "Good") != 0)
		{
			return HCP65XMLError(pszError, pcTag, "Battery must be Good or Flat, not ", szBattery);
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The clock as the description, or the program, says it starts.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Mainboard::StartClock(void)
{
	if (mbClockDescribed)
	{
		mpcClockDevice->SetTime(miClockStart, !mbClockFlat);
	}
	else
	{
		mpcClockDevice->SetTime(miClockDefault, true);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Where the clock starts when the description doesn't say: the emulator
// app gives the host's time, the tests leave HCP65_CLOCK_DEFAULT_START.
// A clock already described keeps its start.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Mainboard::SetClockStart(int64 iTime)
{
	miClockDefault = iTime;
	if (!mbClockDescribed)
	{
		mpcClockDevice->SetTime(iTime, true);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The Clock Device, whatever the mainboard (only Small and Full plug it
// in: HasClockDevice).
//
//////////////////////////////////////////////////////////////////////////
CHCP65ClockDevice* CHCP65Mainboard::GetClockDevice(void)
{
	return mpcClockDevice;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::HasClockDevice(void) const
{
	return (meType == HMB_Small) || (meType == HMB_Full);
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

	if (StringCompare(pcTag->GetName(), HCP65_MAINBOARD_PROCESSOR_TAG) != 0)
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
	mabFitted[uiIndex] = true;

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

	if (StringCompare(pcTag->GetName(), HCP65_MAINBOARD_BOARD_TAG) != 0)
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
	if (maapcBoards[iProcessor][uiSocket])
	{
		return HCP65XMLError(pszError, pcTag, "A board is in this socket already: ", maaszTypes[iProcessor][uiSocket]);
	}
	szType = pcTag->GetStringAttribute("Type");
	if (szType == NULL)
	{
		return HCP65XMLError(pszError, pcTag, "Missing Type", NULL);
	}
	if ((iProcessor != 0) && NeedsWindow(szType))
	{
		return HCP65XMLError(pszError, pcTag, "Only MPU0's sockets have memory windows, which this board needs: ", szType);
	}
	pcBoard = CreateBoard(szType, &szKnownType);
	if (pcBoard == NULL)
	{
		return HCP65XMLError(pszError, pcTag, "Unknown board Type: ", szType);
	}
	maapcBoards[iProcessor][uiSocket] = pcBoard;
	maaszTypes[iProcessor][uiSocket] = szKnownType;

	if (pcBoard->GetMinimumSlotSize() > GetSocketSize(uiSocket))
	{
		return HCP65XMLError(pszError, pcTag, "The board needs a 128KB socket (16 to 19): ", szType);
	}
	if (DrivesMainMemory(pcBoard) && !CanDriveMainMemory(meType, iProcessor, (int)uiSocket))
	{
		return HCP65XMLError(pszError, pcTag, "This socket can't drive main memory, which this board does: ", szType);
	}

	//--card's image goes in the first SD Card Board, in place of its Card.
	if (!mszCard.Empty() && (StringCompare(szKnownType, HCP65_SD_NAME) == 0) && (FindBoard(HCP65_SD_NAME) == pcBoard))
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
	int		iProcessor;
	int64	iSeconds;
	int64	iYear;
	int		iMonth;
	int		iDay;
	char	szStart[32];

	pcWriter->Begin(HCP65_MAINBOARD_XML_TAG);
	pcWriter->Attribute("Type", gaszHCP65MainboardTypes[meType - HMB_Any]);
	if (muiBurst == HCP65_MACHINE_INSTRUCTION)
	{
		pcWriter->Attribute("Interleave", "Instruction");
	}
	else if (muiBurst != 0)
	{
		pcWriter->Attribute("Interleave", (int32)muiBurst);
	}
	if (muiClockRate != 0)
	{
		pcWriter->Attribute("ClockRate", (int64)muiClockRate);
	}
	for (iProcessor = 0; iProcessor < NumProcessors(meType); iProcessor++)
	{
		if (!mabFitted[iProcessor])
		{
			continue;
		}
		pcWriter->Begin(HCP65_MAINBOARD_PROCESSOR_TAG);
		pcWriter->Attribute("Index", (int32)iProcessor);
		for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
		{
			if (maapcBoards[iProcessor][i])
			{
				pcWriter->Begin(HCP65_MAINBOARD_BOARD_TAG);
				pcWriter->Attribute("Socket", (int32)i);
				pcWriter->Attribute("Type", maaszTypes[iProcessor][i]);
				maapcBoards[iProcessor][i]->SaveXML(pcWriter);
				pcWriter->End();
			}
		}
		pcWriter->End();
	}
	if (mbClockDescribed && HasClockDevice())
	{
		pcWriter->Begin(HCP65_MAINBOARD_CLOCK_TAG);
		iSeconds = CHCP65ClockDevice::CivilFromTime(miClockStart, &iYear, &iMonth, &iDay);
		snprintf(szStart, sizeof(szStart), "%04d-%02d-%02dT%02d:%02d:%02d", (int)iYear, iMonth, iDay, (int)(iSeconds / 3600), (int)((iSeconds / 60) % 60), (int)(iSeconds % 60));
		pcWriter->Attribute("Start", szStart);
		if (mbClockFlat)
		{
			pcWriter->Attribute("Battery", "Flat");
		}
		pcWriter->End();
	}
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

	if (StringCompare(szType, HCP65_AUDIO_NAME) == 0)
	{
		pcAudio = NewMalloc<CHCP65Audio>();
		pcAudio->Init();
		*pszType = HCP65_AUDIO_NAME;
		return pcAudio;
	}
	if (StringCompare(szType, HCP65_SD_NAME) == 0)
	{
		pcSDCard = NewMalloc<CHCP65SDCard>();
		pcSDCard->Init();
		*pszType = HCP65_SD_NAME;
		return pcSDCard;
	}
	if (StringCompare(szType, HCP65_UART_NAME) == 0)
	{
		pcUART = NewMalloc<CHCP65UARTBoard>();
		pcUART->Init();
		*pszType = HCP65_UART_NAME;
		return pcUART;
	}
	if (StringCompare(szType, HCP65_MEMORY_BOARD_NAME) == 0)
	{
		pcMemory = NewMalloc<CHCP65MemoryBoard>();
		pcMemory->Init();
		*pszType = HCP65_MEMORY_BOARD_NAME;
		return pcMemory;
	}
	if (StringCompare(szType, HCP65_VIA_BOARD_NAME) == 0)
	{
		pcVIA = NewMalloc<CHCP65VIABoard>();
		pcVIA->Init();
		*pszType = HCP65_VIA_BOARD_NAME;
		return pcVIA;
	}
	if (StringCompare(szType, HCP65_PS2_BOARD_NAME) == 0)
	{
		pcPS2 = NewMalloc<CHCP65PS2Board>();
		pcPS2->Init();
		*pszType = HCP65_PS2_BOARD_NAME;
		return pcPS2;
	}
	if (StringCompare(szType, HCP65_VIDEO_BOARD_NAME) == 0)
	{
		pcVideo = NewMalloc<CHCP65VideoBoard>();
		pcVideo->Init();
		*pszType = HCP65_VIDEO_BOARD_NAME;
		return pcVideo;
	}
	if (StringCompare(szType, HCP65_BLITTER_NAME) == 0)
	{
		pcBlitter = NewMalloc<CHCP65BlitterBoard>();
		pcBlitter->Init();
		*pszType = HCP65_BLITTER_NAME;
		return pcBlitter;
	}
	if (StringCompare(szType, HCP65_GRAPHICS_NAME) == 0)
	{
		pcGraphics = NewMalloc<CHCP65GraphicsBoard>();
		pcGraphics->Init();
		*pszType = HCP65_GRAPHICS_NAME;
		return pcGraphics;
	}
	if (StringCompare(szType, HCP65_LCD_BOARD_NAME) == 0)
	{
		pcLCD = NewMalloc<CHCP65LCDBoard>();
		pcLCD->Init();
		*pszType = HCP65_LCD_BOARD_NAME;
		return pcLCD;
	}
	if (StringCompare(szType, HCP65_COPROCESSOR_BOARD_NAME) == 0)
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
bool CHCP65Mainboard::PlugIn(CHCP65* pcHCP65, int iProcessor)
{
	int		i;
	bool	bResult;

	if (!IsProcessor(iProcessor))
	{
		return false;
	}
	bResult = true;
	if (muiClockRate != 0)
	{
		pcHCP65->SetClockRate(muiClockRate);	//Before the boards, which may take it as they go in.
	}
	pcHCP65->SetMemoryChannel(HasMemoryChannel(meType, iProcessor));
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (maapcBoards[iProcessor][i])
		{
			bResult = pcHCP65->SetDevice(i, maapcBoards[iProcessor][i]) && bResult;
		}
	}
	if ((iProcessor == 0) && HasClockDevice())
	{
		bResult = pcHCP65->SetDevice(HCP65_CLOCK_DEVICE_SOCKET, mpcClockDevice) && bResult;
	}
	if (mpcFullDevice)
	{
		pcHCP65->GetRegisters()->SetMPUID((uint8)iProcessor);
		bResult = pcHCP65->SetDevice(HCP65_PROCESSOR_DEVICE_SOCKET, GetProcessorDevice(iProcessor)) && bResult;
		if (iProcessor != 0)
		{
			mpcFullDevice->SetProcessor(iProcessor, pcHCP65, mapcSmallDevices[iProcessor]);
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
bool CHCP65Mainboard::ChangeBoards(CHCP65* pcHCP65, const char** aszTypes, CChars* pszError, int iProcessor)
{
	int		i;
	bool	bResult;

	if (!IsProcessor(iProcessor))
	{
		pszError->Set("No such processor socket");
		return false;
	}
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (aszTypes[i] && !CanHold(i, aszTypes[i], iProcessor))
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
		if (maapcBoards[iProcessor][i] && (!aszTypes[i] || (StringCompare(aszTypes[i], maaszTypes[iProcessor][i]) != 0)))
		{
			TakeOutBoard(pcHCP65, iProcessor, i);
		}
	}

	bResult = true;
	for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
	{
		if (aszTypes[i] && !maapcBoards[iProcessor][i] && !PlugInBoard(pcHCP65, iProcessor, i, aszTypes[i]))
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
void CHCP65Mainboard::TakeOutBoard(CHCP65* pcHCP65, int iProcessor, int iSocket)
{
	SHCP65SpareBoard*	psSpare;

	pcHCP65->SetDevice(iSocket, NULL);
	psSpare = masSpares.Add();
	psSpare->pcBoard = maapcBoards[iProcessor][iSocket];
	psSpare->szType = maaszTypes[iProcessor][iSocket];
	maapcBoards[iProcessor][iSocket] = NULL;
	maaszTypes[iProcessor][iSocket] = NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// A board of szType into the empty iSocket: one that was taken out, or
// else a new one.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::PlugInBoard(CHCP65* pcHCP65, int iProcessor, int iSocket, const char* szType)
{
	CHCP65Device*	pcBoard;
	const char*		szKnownType;
	size			i;

	pcBoard = NULL;
	szKnownType = NULL;
	for (i = 0; i < masSpares.NumElements(); i++)
	{
		if (StringCompare(masSpares.Get(i)->szType, szType) == 0)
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

	maapcBoards[iProcessor][iSocket] = pcBoard;
	maaszTypes[iProcessor][iSocket] = szKnownType;
	return pcHCP65->SetDevice(iSocket, pcBoard);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether processor iProcessor's iSocket can hold a board of szType: the
// processor is fitted, the socket is one the mainboard has, big enough and
// able to drive main memory if the board does, and only MPU0's has the
// memory windows a board may need.  The board's size is its own
// (CHCP65Device::Init) and its ROM says whether it drives main memory, so
// one is made to ask it.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::CanHold(int iSocket, const char* szType, int iProcessor)
{
	if (!IsProcessor(iProcessor) || !mabFitted[iProcessor])
	{
		return false;
	}
	return Fits(meType, iProcessor, iSocket, szType);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a board of szType goes in processor iProcessor's iSocket on an
// eType mainboard, the processor fitted or not.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::Fits(EHCP65Mainboard eType, int iProcessor, int iSocket, const char* szType)
{
	CHCP65Mainboard	cMaker;
	CHCP65Device*	pcBoard;
	const char*		szKnownType;
	bool			bResult;

	if ((iProcessor < 0) || (iProcessor >= NumProcessors(eType)) || !HasSocket(eType, iProcessor, iSocket) || ((iProcessor != 0) && NeedsWindow(szType)))
	{
		return false;
	}
	cMaker.Init();
	pcBoard = cMaker.CreateBoard(szType, &szKnownType);
	cMaker.Kill();
	if (pcBoard == NULL)
	{
		return false;
	}
	bResult = (pcBoard->GetMinimumSlotSize() <= GetSocketSize(iSocket)) && (!DrivesMainMemory(pcBoard) || CanDriveMainMemory(eType, iProcessor, iSocket));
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
// The mainboard is eType, with MPU0 alone fitted, if no board is in a
// socket (see the class).  Mainboard Full's processor devices are made,
// or freed if it's another.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::SetType(EHCP65Mainboard eType)
{
	int		iProcessor;
	int		i;

	if ((eType != HMB_Any) && (eType != HMB_Small) && (eType != HMB_Full))
	{
		return false;
	}
	for (iProcessor = 0; iProcessor < HCP65_MAINBOARD_MAX_PROCESSORS; iProcessor++)
	{
		for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
		{
			if (maapcBoards[iProcessor][i])
			{
				return false;
			}
		}
	}
	meType = eType;
	for (iProcessor = 0; iProcessor < HCP65_MAINBOARD_MAX_PROCESSORS; iProcessor++)
	{
		mabFitted[iProcessor] = (iProcessor == 0);
	}
	if (eType == HMB_Full)
	{
		MakeProcessorDevices();
	}
	else
	{
		for (iProcessor = 0; iProcessor < HCP65_MAINBOARD_MAX_PROCESSORS; iProcessor++)
		{
			SafeKill(mapcSmallDevices[iProcessor]);
		}
		SafeKill(mpcFullDevice);
		muiBurst = 0;
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The burst the description's Interleave gives the machine
// (CHCP65Machine::SetBurst), 0 for the machine's own.
//
//////////////////////////////////////////////////////////////////////////
uint64 CHCP65Mainboard::GetBurst(void) const
{
	return muiBurst;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Mainboard::SetBurst(uint64 uiBurst)
{
	muiBurst = uiBurst;
}


//////////////////////////////////////////////////////////////////////////
//
// The description's ClockRate, in Hz: PlugIn gives it to each processor.
// 0 (no ClockRate) leaves each HCP65 its own.
//
//////////////////////////////////////////////////////////////////////////
uint32 CHCP65Mainboard::GetClockRate(void) const
{
	return muiClockRate;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Mainboard::SetClockRate(uint32 uiClockRate)
{
	muiClockRate = uiClockRate;
}


//////////////////////////////////////////////////////////////////////////
//
// The board in processor iProcessor's iSocket, or NULL.
//
//////////////////////////////////////////////////////////////////////////
CHCP65Device* CHCP65Mainboard::GetBoard(int iSocket, int iProcessor)
{
	if (!IsProcessor(iProcessor) || (iSocket < 0) || (iSocket >= HCP65_NUM_DEVICE_SLOTS))
	{
		return NULL;
	}
	return maapcBoards[iProcessor][iSocket];
}


//////////////////////////////////////////////////////////////////////////
//
// The Type of the board in iSocket (the name in its device ROM), or NULL.
//
//////////////////////////////////////////////////////////////////////////
const char* CHCP65Mainboard::GetBoardType(int iSocket, int iProcessor)
{
	if (!IsProcessor(iProcessor) || (iSocket < 0) || (iSocket >= HCP65_NUM_DEVICE_SLOTS))
	{
		return NULL;
	}
	return maaszTypes[iProcessor][iSocket];
}


//////////////////////////////////////////////////////////////////////////
//
// The board of szType in the lowest socket of the lowest processor, or
// NULL if there's none.  It is the class CreateBoard makes for szType.
//
//////////////////////////////////////////////////////////////////////////
CHCP65Device* CHCP65Mainboard::FindBoard(const char* szType)
{
	int		i;
	int		iProcessor;

	for (iProcessor = 0; iProcessor < HCP65_MAINBOARD_MAX_PROCESSORS; iProcessor++)
	{
		for (i = 0; i < HCP65_NUM_DEVICE_SLOTS; i++)
		{
			if (maaszTypes[iProcessor][i] && (StringCompare(maaszTypes[iProcessor][i], szType) == 0))
			{
				return maapcBoards[iProcessor][i];
			}
		}
	}
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether processor socket iProcessor has a processor board: MPU0 always,
// MPU1 and MPU2 of the Full Mainboard if its description had them.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::IsFitted(int iProcessor) const
{
	return IsProcessor(iProcessor) && (iProcessor < NumProcessors(meType)) && mabFitted[iProcessor];
}


//////////////////////////////////////////////////////////////////////////
//
// A processor board put in or taken out of processor socket iProcessor, 1
// or 2 (MPU0's is always there).  Take its boards out first
// (ChangeBoards); one with boards stays fitted.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65Mainboard::SetFitted(int iProcessor, bool bFitted)
{
	int		i;

	if ((iProcessor < 1) || (iProcessor >= NumProcessors(meType)))
	{
		return;
	}
	for (i = 0; !bFitted && (i < HCP65_NUM_DEVICE_SLOTS); i++)
	{
		if (maapcBoards[iProcessor][i])
		{
			return;
		}
	}
	mabFitted[iProcessor] = bFitted;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether iProcessor names a processor socket of any mainboard.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::IsProcessor(int iProcessor) const
{
	return (iProcessor >= 0) && (iProcessor < HCP65_MAINBOARD_MAX_PROCESSORS);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a board of szType needs the window selects only MPU0's sockets
// have: it gives main memory a window.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::NeedsWindow(const char* szType)
{
	return (StringCompare(szType, HCP65_MEMORY_BOARD_NAME) == 0) || (StringCompare(szType, HCP65_VIDEO_BOARD_NAME) == 0) || (StringCompare(szType, HCP65_COPROCESSOR_BOARD_NAME) == 0);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a board in processor iProcessor's iSocket can drive main memory.
// The Full Mainboard's contention check (Main Memory Full Abort) has eight
// inputs, for MPU0 and seven of its sockets, so socket 6 has no ~Main, no
// ~Main Slot and no AM21 to AM23: it is for a memory board, and any other
// board that only answers works there.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::CanDriveMainMemory(EHCP65Mainboard eType, int iProcessor, int iSocket)
{
	return !((eType == HMB_Full) && (iProcessor == 0) && (iSocket == 6));
}


//////////////////////////////////////////////////////////////////////////
//
// Whether pcBoard reads and writes main memory itself, as its ROM says.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::DrivesMainMemory(CHCP65Device* pcBoard)
{
	return (pcBoard->Read(DEVICE_ROM_MAIN_BUS_OFFSET) & DEVICE_MAIN_BUS_MASTER) != 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether processor iProcessor of an eType mainboard has the main memory
// channel as its device 1.  Mainboard Full has one, B4 "(MPU0 Device 1)":
// MPU1 and MPU2 reach main memory through MPU0's sockets as it maps them.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65Mainboard::HasMemoryChannel(EHCP65Mainboard eType, int iProcessor)
{
	return (eType != HMB_Full) || (iProcessor == 0);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether processor iProcessor of an eType mainboard has device socket
// iSocket for a board.  0 is the processor board's registers and 1 the
// main memory channel (HasMemoryChannel), never a board's; the Small
// Mainboard has its status and clock devices in 2 and its processor reset
// device in 7, and nothing connects 5 and 6.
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
