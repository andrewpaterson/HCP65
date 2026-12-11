//Time for the 65C64 and the W65C816, in C++.  time is UTC: in a program under the HCP65 kernal its real time clock's
//(Kernal/KernalClock.h), else 0 (1970-01-01); processor time is unavailable.  localtime and mktime add and take away
//the kernal's zone (0 elsewhere).  Only integer arithmetic is used.  time and localtime are weak: the kernal has its
//own (KernalClock.cpp: time is 0 there, and localtime is gmtime), so it links none of the program's way to the clock.
#include <time.h>


struct tm	gsTime;

#define TIME_TICKS_PER_SECOND		256		//The kernal's timer's (HCP65User.h's KERNAL_TICKS_PER_SECOND).

#if defined(__W65C816__) && !defined(__HCP65_COPROCESSOR__)
//A program under the HCP65 kernal (its heap block at 00FF:0300 has the HEAP marker, as stdlib.cpp reads it) asks it
//with a program call (COP 18), HCP65User.h's SKernalProgramCall, KERNAL_PROGRAM_CALL_* and KERNAL_RESULT_* (Libc65
//doesn't use UserLib).  The kernal moves the clock's registers, KERNAL_CLOCK_NUM_REGISTERS bytes of BCD; the sums
//are here (__TimeKernalGet and __TimeKernalSet, which UserLib's KernalGetTime and KernalSetTime are).
#define TIME_KERNAL_MARKER			(*(volatile unsigned long*)0x00FF0304)
#define TIME_KERNAL_HEAP_MARKER		0x50414548
#define TIME_CALL_GET_TIME			7
#define TIME_CALL_SET_TIME			8
#define TIME_CALL_GET_ZONE			9
#define TIME_CALL_TICKS				11
#define TIME_RESULT_NO_CLOCK		19
#define TIME_RESULT_BAD_TIME		20
#define TIME_NO_KERNAL				0xFFFF		//TimeKernalCall: not under the kernal.
#define TIME_NUM_REGISTERS			8			//Seconds, minutes, hours, day, day of week, month, year, century.
#define TIME_FLOOR					315532800LL		//1980-01-01 00:00:00: the time with no clock.
#define TIME_CLOCK_FIRST			946684800LL		//2000-01-01 00:00:00: the clock's first.
#define TIME_CLOCK_LAST				7258118399LL	//2199-12-31 23:59:59: its last.

struct STimeProgramCall
{
	unsigned short	uiCall;
	unsigned short	uiProgram;
	unsigned long	uiPath;
	unsigned long	uiValue;
	unsigned long	uiAddress;
	unsigned long	uiResult;
};

//stdlibW65C816.asm: COP 18, the kernal's program call.
extern "C" unsigned short	__TimeProgramCall(STimeProgramCall* psCall) noexcept;

extern "C" unsigned short	__TimeKernalGet(time_t* ptTime) noexcept;


//The kernal's result for uiCall, with pvAddress, TIME_NO_KERNAL if it isn't there.
static unsigned short TimeKernalCall(unsigned short uiCall, STimeProgramCall* psCall, void* pvAddress)
{
	if (TIME_KERNAL_MARKER != TIME_KERNAL_HEAP_MARKER)
	{
		return TIME_NO_KERNAL;
	}
	psCall->uiCall = uiCall;
	psCall->uiProgram = 0;
	psCall->uiPath = 0;
	psCall->uiValue = 0;
	psCall->uiAddress = (unsigned long)pvAddress;
	psCall->uiResult = 0;
	return __TimeProgramCall(psCall);
}
#endif // __W65C816__ && !__HCP65_COPROCESSOR__


//The seconds local time is ahead of UTC: the kernal's zone.
static long TimeZoneSeconds(void)
{
#if defined(__W65C816__) && !defined(__HCP65_COPROCESSOR__)
	STimeProgramCall	sCall;

	if (TimeKernalCall(TIME_CALL_GET_ZONE, &sCall, NULL) == 0)
	{
		return (short)sCall.uiResult * 60L;
	}
#endif
	return 0;
}


//Weak: the kernal has its own (KernalClock.cpp).
__attribute__((weak)) time_t time(time_t* ptTime) noexcept
{
	time_t	tTime;

	tTime = 0;
#if defined(__W65C816__) && !defined(__HCP65_COPROCESSOR__)
	__TimeKernalGet(&tTime);
#endif
	if (ptTime)
	{
		*ptTime = tTime;
	}
	return tTime;
}


//The kernal's timer's ticks, TIME_TICKS_PER_SECOND a second, since the program's processor started; 0 where there is
//no kernal (BaseLib's Timer_65C64.cpp and UserLib's KernalGetTicks are this).
extern "C" unsigned long __TimeKernalTicks(void) noexcept
{
#if defined(__W65C816__) && !defined(__HCP65_COPROCESSOR__)
	STimeProgramCall	sCall;

	if (TimeKernalCall(TIME_CALL_TICKS, &sCall, NULL) == 0)
	{
		return sCall.uiResult;
	}
#endif
	return 0;
}


//Milliseconds of the kernal's timer (it wraps, as the standard lets it); -1 where there is no kernal.
clock_t clock(void) noexcept
{
#if defined(__W65C816__) && !defined(__HCP65_COPROCESSOR__)
	STimeProgramCall	sCall;

	if (TimeKernalCall(TIME_CALL_TICKS, &sCall, NULL) == 0)
	{
		return (clock_t)(((unsigned long long)sCall.uiResult * CLOCKS_PER_SEC) / TIME_TICKS_PER_SECOND);
	}
#endif
	return (clock_t)-1;
}


static bool IsLeapYear(int iYear)
{
	return ((iYear % 4) == 0) && (((iYear % 100) != 0) || ((iYear % 400) == 0));
}


//The days in the year before each month (February's 28).
static const int	gaiDaysBeforeMonth[13] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365 };


//a / b rounded down (b more than 0).
static int FloorDivide(int a, int b)
{
	return (a >= 0) ? a / b : -((b - 1 - a) / b);
}


//The days from 1970-01-01 to the first day of iYear (less than 0 before 1970): 365 a year and one for each leap year
//between, without a loop over them (1969 has 477 leap years before it, from year 1).
static long DaysBeforeYear(int iYear)
{
	int	iYears;

	iYears = iYear - 1;
	return ((long)iYear - 1970) * 365 + (FloorDivide(iYears, 4) - FloorDivide(iYears, 100) + FloorDivide(iYears, 400) - 477);
}


//The days in the year before the first of iMonth (0 to 11).
static int DaysBeforeMonth(int iYear, int iMonth)
{
	return gaiDaysBeforeMonth[iMonth] + (((iMonth > 1) && IsLeapYear(iYear)) ? 1 : 0);
}


//The days either side of 1970 gmtime gives a date for: about 30,000 years, so the year fits an int (16 bits on the
//W65C816).  Outside them it gives NULL, as the C standard allows.
#define TIME_MAX_DAYS		11000000L


struct tm* gmtime(const time_t* ptTime) noexcept
{
	time_t	tDays;
	long	lDays;
	long	lSeconds;
	int		iYear;
	int		iMonth;
	int		iYearDay;

	//One 64 bit divide; the rest is in 32 bits and less.
	tDays = *ptTime / 86400;
	lSeconds = (long)(*ptTime - tDays * 86400);
	if (lSeconds < 0)
	{
		lSeconds += 86400;
		tDays--;
	}
	if ((tDays > TIME_MAX_DAYS) || (tDays < -TIME_MAX_DAYS))
	{
		return NULL;
	}
	lDays = (long)tDays;
	gsTime.tm_sec = (int)(lSeconds % 60);
	gsTime.tm_min = (int)((lSeconds / 60) % 60);
	gsTime.tm_hour = (int)(lSeconds / 3600);

	//1970-01-01 was a Thursday.
	gsTime.tm_wday = (int)((lDays + 4) % 7);
	if (gsTime.tm_wday < 0)
	{
		gsTime.tm_wday += 7;
	}

	//365 days a year is near enough to start from; the leap days move it a year at most.
	iYear = (int)(1970 + ((lDays >= 0) ? lDays / 365 : -((364 - lDays) / 365)));
	while (DaysBeforeYear(iYear) > lDays)
	{
		iYear--;
	}
	while (DaysBeforeYear(iYear + 1) <= lDays)
	{
		iYear++;
	}
	iYearDay = (int)(lDays - DaysBeforeYear(iYear));
	gsTime.tm_year = iYear - 1900;
	gsTime.tm_yday = iYearDay;
	for (iMonth = 11; DaysBeforeMonth(iYear, iMonth) > iYearDay; iMonth--)
	{
	}
	gsTime.tm_mon = iMonth;
	gsTime.tm_mday = iYearDay - DaysBeforeMonth(iYear, iMonth) + 1;
	gsTime.tm_isdst = 0;
	return &gsTime;
}


//Weak: the kernal has its own (KernalClock.cpp).
__attribute__((weak)) struct tm* localtime(const time_t* ptTime) noexcept
{
	time_t	tLocal;

	tLocal = *ptTime + TimeZoneSeconds();
	return gmtime(&tLocal);
}


//*psTime is local time (the zone is taken away).  Fields outside their ranges are carried into the others, then all
//of *psTime is set from the time, so it is normalised and has tm_wday and tm_yday.
time_t mktime(struct tm* psTime) noexcept
{
	long		lDays;
	int			iYear;
	int			iMonths;
	time_t		tTime;
	struct tm*	psNormal;

	iYear = psTime->tm_year + 1900 + psTime->tm_mon / 12;
	iMonths = psTime->tm_mon % 12;
	if (iMonths < 0)
	{
		iMonths += 12;
		iYear--;
	}

	lDays = DaysBeforeYear(iYear) + DaysBeforeMonth(iYear, iMonths) + psTime->tm_mday - 1;
	tTime = (((time_t)lDays * 24 + psTime->tm_hour) * 60 + psTime->tm_min) * 60 + psTime->tm_sec;
	psNormal = gmtime(&tTime);
	if (psNormal == NULL)
	{
		return (time_t)-1;
	}
	*psTime = *psNormal;
	return tTime - TimeZoneSeconds();
}


#if defined(__W65C816__) && !defined(__HCP65_COPROCESSOR__)
//The BCD uiValue into *piValue: false if it isn't BCD or isn't iMin to iMax.
static bool TimeFromBCD(unsigned char uiValue, int iMin, int iMax, int* piValue)
{
	if (((uiValue & 0xF) > 9) || ((uiValue >> 4) > 9))
	{
		return false;
	}
	*piValue = (uiValue >> 4) * 10 + (uiValue & 0xF);
	return (*piValue >= iMin) && (*piValue <= iMax);
}


//iValue (0 to 99) in BCD.
static unsigned char TimeToBCD(int iValue)
{
	return (unsigned char)(((iValue / 10) << 4) | (iValue % 10));
}


//The clock's time into *ptTime: KERNAL_RESULT_SUCCESS (0), or KERNAL_RESULT_NO_CLOCK with 1980-01-01 00:00:00 when
//the machine has no clock, it isn't set or its registers aren't a date from 2000 to 2199 (0 when there's no kernal).
extern "C" unsigned short __TimeKernalGet(time_t* ptTime) noexcept
{
	STimeProgramCall	sCall;
	unsigned char		auiRegisters[TIME_NUM_REGISTERS];
	unsigned short		uiResult;
	int					iSecond;
	int					iMinute;
	int					iHour;
	int					iDay;
	int					iMonth;
	int					iYear;
	int					iCentury;

	uiResult = TimeKernalCall(TIME_CALL_GET_TIME, &sCall, auiRegisters);
	if (uiResult == TIME_NO_KERNAL)
	{
		*ptTime = 0;
		return TIME_RESULT_NO_CLOCK;
	}
	*ptTime = TIME_FLOOR;
	if (uiResult != 0)
	{
		return uiResult;
	}
	if (!TimeFromBCD(auiRegisters[0], 0, 59, &iSecond) || !TimeFromBCD(auiRegisters[1], 0, 59, &iMinute) ||
		!TimeFromBCD(auiRegisters[2], 0, 23, &iHour) || !TimeFromBCD(auiRegisters[3], 1, 31, &iDay) ||
		!TimeFromBCD(auiRegisters[5], 1, 12, &iMonth) || !TimeFromBCD(auiRegisters[6], 0, 99, &iYear) ||
		!TimeFromBCD(auiRegisters[7], 20, 21, &iCentury))
	{
		return TIME_RESULT_NO_CLOCK;
	}
	iYear += iCentury * 100;
	iMonth--;
	if (iDay > DaysBeforeMonth(iYear, iMonth + 1) - DaysBeforeMonth(iYear, iMonth))
	{
		return TIME_RESULT_NO_CLOCK;
	}
	*ptTime = (((time_t)(DaysBeforeYear(iYear) + DaysBeforeMonth(iYear, iMonth) + iDay - 1) * 24 + iHour) * 60 + iMinute) * 60 + iSecond;
	return 0;
}


//Sets the clock to tTime: KERNAL_RESULT_SUCCESS (0), KERNAL_RESULT_BAD_TIME outside 2000 to 2199, or
//KERNAL_RESULT_NO_CLOCK when the machine has none (or there's no kernal).
extern "C" unsigned short __TimeKernalSet(time_t tTime) noexcept
{
	STimeProgramCall	sCall;
	unsigned char		auiRegisters[TIME_NUM_REGISTERS];
	struct tm*			psTime;
	int					iYear;
	unsigned short		uiResult;

	if ((tTime < TIME_CLOCK_FIRST) || (tTime > TIME_CLOCK_LAST))
	{
		return TIME_RESULT_BAD_TIME;
	}
	psTime = gmtime(&tTime);
	iYear = psTime->tm_year + 1900;
	auiRegisters[0] = TimeToBCD(psTime->tm_sec);
	auiRegisters[1] = TimeToBCD(psTime->tm_min);
	auiRegisters[2] = TimeToBCD(psTime->tm_hour);
	auiRegisters[3] = TimeToBCD(psTime->tm_mday);
	auiRegisters[4] = (unsigned char)(psTime->tm_wday + 1);
	auiRegisters[5] = TimeToBCD(psTime->tm_mon + 1);
	auiRegisters[6] = TimeToBCD(iYear % 100);
	auiRegisters[7] = TimeToBCD(iYear / 100);
	uiResult = TimeKernalCall(TIME_CALL_SET_TIME, &sCall, auiRegisters);
	return (uiResult == TIME_NO_KERNAL) ? TIME_RESULT_NO_CLOCK : uiResult;
}
#endif // __W65C816__ && !__HCP65_COPROCESSOR__
