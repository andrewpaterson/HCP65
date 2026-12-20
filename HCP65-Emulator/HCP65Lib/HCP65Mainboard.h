#ifndef __HCP65_MAINBOARD_H__
#define __HCP65_MAINBOARD_H__
#include "BaseLib/ArrayTemplate.h"
#include "BaseLib/ArrayChars.h"
#include "BaseLib/Chars.h"
#include "HCP65.h"
#include "HCP65ProcessorDevices.h"
#include "HCP65ClockDevice.h"


#define HCP65_MAINBOARD_XML_TAG			"Mainboard"
#define HCP65_MAINBOARD_PROCESSOR_TAG	"Processor"
#define HCP65_MAINBOARD_BOARD_TAG		"Board"
#define HCP65_MAINBOARD_CLOCK_TAG		"Clock"
#define HCP65_MAINBOARD_MAX_PROCESSORS	3			//The Full Mainboard's processor sockets.


class CMarkupTag;
class CXMLWriter;


//A board out of its socket.
struct SHCP65SpareBoard
{
	CHCP65Device*	pcBoard;
	const char*		szType;
};


typedef CArrayTemplate<SHCP65SpareBoard>	CArrayHCP65SpareBoards;


//Which mainboard the HCP65's boards are plugged into, which says which device sockets there are.
enum EHCP65Mainboard
{
	HMB_Unknown,
	HMB_Any,		//Board agnostic: one processor with every device socket, 2 to 7 and 16 to 19.
	HMB_Small,		//One processor; 1, 2 and 7 are on the board, leaving sockets 3 and 4 (32KB) and 16 to 19 (128KB).
	HMB_Full,		//Three processors: the first with sockets 3 to 6 and 16 to 19, the others 16 and 17.
};


//The boards plugged into an HCP65's device sockets, from an XML description:
//
//  <Mainboard Type="Small">				Small, Any or Full; Full may have Interleave="Instruction" or a burst in cycles.
//											ClockRate="Hz", optional: every processor's clock (else the HCP65's own,
//											HCP65_DEFAULT_CLOCK_RATE unless its Init was given another).
//    <Processor Index="0">					One per processor socket; Index defaults to 0.
//      <Board Socket="3" Type="SD Card Board">
//        <Card Socket="0" File="SDCard.img"/>		Up to four, sockets 0 to 3.
//      </Board>
//      <Board Socket="16" Type="Sound Board"/>
//    </Processor>
//    <Clock Start="2026-12-11T14:35:02" Battery="Flat"/>	Optional, Small and Full: the Clock Device's time (UTC).
//  </Mainboard>
//
//A Board's Type is the name in its device ROM; its other attributes are its own (CHCP65Device::LoadXML), with files
//relative to the description's directory.  A socket must be one the mainboard has, and a board needing a 128KB slot
//one of 16 to 19.  The Full Mainboard has processor sockets 0 to 2: processor 0 (MPU0)
//is always fitted, and processor 1 or 2 only if the description has its <Processor> tag (a processor board left out
//is simply not fitted).  MPU1's and MPU2's sockets have no window selects, so they refuse a board with a memory
//window (NeedsWindow: the Memory, Video and Coprocessor Boards).  MPU0's socket 6 on the Full Mainboard can't drive main
//memory, so it refuses a board that does (DrivesMainMemory: the SD Card, Graphics and Blitter Boards).  Socket 1 is the
//main memory channel (CHCP65MemoryChannel), but on the Full Mainboard only MPU0 has one (HasMemoryChannel): MPU1's
//and MPU2's socket 1 is empty.  The calls taking iProcessor default to processor 0.
//
//Mainboard Full's own boards, its Processor Full Device and Processor Small Devices (each processor's device 7), aren't
//in the description: the mainboard makes them, plugs them in with each processor's boards and links them (PlugIn),
//and gives each processor its identifier (NMI State's D6 and D7, the mainboard's straps).  The Clock Device (MPU0's
//device 2 on Mainboard Small and Full) is the same: the mainboard has it whatever its type, and plugs it in with MPU0's
//boards.  It starts at the <Clock> tag's Start (default the program's SetClockStart, else HCP65_CLOCK_DEFAULT_START),
//with a good battery unless Battery="Flat".
//
//SetType changes the mainboard (the Board Configuration dialog's choice) once every board is out of its socket: take
//them out with ChangeBoards, and the processor devices out of each processor's device 7 and the Clock Device out of
//MPU0's device 2, first.
//
//The mainboard makes and owns the boards: Kill them after the HCP65 they are plugged into.  A subclass can make more
//kinds of board (a test's own) by overriding CreateBoard.
//
//ChangeBoards changes which boards are in the sockets, and is only for the moment of a system reset: reset the HCP65
//straight after it.  A board taken out is kept as it is, with its memory and cards, and is what goes in next when a
//board of its Type is asked for; a new board is only made when there is none.  Write saves the description, without
//the boards that are out, and without --card's image.  It keeps the comments before <Mainboard> that Read read, and
//indents with tabs, as the descriptions are written by hand too.
class CHCP65Mainboard
{
protected:
	EHCP65Mainboard	meType;
	CHCP65Device*	maapcBoards[HCP65_MAINBOARD_MAX_PROCESSORS][HCP65_NUM_DEVICE_SLOTS];	//Each processor's sockets, NULL where empty.
	const char*		maaszTypes[HCP65_MAINBOARD_MAX_PROCESSORS][HCP65_NUM_DEVICE_SLOTS];	//Each board's Type.
	bool			mabFitted[HCP65_MAINBOARD_MAX_PROCESSORS];	//Which processor sockets have a processor board.
	uint64			muiBurst;								//Interleave's: the machine's burst, 0 for its own.
	uint32			muiClockRate;							//ClockRate's: the processors' clock in Hz, 0 for the HCP65's own.
	CHCP65ProcessorFullDevice*	mpcFullDevice;					//Mainboard Full's, NULL on the others.
	CHCP65ProcessorSmallDevice*	mapcSmallDevices[HCP65_MAINBOARD_MAX_PROCESSORS];	//MPU1's and MPU2's.
	CHCP65ClockDevice*	mpcClockDevice;							//Plugged in on Small and Full only.
	int64			miClockDefault;							//SetClockStart's: the clock's start without a <Clock> tag.
	int64			miClockStart;							//The <Clock> tag's Start.
	bool			mbClockDescribed;						//The description has a <Clock> tag.
	bool			mbClockFlat;							//Its Battery is Flat.
	CArrayHCP65SpareBoards	masSpares;						//The boards taken out.
	CChars			mszCard;								//SetCard's, put in the first SD Card Board.
	CArrayChars		maszComments;							//Before <Mainboard> in the description read, for Write.

public:
	void			Init(void);
	void			Kill(void);

	void			SetCard(const char* szImageFilename);
	bool			Read(const char* szFilename, CChars* pszError);
	bool			LoadXML(CMarkupTag* pcTag, const char* szDirectory, CChars* pszError);
	bool			Write(const char* szFilename, CChars* pszError);
	void			SaveXML(CXMLWriter* pcWriter);
	bool			PlugIn(CHCP65* pcHCP65, int iProcessor = 0);
	bool			ChangeBoards(CHCP65* pcHCP65, const char** aszTypes, CChars* pszError, int iProcessor = 0);

	EHCP65Mainboard	GetType(void) const;
	bool			SetType(EHCP65Mainboard eType);
	uint64			GetBurst(void) const;
	void			SetBurst(uint64 uiBurst);
	uint32			GetClockRate(void) const;
	void			SetClockRate(uint32 uiClockRate);
	bool			IsFitted(int iProcessor) const;
	void			SetFitted(int iProcessor, bool bFitted);
	CHCP65Device*	GetBoard(int iSocket, int iProcessor = 0);
	const char*		GetBoardType(int iSocket, int iProcessor = 0);
	CHCP65Device*	FindBoard(const char* szType);
	CHCP65Device*	GetProcessorDevice(int iProcessor);
	CHCP65ClockDevice*	GetClockDevice(void);
	bool			HasClockDevice(void) const;
	void			SetClockStart(int64 iTime);
	bool			CanHold(int iSocket, const char* szType, int iProcessor = 0);

	static int		NumProcessors(EHCP65Mainboard eType);
	static bool		HasSocket(EHCP65Mainboard eType, int iProcessor, int iSocket);
	static bool		HasMemoryChannel(EHCP65Mainboard eType, int iProcessor);
	static bool		NeedsWindow(const char* szType);
	static bool		CanDriveMainMemory(EHCP65Mainboard eType, int iProcessor, int iSocket);
	static bool		DrivesMainMemory(CHCP65Device* pcBoard);
	static bool		Fits(EHCP65Mainboard eType, int iProcessor, int iSocket, const char* szType);
	static uint32	GetSocketSize(int iSocket);
	static size		NumBoardTypes(void);
	static const char*	GetBoardTypeName(size uiIndex);

protected:
	bool			LoadProcessor(CMarkupTag* pcTag, const char* szDirectory, bool* pbSeen, CChars* pszError);
	bool			LoadBoard(CMarkupTag* pcTag, int iProcessor, const char* szDirectory, CChars* pszError);
	bool			LoadClock(CMarkupTag* pcTag, CChars* pszError);
	void			StartClock(void);
	bool			PlugInBoard(CHCP65* pcHCP65, int iProcessor, int iSocket, const char* szType);
	void			TakeOutBoard(CHCP65* pcHCP65, int iProcessor, int iSocket);
	bool			IsProcessor(int iProcessor) const;
	void			MakeProcessorDevices(void);
	virtual CHCP65Device*	CreateBoard(const char* szType, const char** pszType);
};


bool HCP65XMLError(CChars* pszError, CMarkupTag* pcTag, const char* szMessage, const char* szDetail);
bool HCP65XMLNumber(CMarkupTag* pcTag, const char* szName, bool bRequired, uint32 uiMax, uint32 uiDefault, uint32* puiValue, CChars* pszError);


#endif // __HCP65_MAINBOARD_H__
