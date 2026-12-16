#ifndef __HCP65_COPROCESSOR_BOARD_H__
#define __HCP65_COPROCESSOR_BOARD_H__
#include "BaseLib/PrimitiveTypes.h"


//The HCP65 Coprocessor Board (HCP65Lib/HCP65Coprocessor.h has the board) through its driver, \OS\Drivers\COPROC.DRV:
//open a coprocessor with KernalDeviceOpen(COPROCESSOR_BOARD_MANUFACTURER, COPROCESSOR_BOARD_NAME, board, coprocessor,
//&handle) (HCP65User.h).  Up to four W65C816s at 40MHz, each with 1MB of its own that only it sees while it runs.
//Each is a unit: the program that opens it, on whichever processor it runs, has it until it closes it or ends, when the
//driver holds it in reset.  A program that needs some, whichever they are, has them allocated (KernalDeviceAllocate):
//as many as it asks for, on any of the boards, or none.
#define COPROCESSOR_BOARD_MANUFACTURER	"HCP65"
#define COPROCESSOR_BOARD_NAME			"Coprocessor Board"

#define COPROCESSOR_BOARD_UNITS			4			//The units are the coprocessors fitted: 0 and 1 on Main, 2 and 3 on Additional.
#define COPROCESSOR_BOARD_MAX_BOARDS	2			//Coprocessor Boards the driver drives (CoprocessorPlan.txt Q13).
#define COPROCESSOR_MEMORY_SIZE			0x100000	//A coprocessor's memory; it sees it again every 16 banks.
#define COPROCESSOR_TOUCH_ADDRESS		0x0FFFFF	//Reading or writing it tells the main processor (INT n).

//KernalDeviceRead and KernalDeviceWrite: the offset is a coprocessor address, 0 to COPROCESSOR_MEMORY_SIZE - 1.  A
//running coprocessor's memory is its own, so they refuse (KERNAL_DEVICE_BAD_ARGUMENT) unless it is stopped or reset.

//KernalDeviceControl codes.  The value is unused but by LOAD's.
#define COPROCESSOR_BOARD_RESET			0	//Stopped, held in reset, its memory the driver's: ready to be loaded.
#define COPROCESSOR_BOARD_RUN			1	//Its memory given back, then out of reset (from its reset vector) or going on.
#define COPROCESSOR_BOARD_STOP			2	//Its clock stopped, then its memory the driver's: read and write it, then Run.
#define COPROCESSOR_BOARD_STATE			3	//The result is COPROCESSOR_STATE_*.
#define COPROCESSOR_BOARD_LOAD			4	//The value is a path's address: the coprocessor is reset and the coprocessor
											//program there (a .cop, CoprocessorPlan.txt C5) is loaded into its memory,
											//its bss cleared.  The result is its job block's address (the header's
											//uiJob).  KERNAL_DEVICE_NOT_FOUND if there is no such file,
											//KERNAL_DEVICE_BAD_ARGUMENT if it isn't a coprocessor program (no header, or
											//a section outside the coprocessor's memory), KERNAL_DEVICE_FAILED if it
											//can't be read.  Run it next.
#define COPROCESSOR_BOARD_MAP			5	//Its 1MB mapped into the process (CoprocessorPlan.txt B6): the result is the
											//process address of its address 0, so the program reads and writes its
											//memory in place through a pointer (address + a coprocessor address).
											//Only while stopped (KERNAL_DEVICE_IN_USE while it runs); RUN is refused
											//(KERNAL_DEVICE_IN_USE) until UNMAP or Close.  KERNAL_DEVICE_FAILED if the
											//process has no 16 unmapped banks of its heap's room left.
#define COPROCESSOR_BOARD_UNMAP			6	//MAP's mapping taken out of the process.
#define COPROCESSOR_BOARD_PATH_LENGTH	128			//LOAD's path, with its 0.

#define COPROCESSOR_STATE_RUNNING		0x01
#define COPROCESSOR_STATE_RESET			0x02	//Held in reset.
#define COPROCESSOR_STATE_TOUCHED		0x04	//It touched COPROCESSOR_TOUCH_ADDRESS since it was last run or waited for.

//KernalDeviceWait (the value is unused) waits until the coprocessor touches COPROCESSOR_TOUCH_ADDRESS, or has since it
//was last run or waited for, for at most the ticks given (KERNAL_DEVICE_TIMEOUT if it didn't).

//The board's registers ($400 in its slot, repeated every 32 bytes), which only the driver writes.
#define COPROCESSOR_BOARD_CLEAR_INTERRUPT	0		//Write.
#define COPROCESSOR_BOARD_FLAGS				2		//Read and write.
#define COPROCESSOR_BOARD_REGISTER			3		//Read and write.
#define COPROCESSOR_BOARD_STATE_LOW			4		//Read: INT0-INT3.  Write: Clear 0 (Clear n is 4 + n).
#define COPROCESSOR_BOARD_STATE_HIGH		5		//Read: Q0-Q3, the coprocessors fitted.
#define COPROCESSOR_BOARD_CLEAR				4		//Write: Clear n, at 4 + n, clears INT n.

#define COPROCESSOR_BOARD_FLAG_RESETS		0x0F	//Fn written 0 holds coprocessor n in reset.
#define COPROCESSOR_BOARD_FLAG_ENABLE		0x40
#define COPROCESSOR_BOARD_FLAG_INTERRUPT	0x80	//Write: interrupt enable.  Read: interrupting.
#define COPROCESSOR_BOARD_ACCESS			0x01	//Register bit n: CAccess n, its memory on the main bus.
#define COPROCESSOR_BOARD_RUN_STOPPED		0x10	//Register bit 4 + n: CRun n, its clock stopped.

//A coprocessor program's header (CoprocLib's CoprocVectors.asm), at COPROCESSOR_HEADER_ADDRESS in its memory: what the
//host reads of a program it has loaded or stopped.
#define COPROCESSOR_HEADER_ADDRESS		0x00FFC0
#define COPROCESSOR_HEADER_MAGIC		0x31506F43	//"CoP1".

struct SCoprocessorHeader
{
	uint32		uiMagic;		//+0  COPROCESSOR_HEADER_MAGIC.
	uint32		uiJob;			//+4  The program's job block (CoprocJob), 0 if it has none.
	uint16		uiFlags;		//+8  COPROCESSOR_FLAG_*.
	uint16		uiState;		//+10 COPROCESSOR_PROGRAM_*, which the program writes.
	uint16		uiCode;			//+12 main's result once exited; the vector (COPROCESSOR_TRAP_*) once trapped.
	uint16		uiReserved;		//+14
};

#define COPROCESSOR_PROGRAM_LOADED		0	//As loaded: it hasn't started.
#define COPROCESSOR_PROGRAM_STARTED		1	//Its start up has run and main has been called.  It touched the address
												//once then: the host waits for that before it writes the first job.
#define COPROCESSOR_PROGRAM_EXITED		2	//main returned, or exit or _Exit was called: uiCode is the result.
#define COPROCESSOR_FLAG_MATH_TABLES	0x0001	//It uses the maths tables (CoprocLib's CoprocMathTables.asm, CoprocessorPlan.txt
												//C4): loading it copies them to COPROCESSOR_TABLES_ADDRESS, where it reaches
												//them at the host's addresses ($FB0000 and $FD0000, its memory mirrored), and
												//its code, data and heap end below them.
#define COPROCESSOR_TABLES_ADDRESS		0x0B0000	//MathMult (128KB), then MathInvertHigh (128KB) at $0D0000.
#define COPROCESSOR_TABLES_SIZE			0x040000

#define COPROCESSOR_PROGRAM_TRAPPED		3	//It took an interrupt it has no handler for: uiCode says which.

#define COPROCESSOR_TRAP_COP			1
#define COPROCESSOR_TRAP_BRK			2
#define COPROCESSOR_TRAP_ABORT			3
#define COPROCESSOR_TRAP_NMI			4
#define COPROCESSOR_TRAP_IRQ			5


//The job block (CoprocessorPlan.txt C6): a global of the program's, extern "C" CoprocJob, whose address the header has.
//Its layout is a struct in a header the coprocessor program and its host both include (the same compiler lays it out
//the same on both sides), which starts with SCoprocJobHeader.  The host checks the program it loaded is the one it
//was built against: the same ID, version and size.  A job: the host, with the coprocessor stopped, writes the inputs,
//the command and status COPROCESSOR_JOB_BUSY and runs it; the program's loop (CoprocLib's CoprocWaitForJob) sees the
//status, does the command, sets DONE or FAILED with an error (CoprocFinishJob) and touches; the host waits, stops it
//and reads the results.  A program that exits or traps while a job is busy fails it with COPROCESSOR_JOB_EXITED or
//COPROCESSOR_JOB_TRAPPED, which is what abort and a failed assert do (Q4).
struct SCoprocJobHeader
{
	uint32			uiID;			//+0  The program's, a constant of the shared header (four characters, say).
	uint16			uiVersion;		//+4  The job block's layout version, another.
	uint16			uiReserved;		//+6
	uint32			uiSize;			//+8  sizeof the job block.
	volatile uint16	uiCommand;		//+12 Which job: the program's own codes.
	volatile uint16	uiStatus;		//+14 COPROCESSOR_JOB_*.
	volatile uint16	uiError;		//+16 Why it failed: the program's own codes, or COPROCESSOR_JOB_EXITED or _TRAPPED.
	uint16			uiReserved2;	//+18
};

#define COPROCESSOR_JOB_IDLE			0
#define COPROCESSOR_JOB_BUSY			1	//Written by the host: the program does uiCommand.
#define COPROCESSOR_JOB_DONE			2
#define COPROCESSOR_JOB_FAILED			3

#define COPROCESSOR_JOB_EXITED			0xFFFE	//uiError: the program ended (main returned, exit, abort, assert); the
												//program header's uiCode is its result.
#define COPROCESSOR_JOB_TRAPPED			0xFFFF	//uiError: it took an interrupt it has no handler for (uiCode says which).


//A pointer into a coprocessor's memory, for a shared header's structs (CoprocessorPlan.txt C6d): on the coprocessor
//(__HCP65_COPROCESSOR__) a T*, used as one; on the host a coprocessor address, 4 bytes either way so the struct is laid
//out the same, which only CCoprocessor's Read and Write (and so the driver) take.
#if defined(__HCP65_COPROCESSOR__)
template<class T>
class TCoprocPointer
{
protected:
	T*		mpt;

public:
	void	Set(T* pt) { mpt = pt; }
	T*		Get(void) const { return mpt; }
	T*		operator->(void) const { return mpt; }
	T&		operator*(void) const { return *mpt; }
	T&		operator[](int i) const { return mpt[i]; }
};
#else
template<class T>
class TCoprocPointer
{
protected:
	uint32	muiAddress;

public:
	void	SetAddress(uint32 uiAddress) { muiAddress = uiAddress; }
	uint32	GetAddress(void) const { return muiAddress; }
	uint32	GetAddress(uint32 uiIndex) const { return muiAddress + uiIndex * (uint32)sizeof(T); }
	bool	IsNull(void) const { return muiAddress == 0; }
};
#endif


//CCoprocessor's results beyond KernalDevice*'s (KERNAL_DEVICE_*, HCP65User.h).
#define COPROCESSOR_WRONG_PROGRAM		0x80	//Load: the job block's ID, version or size aren't the ones asked for.
#define COPROCESSOR_NOT_STARTED			0x81	//Load: it didn't tell it was ready (it exited or trapped starting).
#define COPROCESSOR_JOB_FAILED_RESULT	0x82	//Finish: the job failed; GetError says why.


//A coprocessor program run from a host program (UserLib/UserCoprocessor.cpp, over COPROC.DRV's device calls): Allocate
//as many coprocessors as it needs (KERNAL_DEVICE_IN_USE if that many aren't free, and it has none), or Open one in
//particular, Load a .cop onto it (it is started and runs to its job loop, and its job block is checked against the
//shared header's ID, version and size), then for each job Write its inputs into the job block (GetJob is its address
//in the coprocessor's memory), Start(command), Finish(ticks) and Read the results.  The coprocessor is stopped between
//jobs, so its memory is the host's to read and write: through Read and Write, or in place once Map has mapped it into
//the host (Unmap before the next Start).  Close resets it.
class CCoprocessor
{
protected:
	uint16	muiHandle;
	uint32	muiJob;
	uint16	muiError;
	bool	mbOpen;

public:
	void	Init(void);
	void	Kill(void);

	static uint16	Allocate(CCoprocessor* pacCoprocessors, uint16 uiCount);
	uint16	Open(uint16 uiBoard, uint16 uiCoprocessor);
	uint16	Close(void);
	uint16	Load(const char* szPath, uint32 uiID, uint16 uiVersion, uint32 uiSize, uint16 uiTicks);

	uint16	Write(uint32 uiAddress, const void* pvSource, uint32 uiLength);
	uint16	Read(uint32 uiAddress, void* pvDest, uint32 uiLength);
	uint16	WriteJob(uint32 uiOffset, const void* pvSource, uint32 uiLength);
	uint16	ReadJob(uint32 uiOffset, void* pvDest, uint32 uiLength);
	uint16	Start(uint16 uiCommand);
	uint16	Finish(uint16 uiTicks);

	uint16	Run(void);
	uint16	Stop(void);
	uint16	Wait(uint16 uiTicks);
	uint16	State(uint16* puiState);
	uint16	Header(SCoprocessorHeader* psHeader);
	uint16	Map(uint32* puiAddress);
	uint16	Unmap(void);

	uint32	GetJob(void);
	uint16	GetError(void);
	uint16	GetHandle(void);
};


#endif // __HCP65_COPROCESSOR_BOARD_H__
