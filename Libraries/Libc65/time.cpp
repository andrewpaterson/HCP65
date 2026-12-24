//Time for the 65C64 and the W65C816, in C++.  time is UTC: in a program under the HCP65 kernal its real time clock's
//(Kernal/KernalClock.h), else 0 (1970-01-01); processor time is unavailable.  localtime and mktime add and take away
//the kernal's zone (0 elsewhere).  Only integer arithmetic is used.  time and localtime are weak: the kernal has its
//own (KernalClock.cpp: it reads the clock's registers itself and does the sums with __TimeFromRegisters), so it
//links none of the program's way to the clock.
#include <time.h>


#define TIME_SECONDS_PER_DAY		86400L


struct tm	gsTime;

#if defined(__W65C816__) && !defined(__HCP65_COPROCESSOR__)
//A program under the HCP65 kernal (its heap block at 00FF:0300 has the HEAP marker, as stdlib.cpp reads it) asks it
//with a program call (COP 18), HCP65User.h's SKernalProgramCall, KERNAL_PROGRAM_CALL_* and KERNAL_RESULT_* (Libc65
//doesn't use HCP65/User).  The kernal moves the clock's registers, KERNAL_CLOCK_NUM_REGISTERS bytes of BCD; the sums
//are here (__TimeKernalGet and __TimeKernalSet, which HCP65/User's KernalGetTime and KernalSetTime are).
#define TIME_KERNAL_MARKER			(*(volatile unsigned long*)0x00FF0304)
#define TIME_KERNAL_HEAP_MARKER		0x50414548
#define TIME_CALL_GET_TIME			7
#define TIME_CALL_SET_TIME			8
#define TIME_CALL_GET_ZONE			9
#define TIME_CALL_TICKS				11
#define TIME_RESULT_NO_CLOCK		19
#define TIME_RESULT_BAD_TIME		20
#define TIME_NO_KERNAL				0xFFFF		//TimeKernalCall: not under the kernal.
#define TIME_NUM_REGISTERS			8			//HCP65User.h's KERNAL_CLOCK_NUM_REGISTERS, in its KernalGetTime order:
#define TIME_REGISTER_SECONDS		0
#define TIME_REGISTER_MINUTES		1
#define TIME_REGISTER_HOURS			2
#define TIME_REGISTER_DAY			3
#define TIME_REGISTER_DAY_OF_WEEK	4
#define TIME_REGISTER_MONTH			5
#define TIME_REGISTER_YEAR			6
#define TIME_REGISTER_CENTURY		7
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


//The kernal's timer's ticks (time.h; BaseLib's Timer_65C64.cpp and HCP65/User's KernalGetTicks are this).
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
	if (TIME_KERNAL_MARKER == TIME_KERNAL_HEAP_MARKER)
	{
		return (clock_t)(((unsigned long long)__TimeKernalTicks() * CLOCKS_PER_SEC) / __TIME_KERNAL_TICKS_PER_SECOND);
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
	long	iDays;
	long	iSeconds;
	int		iYear;
	int		iMonth;
	int		iYearDay;

	//One 64 bit divide; the rest is in 32 bits and less.
	tDays = *ptTime / TIME_SECONDS_PER_DAY;
	iSeconds = (long)(*ptTime - tDays * TIME_SECONDS_PER_DAY);
	if (iSeconds < 0)
	{
		iSeconds += TIME_SECONDS_PER_DAY;
		tDays--;
	}
	if ((tDays > TIME_MAX_DAYS) || (tDays < -TIME_MAX_DAYS))
	{
		return NULL;
	}
	iDays = (long)tDays;
	gsTime.tm_sec = (int)(iSeconds % 60);
	gsTime.tm_min = (int)((iSeconds / 60) % 60);
	gsTime.tm_hour = (int)(iSeconds / 3600);

	//1970-01-01 was a Thursday.
	gsTime.tm_wday = (int)((iDays + 4) % 7);
	if (gsTime.tm_wday < 0)
	{
		gsTime.tm_wday += 7;
	}

	//365 days a year is near enough to start from; the leap days move it a year at most.
	iYear = (int)(1970 + ((iDays >= 0) ? iDays / 365 : -((364 - iDays) / 365)));
	while (DaysBeforeYear(iYear) > iDays)
	{
		iYear--;
	}
	while (DaysBeforeYear(iYear + 1) <= iDays)
	{
		iYear++;
	}
	iYearDay = (int)(iDays - DaysBeforeYear(iYear));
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
	long		iDays;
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

	iDays = DaysBeforeYear(iYear) + DaysBeforeMonth(iYear, iMonths) + psTime->tm_mday - 1;
	tTime = (((time_t)iDays * 24 + psTime->tm_hour) * 60 + psTime->tm_min) * 60 + psTime->tm_sec;
	psNormal = gmtime(&tTime);
	if (psNormal == NULL)
	{
		return (time_t)-1;
	}
	*psTime = *psNormal;
	return tTime - TimeZoneSeconds();
}


double difftime(time_t tEnd, time_t tStart) noexcept
{
	return (double)(tEnd - tStart);
}


//strftime's text as it is made.
struct STimeText
{
	char*				szDest;
	size_t				uiMax;
	size_t				uiLength;		//uiMax once a character hasn't fitted.
	const struct tm*	psTime;
};


static const char* const	gaszTimeDays[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char* const	gaszTimeMonths[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };


static void TimeCharacter(STimeText* psText, char c)
{
	if (psText->uiLength < psText->uiMax)
	{
		psText->szDest[psText->uiLength] = c;
		psText->uiLength++;
	}
}


//Name iIndex of the iNum in aszNames, its first three letters if bShort, or ? if there is none.
static void TimeName(STimeText* psText, const char* const* aszNames, int iNum, int iIndex, bool bShort)
{
	const char*		szName;
	int				i;

	szName = ((iIndex >= 0) && (iIndex < iNum)) ? aszNames[iIndex] : "?";
	for (i = 0; szName[i] && (!bShort || (i < 3)); i++)
	{
		TimeCharacter(psText, szName[i]);
	}
}


//iValue in decimal, with cPad before it to make iWidth characters.
static void TimeNumber(STimeText* psText, int iValue, int iWidth, char cPad)
{
	char			acDigits[3 * sizeof(int)];
	unsigned int	uiValue;
	int				iDigits;

	uiValue = (unsigned int)iValue;
	if (iValue < 0)
	{
		TimeCharacter(psText, '-');
		uiValue = 0 - uiValue;
		iWidth--;
	}
	iDigits = 0;
	do
	{
		acDigits[iDigits] = (char)('0' + (int)(uiValue % 10));
		iDigits++;
		uiValue /= 10;
	}
	while (uiValue != 0);
	for (; iWidth > iDigits; iWidth--)
	{
		TimeCharacter(psText, cPad);
	}
	while (iDigits > 0)
	{
		iDigits--;
		TimeCharacter(psText, acDigits[iDigits]);
	}
}


//The last two digits of iYear, those of the year in its century.
static int TimeYearOfCentury(int iYear)
{
	return iYear - FloorDivide(iYear, 100) * 100;
}


static int TimeDaysInYear(int iYear)
{
	return IsLeapYear(iYear) ? 366 : 365;
}


//The ISO 8601 week, 1 to 53, of the time, and in *piYear the year the week is of: the one its Thursday is in.
static int TimeISOWeek(const struct tm* psTime, int* piYear)
{
	int		iThursday;
	int		iYear;

	iYear = psTime->tm_year + 1900;
	iThursday = psTime->tm_yday - (psTime->tm_wday + 6) % 7 + 3;		//Its day of the year.
	if (iThursday < 0)
	{
		iYear--;
		iThursday += TimeDaysInYear(iYear);
	}
	else if (iThursday >= TimeDaysInYear(iYear))
	{
		iThursday -= TimeDaysInYear(iYear);
		iYear++;
	}
	*piYear = iYear;
	return iThursday / 7 + 1;
}


//The zone as +hhmm or -hhmm.
static void TimeZoneText(STimeText* psText)
{
	int		iMinutes;

	iMinutes = (int)(TimeZoneSeconds() / 60);
	TimeCharacter(psText, (iMinutes < 0) ? '-' : '+');
	iMinutes = (iMinutes < 0) ? -iMinutes : iMinutes;
	TimeNumber(psText, iMinutes / 60, 2, '0');
	TimeNumber(psText, iMinutes % 60, 2, '0');
}


//The text of szFormat: strftime's, or what a conversion stands for.
static void TimeFormat(STimeText* psText, const char* szFormat)
{
	const struct tm*	psTime;
	int					iYear;
	int					iISOYear;
	int					iISOWeek;

	psTime = psText->psTime;
	iYear = psTime->tm_year + 1900;
	for (; *szFormat; szFormat++)
	{
		if (*szFormat != '%')
		{
			TimeCharacter(psText, *szFormat);
			continue;
		}
		szFormat++;
		if ((*szFormat == 'E') || (*szFormat == 'O'))
		{
			szFormat++;		//Another way to write it, which the "C" locale hasn't.
		}
		switch (*szFormat)
		{
		case 'a':	TimeName(psText, gaszTimeDays, 7, psTime->tm_wday, true);				break;
		case 'A':	TimeName(psText, gaszTimeDays, 7, psTime->tm_wday, false);				break;
		case 'b':
		case 'h':	TimeName(psText, gaszTimeMonths, 12, psTime->tm_mon, true);				break;
		case 'B':	TimeName(psText, gaszTimeMonths, 12, psTime->tm_mon, false);			break;
		case 'c':	TimeFormat(psText, "%a %b %e %H:%M:%S %Y");								break;
		case 'C':	TimeNumber(psText, FloorDivide(iYear, 100), 2, '0');					break;
		case 'd':	TimeNumber(psText, psTime->tm_mday, 2, '0');							break;
		case 'x':
		case 'D':	TimeFormat(psText, "%m/%d/%y");											break;
		case 'e':	TimeNumber(psText, psTime->tm_mday, 2, ' ');							break;
		case 'F':	TimeFormat(psText, "%Y-%m-%d");											break;
		case 'H':	TimeNumber(psText, psTime->tm_hour, 2, '0');							break;
		case 'I':	TimeNumber(psText, (psTime->tm_hour + 11) % 12 + 1, 2, '0');			break;
		case 'j':	TimeNumber(psText, psTime->tm_yday + 1, 3, '0');						break;
		case 'm':	TimeNumber(psText, psTime->tm_mon + 1, 2, '0');							break;
		case 'M':	TimeNumber(psText, psTime->tm_min, 2, '0');								break;
		case 'n':	TimeCharacter(psText, '\n');											break;
		case 'p':	TimeFormat(psText, (psTime->tm_hour < 12) ? "AM" : "PM");				break;
		case 'r':	TimeFormat(psText, "%I:%M:%S %p");										break;
		case 'R':	TimeFormat(psText, "%H:%M");											break;
		case 'S':	TimeNumber(psText, psTime->tm_sec, 2, '0');								break;
		case 't':	TimeCharacter(psText, '\t');											break;
		case 'X':
		case 'T':	TimeFormat(psText, "%H:%M:%S");											break;
		case 'u':	TimeNumber(psText, (psTime->tm_wday + 6) % 7 + 1, 1, '0');				break;
		case 'U':	TimeNumber(psText, (psTime->tm_yday + 7 - psTime->tm_wday) / 7, 2, '0');	break;
		case 'w':	TimeNumber(psText, psTime->tm_wday, 1, '0');							break;
		case 'W':	TimeNumber(psText, (psTime->tm_yday + 7 - (psTime->tm_wday + 6) % 7) / 7, 2, '0');	break;
		case 'y':	TimeNumber(psText, TimeYearOfCentury(iYear), 2, '0');					break;
		case 'Y':	TimeNumber(psText, iYear, 1, '0');										break;
		case 'z':	TimeZoneText(psText);													break;
		case 'Z':	break;		//The zone has no name.
		case '%':	TimeCharacter(psText, '%');												break;

		case 'g':
		case 'G':
		case 'V':
			iISOWeek = TimeISOWeek(psTime, &iISOYear);
			if (*szFormat == 'V')
			{
				TimeNumber(psText, iISOWeek, 2, '0');
			}
			else if (*szFormat == 'G')
			{
				TimeNumber(psText, iISOYear, 1, '0');
			}
			else
			{
				TimeNumber(psText, TimeYearOfCentury(iISOYear), 2, '0');
			}
			break;

		case '\0':
			return;		//A % at the end.

		default:
			TimeCharacter(psText, '%');
			TimeCharacter(psText, *szFormat);
			break;
		}
	}
}


//In the "C" locale.  0 if the text and its 0 are more than uiMax characters: szDest then holds what fitted, with no 0.
size_t strftime(char* szDest, size_t uiMax, const char* szFormat, const struct tm* psTime) noexcept
{
	STimeText	sText;

	sText.szDest = szDest;
	sText.uiMax = uiMax;
	sText.uiLength = 0;
	sText.psTime = psTime;
	TimeFormat(&sText, szFormat);
	if (sText.uiLength >= uiMax)
	{
		return 0;
	}
	szDest[sText.uiLength] = '\0';
	return sText.uiLength;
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


//The least and most each of the clock's registers may hold (TimeFromBCD), in their order: the day of the week isn't
//read.
static const unsigned char	gauiTimeRegisterMin[TIME_NUM_REGISTERS] = { 0, 0, 0, 1, 0, 1, 0, 20 };
static const unsigned char	gauiTimeRegisterMax[TIME_NUM_REGISTERS] = { 59, 59, 23, 31, 99, 12, 99, 21 };


//The clock's registers (TIME_NUM_REGISTERS bytes of BCD, in HCP65User.h's KernalGetTime order) as a time
//into *ptTime: 0, or KERNAL_RESULT_NO_CLOCK with 1980-01-01 00:00:00 when they aren't a date from 2000 to 2199.  The
//kernal's own time() uses it too (Kernal/KernalClock.cpp), reading the registers itself, so it is written small: a
//loop over the registers, and each sum once.
extern "C" unsigned short __TimeFromRegisters(const unsigned char* puiRegisters, time_t* ptTime) noexcept
{
	int		aiValues[TIME_NUM_REGISTERS];
	int		iYear;
	int		iMonth;
	int		iBefore;
	int		i;

	*ptTime = TIME_FLOOR;
	for (i = 0; i < TIME_NUM_REGISTERS; i++)
	{
		if (!TimeFromBCD(puiRegisters[i], gauiTimeRegisterMin[i], gauiTimeRegisterMax[i], &aiValues[i]))
		{
			return TIME_RESULT_NO_CLOCK;
		}
	}
	iYear = aiValues[TIME_REGISTER_CENTURY] * 100 + aiValues[TIME_REGISTER_YEAR];
	iMonth = aiValues[TIME_REGISTER_MONTH] - 1;
	iBefore = DaysBeforeMonth(iYear, iMonth);
	if (aiValues[TIME_REGISTER_DAY] > DaysBeforeMonth(iYear, iMonth + 1) - iBefore)
	{
		return TIME_RESULT_NO_CLOCK;
	}
	//One 64 bit multiply: the days, then the seconds of the day in 32 bits.
	*ptTime = (time_t)(DaysBeforeYear(iYear) + iBefore + aiValues[TIME_REGISTER_DAY] - 1) * TIME_SECONDS_PER_DAY +
		(((long)aiValues[TIME_REGISTER_HOURS] * 60 + aiValues[TIME_REGISTER_MINUTES]) * 60 + aiValues[TIME_REGISTER_SECONDS]);
	return 0;
}


//The clock's time into *ptTime: KERNAL_RESULT_SUCCESS (0), or KERNAL_RESULT_NO_CLOCK with 1980-01-01 00:00:00 when
//the machine has no clock, it isn't set or its registers aren't a date from 2000 to 2199 (0 when there's no kernal).
extern "C" unsigned short __TimeKernalGet(time_t* ptTime) noexcept
{
	STimeProgramCall	sCall;
	unsigned char		auiRegisters[TIME_NUM_REGISTERS];
	unsigned short		uiResult;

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
	return __TimeFromRegisters(auiRegisters, ptTime);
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
	auiRegisters[TIME_REGISTER_SECONDS] = TimeToBCD(psTime->tm_sec);
	auiRegisters[TIME_REGISTER_MINUTES] = TimeToBCD(psTime->tm_min);
	auiRegisters[TIME_REGISTER_HOURS] = TimeToBCD(psTime->tm_hour);
	auiRegisters[TIME_REGISTER_DAY] = TimeToBCD(psTime->tm_mday);
	auiRegisters[TIME_REGISTER_DAY_OF_WEEK] = (unsigned char)(psTime->tm_wday + 1);
	auiRegisters[TIME_REGISTER_MONTH] = TimeToBCD(psTime->tm_mon + 1);
	auiRegisters[TIME_REGISTER_YEAR] = TimeToBCD(iYear % 100);
	auiRegisters[TIME_REGISTER_CENTURY] = TimeToBCD(iYear / 100);
	uiResult = TimeKernalCall(TIME_CALL_SET_TIME, &sCall, auiRegisters);
	return (uiResult == TIME_NO_KERNAL) ? TIME_RESULT_NO_CLOCK : uiResult;
}
#endif // __W65C816__ && !__HCP65_COPROCESSOR__
