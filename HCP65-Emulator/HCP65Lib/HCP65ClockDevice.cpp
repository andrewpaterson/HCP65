#include <string.h>
#include "HCP65.h"
#include "HCP65ClockDevice.h"


//////////////////////////////////////////////////////////////////////////
//
// iValue (0 to 99) in BCD.
//
//////////////////////////////////////////////////////////////////////////
static uint8 HCP65ClockToBCD(int iValue)
{
	return (uint8)(((iValue / 10) << 4) | (iValue % 10));
}


//////////////////////////////////////////////////////////////////////////
//
// The BCD uiValue, or -1 if it isn't BCD or is outside iMin to iMax.
//
//////////////////////////////////////////////////////////////////////////
static int HCP65ClockFromBCD(uint8 uiValue, int iMin, int iMax)
{
	int		iValue;

	if (((uiValue & 0xF) > 9) || ((uiValue >> 4) > 9))
	{
		return -1;
	}
	iValue = (uiValue >> 4) * 10 + (uiValue & 0xF);
	return ((iValue >= iMin) && (iValue <= iMax)) ? iValue : -1;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether iRegister is one of the counters' copy: the time and date.
//
//////////////////////////////////////////////////////////////////////////
static bool HCP65ClockIsTimeRegister(int iRegister)
{
	switch (iRegister)
	{
	case HCP65_CLOCK_SECONDS:
	case HCP65_CLOCK_MINUTES:
	case HCP65_CLOCK_HOURS:
	case HCP65_CLOCK_DAY:
	case HCP65_CLOCK_DAY_OF_WEEK:
	case HCP65_CLOCK_MONTH:
	case HCP65_CLOCK_YEAR:
	case HCP65_CLOCK_CENTURY:
		return true;
	default:
		return false;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The bits of iRegister the chip has: the others read 0 and can't be
// written.
//
//////////////////////////////////////////////////////////////////////////
static uint8 HCP65ClockRegisterBits(int iRegister)
{
	switch (iRegister)
	{
	case HCP65_CLOCK_SECONDS:
	case HCP65_CLOCK_MINUTES:
		return 0x7F;
	case HCP65_CLOCK_HOURS:
		return 0xBF;
	case HCP65_CLOCK_DAY:
		return 0x3F;
	case HCP65_CLOCK_DAY_OF_WEEK:
		return 0x07;
	case HCP65_CLOCK_MONTH:
		return 0x1F;
	case HCP65_CLOCK_RATES:
		return 0x7F;
	case HCP65_CLOCK_ENABLES:
	case HCP65_CLOCK_FLAGS:
	case HCP65_CLOCK_CONTROL:
		return 0x0F;
	default:
		return 0xFF;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The days from 1970-01-01 to iYear-iMonth-iDay (iMonth 1 to 12), in the
// proleptic Gregorian calendar (Howard Hinnant's days_from_civil).
//
//////////////////////////////////////////////////////////////////////////
int64 CHCP65ClockDevice::DaysFromCivil(int64 iYear, int iMonth, int iDay)
{
	int64	iEra;
	int64	iYearOfEra;
	int64	iDayOfYear;
	int64	iDayOfEra;

	iYear -= (iMonth <= 2) ? 1 : 0;
	iEra = ((iYear >= 0) ? iYear : iYear - 399) / 400;
	iYearOfEra = iYear - iEra * 400;
	iDayOfYear = (153 * (iMonth + ((iMonth > 2) ? -3 : 9)) + 2) / 5 + iDay - 1;
	iDayOfEra = iYearOfEra * 365 + iYearOfEra / 4 - iYearOfEra / 100 + iDayOfYear;
	return iEra * 146097 + iDayOfEra - 719468;
}


//////////////////////////////////////////////////////////////////////////
//
// The date iDays from 1970-01-01 (Howard Hinnant's civil_from_days).
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ClockDevice::CivilFromDays(int64 iDays, int64* piYear, int* piMonth, int* piDay)
{
	int64	iDayOfEra;
	int64	iEra;
	int64	iYearOfEra;
	int64	iDayOfYear;
	int64	iMonthIndex;

	iDayOfEra = iDays + 719468;
	iEra = ((iDayOfEra >= 0) ? iDayOfEra : iDayOfEra - 146096) / 146097;
	iDayOfEra -= iEra * 146097;
	iYearOfEra = (iDayOfEra - iDayOfEra / 1460 + iDayOfEra / 36524 - iDayOfEra / 146096) / 365;
	iDayOfYear = iDayOfEra - (365 * iYearOfEra + iYearOfEra / 4 - iYearOfEra / 100);
	iMonthIndex = (5 * iDayOfYear + 2) / 153;
	*piDay = (int)(iDayOfYear - (153 * iMonthIndex + 2) / 5 + 1);
	*piMonth = (int)((iMonthIndex < 10) ? iMonthIndex + 3 : iMonthIndex - 9);
	*piYear = iYearOfEra + iEra * 400 + ((*piMonth <= 2) ? 1 : 0);
}


//////////////////////////////////////////////////////////////////////////
//
// The days in month iMonth (1 to 12) of iYear.
//
//////////////////////////////////////////////////////////////////////////
int CHCP65ClockDevice::DaysInMonth(int64 iYear, int iMonth)
{
	return (int)(DaysFromCivil(iYear + ((iMonth == 12) ? 1 : 0), (iMonth % 12) + 1, 1) - DaysFromCivil(iYear, iMonth, 1));
}


//////////////////////////////////////////////////////////////////////////
//
// UTC seconds since 1970 of a date and time.
//
//////////////////////////////////////////////////////////////////////////
int64 CHCP65ClockDevice::TimeFromCivil(int64 iYear, int iMonth, int iDay, int iHour, int iMinute, int iSecond)
{
	return DaysFromCivil(iYear, iMonth, iDay) * HCP65_CLOCK_SECONDS_PER_DAY + iHour * 3600 + iMinute * 60 + iSecond;
}


//////////////////////////////////////////////////////////////////////////
//
// The date of iTime (UTC seconds since 1970), and the seconds into its day
// returned.
//
//////////////////////////////////////////////////////////////////////////
int64 CHCP65ClockDevice::CivilFromTime(int64 iTime, int64* piYear, int* piMonth, int* piDay)
{
	int64	iDays;
	int64	iSeconds;

	iDays = iTime / HCP65_CLOCK_SECONDS_PER_DAY;
	iSeconds = iTime % HCP65_CLOCK_SECONDS_PER_DAY;
	if (iSeconds < 0)
	{
		iSeconds += HCP65_CLOCK_SECONDS_PER_DAY;
		iDays--;
	}
	CivilFromDays(iDays, piYear, piMonth, piDay);
	return iSeconds;
}


//////////////////////////////////////////////////////////////////////////
//
// A good battery and HCP65_CLOCK_DEFAULT_START, until SetTime says.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ClockDevice::Init(void)
{
	CHCP65Device::Init(HCP65_SMALL_SLOT_SIZE);
	muiTick = 0;
	muiTimeTick = 0;
	mbTicking = false;
	SetTime(HCP65_CLOCK_DEFAULT_START, true);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ClockDevice::Kill(void)
{
	CHCP65Device::Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The clock as it would be found: set to iTime (UTC seconds since 1970)
// and counting, in 24 hour mode with no interrupts, or with a flat battery
// (BVF clear) and registers of 0, which aren't a date, so stopped.  It
// counts from now, or from the first tick it sees.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ClockDevice::SetTime(int64 iTime, bool bBatteryGood)
{
	memset(mauiRegisters, 0, sizeof(mauiRegisters));
	miTime = iTime;
	muiTimeTick = muiTick;
	mbRunning = bBatteryGood;
	mbWritten = false;
	miWeekdayOffset = 0;
	if (bBatteryGood)
	{
		mauiRegisters[HCP65_CLOCK_CONTROL] = HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP;
		mauiRegisters[HCP65_CLOCK_FLAGS] = HCP65_CLOCK_FLAG_BVF;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The counters' time now, UTC seconds since 1970 (meaningless when the
// clock isn't running).
//
//////////////////////////////////////////////////////////////////////////
int64 CHCP65ClockDevice::GetTime(void)
{
	Advance();
	return miTime;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the counters hold a date and count.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65ClockDevice::IsRunning(void) const
{
	return mbRunning;
}


//////////////////////////////////////////////////////////////////////////
//
// The clock's registers with A4 set; the Status Device's half reads the
// pull-ups.
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65ClockDevice::Read(uint32 uiOffset)
{
	int		iRegister;

	if ((uiOffset & HCP65_CLOCK_A4) == 0)
	{
		return HCP65_CLOCK_OPEN_BUS;
	}
	iRegister = (int)(uiOffset & 0xF);
	if (HCP65ClockIsTimeRegister(iRegister) && !(mauiRegisters[HCP65_CLOCK_CONTROL] & HCP65_CLOCK_CONTROL_UTI))
	{
		Advance();
		return TimeRegister(iRegister);
	}
	return mauiRegisters[iRegister];
}


//////////////////////////////////////////////////////////////////////////
//
// A time register written while UTI is set goes to the copy, to start the
// counters when UTI clears; written while it is clear the next second's
// copy would overwrite it, so it is lost.  The flags can't be written.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ClockDevice::Write(uint32 uiOffset, uint8 uiValue)
{
	int		iRegister;
	uint8	uiOld;

	if ((uiOffset & HCP65_CLOCK_A4) == 0)
	{
		return;
	}
	iRegister = (int)(uiOffset & 0xF);
	uiValue &= HCP65ClockRegisterBits(iRegister);
	if (HCP65ClockIsTimeRegister(iRegister))
	{
		if (mauiRegisters[HCP65_CLOCK_CONTROL] & HCP65_CLOCK_CONTROL_UTI)
		{
			mauiRegisters[iRegister] = uiValue;
			mbWritten = true;
		}
		return;
	}
	if (iRegister == HCP65_CLOCK_FLAGS)
	{
		return;
	}
	if (iRegister == HCP65_CLOCK_CONTROL)
	{
		uiOld = mauiRegisters[HCP65_CLOCK_CONTROL];
		if ((uiValue & HCP65_CLOCK_CONTROL_UTI) && !(uiOld & HCP65_CLOCK_CONTROL_UTI))
		{
			Freeze();
		}
		mauiRegisters[HCP65_CLOCK_CONTROL] = uiValue;
		if (!(uiValue & HCP65_CLOCK_CONTROL_UTI) && (uiOld & HCP65_CLOCK_CONTROL_UTI) && mbWritten)
		{
			Thaw();
		}
		return;
	}
	mauiRegisters[iRegister] = uiValue;
}


//////////////////////////////////////////////////////////////////////////
//
// Nothing: the chip has no reset line, and its battery keeps it.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ClockDevice::Reset(void)
{
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ClockDevice::CatchUp(uint64 uiCycle)
{
	if (mpcHCP65)
	{
		CatchUpTick(mpcHCP65->CrystalTick(uiCycle));
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The crystal has reached uiTick.  The first tick seen is where the time
// starts; a tick before the last (a machine started again) carries the
// time on from there.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ClockDevice::CatchUpTick(uint64 uiTick)
{
	if (!mbTicking || (uiTick < muiTick))
	{
		Advance();
		muiTimeTick = uiTick;
		muiTick = uiTick;
		mbTicking = true;
		return;
	}
	muiTick = uiTick;
}


//////////////////////////////////////////////////////////////////////////
//
// Moves the counters on by the whole seconds since muiTimeTick; a stopped
// clock's counters stay, and its seconds aren't kept for later.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ClockDevice::Advance(void)
{
	uint64	uiSeconds;

	if (!mbRunning)
	{
		muiTimeTick = muiTick;
		return;
	}
	uiSeconds = (muiTick - muiTimeTick) / HCP65_CRYSTAL_RATE;
	miTime += (int64)uiSeconds;
	muiTimeTick += uiSeconds * HCP65_CRYSTAL_RATE;
}


//////////////////////////////////////////////////////////////////////////
//
// UTI set: the copy holds the counters as they are.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ClockDevice::Freeze(void)
{
	int		i;

	Advance();
	mbWritten = false;
	for (i = 0; i < HCP65_CLOCK_REGISTERS; i++)
	{
		if (HCP65ClockIsTimeRegister(i))
		{
			mauiRegisters[i] = TimeRegister(i);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// UTI cleared after a write: the counters start from the copy, if it is a
// date in the mode the control register says; otherwise they stop.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65ClockDevice::Thaw(void)
{
	int		iSecond;
	int		iMinute;
	int		iHour;
	int		iDay;
	int		iMonth;
	int		iYear;
	int		iCentury;
	int		iWeekday;
	uint8	uiHours;
	int64	iDays;

	mbWritten = false;
	iSecond = HCP65ClockFromBCD(mauiRegisters[HCP65_CLOCK_SECONDS], 0, 59);
	iMinute = HCP65ClockFromBCD(mauiRegisters[HCP65_CLOCK_MINUTES], 0, 59);
	uiHours = mauiRegisters[HCP65_CLOCK_HOURS];
	if (mauiRegisters[HCP65_CLOCK_CONTROL] & HCP65_CLOCK_CONTROL_24)
	{
		iHour = (uiHours & HCP65_CLOCK_HOURS_PM) ? -1 : HCP65ClockFromBCD(uiHours, 0, 23);
	}
	else
	{
		iHour = HCP65ClockFromBCD((uint8)(uiHours & ~HCP65_CLOCK_HOURS_PM), 1, 12);
		if (iHour >= 0)
		{
			iHour = (iHour % 12) + ((uiHours & HCP65_CLOCK_HOURS_PM) ? 12 : 0);
		}
	}
	iMonth = HCP65ClockFromBCD(mauiRegisters[HCP65_CLOCK_MONTH], 1, 12);
	iYear = HCP65ClockFromBCD(mauiRegisters[HCP65_CLOCK_YEAR], 0, 99);
	iCentury = HCP65ClockFromBCD(mauiRegisters[HCP65_CLOCK_CENTURY], 0, 99);
	iWeekday = HCP65ClockFromBCD(mauiRegisters[HCP65_CLOCK_DAY_OF_WEEK], 1, 7);
	iDay = -1;
	if ((iMonth >= 0) && (iYear >= 0) && (iCentury >= 0))
	{
		iYear += iCentury * 100;
		iDay = HCP65ClockFromBCD(mauiRegisters[HCP65_CLOCK_DAY], 1, DaysInMonth(iYear, iMonth));
	}
	if ((iSecond < 0) || (iMinute < 0) || (iHour < 0) || (iDay < 0) || (iWeekday < 0))
	{
		mbRunning = false;
		return;
	}

	iDays = DaysFromCivil(iYear, iMonth, iDay);
	miTime = TimeFromCivil(iYear, iMonth, iDay, iHour, iMinute, iSecond);
	muiTimeTick = muiTick;
	miWeekdayOffset = (int)((iWeekday - 1 - ((iDays + 4) % 7) + 14) % 7);
	mbRunning = true;
}


//////////////////////////////////////////////////////////////////////////
//
// A time register as the counters have it (Advance first), in the mode
// the control register says; a stopped clock's is its copy.
//
//////////////////////////////////////////////////////////////////////////
uint8 CHCP65ClockDevice::TimeRegister(int iRegister)
{
	int64	iDays;
	int64	iSeconds;
	int64	iYear;
	int		iMonth;
	int		iDay;
	int		iHour;
	int		iHour12;

	if (!mbRunning)
	{
		return mauiRegisters[iRegister];
	}
	iSeconds = CivilFromTime(miTime, &iYear, &iMonth, &iDay);
	iDays = (miTime - iSeconds) / HCP65_CLOCK_SECONDS_PER_DAY;
	switch (iRegister)
	{
	case HCP65_CLOCK_SECONDS:
		return HCP65ClockToBCD((int)(iSeconds % 60));
	case HCP65_CLOCK_MINUTES:
		return HCP65ClockToBCD((int)((iSeconds / 60) % 60));
	case HCP65_CLOCK_HOURS:
		iHour = (int)(iSeconds / 3600);
		if (mauiRegisters[HCP65_CLOCK_CONTROL] & HCP65_CLOCK_CONTROL_24)
		{
			return HCP65ClockToBCD(iHour);
		}
		iHour12 = ((iHour % 12) == 0) ? 12 : (iHour % 12);
		return (uint8)(HCP65ClockToBCD(iHour12) | ((iHour >= 12) ? HCP65_CLOCK_HOURS_PM : 0));
	case HCP65_CLOCK_DAY:
		return HCP65ClockToBCD(iDay);
	case HCP65_CLOCK_DAY_OF_WEEK:
		return (uint8)((((iDays + 4) % 7 + 7 + miWeekdayOffset) % 7) + 1);
	case HCP65_CLOCK_MONTH:
		return HCP65ClockToBCD(iMonth);
	case HCP65_CLOCK_YEAR:
		return HCP65ClockToBCD((int)(iYear % 100));
	case HCP65_CLOCK_CENTURY:
		return HCP65ClockToBCD((int)((iYear / 100) % 100));
	default:
		return mauiRegisters[iRegister];
	}
}
