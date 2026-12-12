#include "KernalDevices.h"
#include "KernalProcess.h"
#include "KernalProcessors.h"
#include "Kernal.h"
#include "KernalClock.h"


#define KERNAL_CLOCK_SLOT			2		//MPU0's device 2.
#define gpuiKernalClock				((volatile uint8*)KERNAL_CLOCK_ADDRESS)

//The registers a time call moves, in HCP65User.h's KERNAL_CLOCK_REGISTER_* order.
static const uint8	gauiKernalClockRegisters[KERNAL_CLOCK_NUM_REGISTERS] =
{
	KERNAL_CLOCK_SECONDS, KERNAL_CLOCK_MINUTES, KERNAL_CLOCK_HOURS, KERNAL_CLOCK_DAY,
	KERNAL_CLOCK_DAY_OF_WEEK, KERNAL_CLOCK_MONTH, KERNAL_CLOCK_YEAR, KERNAL_CLOCK_CENTURY
};

//The minutes local time is ahead of UTC (KernalSetZone).
static int16		giKernalClockZone;

//Libc65's time.cpp: the clock's registers as a time, 1980-01-01 00:00:00 (and not 0) if they aren't a date.
extern "C" uint16	__TimeFromRegisters(const uint8* puiRegisters, time_t* ptTime) noexcept;


//////////////////////////////////////////////////////////////////////////
//
// Finds the clock (MPU0 only, and only when the scan found nothing in
// device 2: an empty bus reads the registers' unused top bits as 1s),
// and puts it in 24 hour mode with no daylight saving and no interrupts.
// It is set if its battery is good (whether it holds a date is Libc65's
// to see).
//
//////////////////////////////////////////////////////////////////////////
void KernalClockInit(void)
{
	gsKernalStatus.uiClock = KERNAL_CLOCK_NONE;
	if ((KernalProcessorNumber() != 0) || (gasKernalDevices[KERNAL_CLOCK_SLOT].uiState != KERNAL_DEVICE_NONE))
	{
		return;
	}
	if ((gpuiKernalClock[KERNAL_CLOCK_FLAGS] | gpuiKernalClock[KERNAL_CLOCK_CONTROL] | gpuiKernalClock[KERNAL_CLOCK_ENABLES]) & 0xF0)
	{
		return;
	}
	gpuiKernalClock[KERNAL_CLOCK_ENABLES] = 0;
	gpuiKernalClock[KERNAL_CLOCK_CONTROL] = KERNAL_CLOCK_RUN;
	gsKernalStatus.uiClock = (gpuiKernalClock[KERNAL_CLOCK_FLAGS] & KERNAL_CLOCK_FLAG_BVF) ? KERNAL_CLOCK_SET : KERNAL_CLOCK_NOT_SET;
}


//////////////////////////////////////////////////////////////////////////
//
// Reads the clock's registers into auiRegisters (or with bSet writes
// them), in HCP65User.h's KERNAL_CLOCK_REGISTER_* order, with UTI holding
// them still: the chip counts on from those set as UTI clears.  The clock
// must be there.
//
//////////////////////////////////////////////////////////////////////////
static void KernalClockMove(uint8* auiRegisters, bool bSet)
{
	uint16	i;

	gpuiKernalClock[KERNAL_CLOCK_CONTROL] = KERNAL_CLOCK_RUN | KERNAL_CLOCK_UTI;
	for (i = 0; i < KERNAL_CLOCK_NUM_REGISTERS; i++)
	{
		if (bSet)
		{
			gpuiKernalClock[gauiKernalClockRegisters[i]] = auiRegisters[i];
		}
		else
		{
			auiRegisters[i] = gpuiKernalClock[gauiKernalClockRegisters[i]];
		}
	}
	gpuiKernalClock[KERNAL_CLOCK_CONTROL] = KERNAL_CLOCK_RUN;
}


//////////////////////////////////////////////////////////////////////////
//
// The clock's time, UTC, into *ptTime: 1980-01-01 00:00:00 if there is no
// clock (a satellite, whose files MPU0 writes and dates), it isn't set or
// it doesn't hold a date.  The files the kernal writes are dated by it
// (BaseLib's FatTime.cpp through time()), and only they read it, so it
// is seldom code, with the FAT write path (Kernal/SeldomCodePlan.txt F1,
// D5).
//
//////////////////////////////////////////////////////////////////////////
extern "C" KERNAL_NO_INLINE void KernalClockNow(time_t* ptTime)
{
	uint8	auiRegisters[KERNAL_CLOCK_NUM_REGISTERS];

	if (gsKernalStatus.uiClock != KERNAL_CLOCK_SET)
	{
		*ptTime = KERNAL_CLOCK_FLOOR;
		return;
	}
	KernalClockMove(auiRegisters, false);
	__TimeFromRegisters(auiRegisters, ptTime);
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's time and localtime, which Libc65's weak ones (a program's,
// which ask the kernal) give way to: the clock's time (KernalClockNow),
// and that with the zone added (but for the time with no clock).
//
//////////////////////////////////////////////////////////////////////////
extern "C" time_t time(time_t* ptTime) noexcept
{
	time_t	tTime;

	KernalClockNow(&tTime);
	if (ptTime)
	{
		*ptTime = tTime;
	}
	return tTime;
}


extern "C" struct tm* localtime(const time_t* ptTime) noexcept
{
	time_t	tLocal;

	tLocal = *ptTime;
	if (tLocal != KERNAL_CLOCK_FLOOR)
	{
		tLocal += (time_t)giKernalClockZone * 60;		//The time with no clock is 1980-01-01 00:00 in every zone.
	}
	return gmtime(&tLocal);
}


//////////////////////////////////////////////////////////////////////////
//
// A program's time or zone call (HCP65User.h's KERNAL_PROGRAM_CALL_GET_TIME
// to _SET_ZONE), on MPU0.  The time is the clock's registers, moved with
// UTI holding them still, from or to the KERNAL_CLOCK_NUM_REGISTERS bytes
// at psCall->uiAddress in the program's memory; the chip counts on from
// those set as UTI clears.  The zone is uiValue to set and uiResult got.
// A KERNAL_PROCESS_* result.
//
//////////////////////////////////////////////////////////////////////////
uint16 KernalClockCall(SKernalProgramCall* psCall)
{
	uint8	auiRegisters[KERNAL_CLOCK_NUM_REGISTERS];
	bool	bSet;

	if (psCall->uiCall == KERNAL_PROGRAM_CALL_GET_ZONE)
	{
		psCall->uiResult = (uint32)(int32)giKernalClockZone;
		return KERNAL_PROCESS_NONE;
	}
	if (psCall->uiCall == KERNAL_PROGRAM_CALL_SET_ZONE)
	{
		if (((int32)psCall->uiValue < KERNAL_ZONE_MIN) || ((int32)psCall->uiValue > KERNAL_ZONE_MAX))
		{
			return KERNAL_PROCESS_BAD_TIME;
		}
		giKernalClockZone = (int16)psCall->uiValue;
		return KERNAL_PROCESS_NONE;
	}

	bSet = (psCall->uiCall == KERNAL_PROGRAM_CALL_SET_TIME);
	if ((gsKernalStatus.uiClock == KERNAL_CLOCK_NONE) || (!bSet && (gsKernalStatus.uiClock != KERNAL_CLOCK_SET)))
	{
		return KERNAL_PROCESS_NO_CLOCK;		//No clock, or one not set to read.
	}
	if (bSet && !KernalCopyFromUser(auiRegisters, psCall->uiAddress, KERNAL_CLOCK_NUM_REGISTERS))
	{
		return KERNAL_PROCESS_BAD_ADDRESS;
	}
	KernalClockMove(auiRegisters, bSet);
	if (bSet)
	{
		gsKernalStatus.uiClock = KERNAL_CLOCK_SET;
		return KERNAL_PROCESS_NONE;
	}
	return KernalCopyToUser(psCall->uiAddress, auiRegisters, KERNAL_CLOCK_NUM_REGISTERS) ? KERNAL_PROCESS_NONE : KERNAL_PROCESS_BAD_ADDRESS;
}
