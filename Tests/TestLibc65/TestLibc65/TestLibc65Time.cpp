#include <string.h>
#include <time.h>
#include "BaseLib/Chars.h"
#include "TestLib/Assert.h"
#include "TestLibc65Context.h"


//The fields of a struct tm in declaration order.
struct STestLibc65Time
{
	int32	iSec;
	int32	iMin;
	int32	iHour;
	int32	iMDay;
	int32	iMon;
	int32	iYear;
	int32	iWDay;
	int32	iYDay;
	int32	iIsDst;
};


//////////////////////////////////////////////////////////////////////////
//
// Days from 1970-01-01 to iYear-iMonth-iDay (iMonth 1 to 12) in the proleptic Gregorian calendar.  Howard
// Hinnant's days_from_civil, so the expected times don't come from the code being tested.
//
//////////////////////////////////////////////////////////////////////////
static int64 TestLibc65DaysFromCivil(int64 iYear, int64 iMonth, int64 iDay)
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
// The UTC calendar time of iTime seconds since 1970-01-01, as gmtime should give it.
//
//////////////////////////////////////////////////////////////////////////
static void TestLibc65ExpectedTime(STestLibc65Time* psTime, int64 iTime)
{
	int64	iDays;
	int64	iSeconds;
	int64	iDayOfEra;
	int64	iEra;
	int64	iYearOfEra;
	int64	iDayOfYear;
	int64	iMonthIndex;
	int64	iYear;
	int64	iMonth;

	iDays = iTime / 86400;
	iSeconds = iTime % 86400;
	if (iSeconds < 0)
	{
		iSeconds += 86400;
		iDays--;
	}
	psTime->iSec = (int32)(iSeconds % 60);
	psTime->iMin = (int32)((iSeconds / 60) % 60);
	psTime->iHour = (int32)(iSeconds / 3600);
	psTime->iWDay = (int32)(((iDays + 4) % 7 + 7) % 7);

	//Howard Hinnant's civil_from_days.
	iDayOfEra = iDays + 719468;
	iEra = ((iDayOfEra >= 0) ? iDayOfEra : iDayOfEra - 146096) / 146097;
	iDayOfEra -= iEra * 146097;
	iYearOfEra = (iDayOfEra - iDayOfEra / 1460 + iDayOfEra / 36524 - iDayOfEra / 146096) / 365;
	iDayOfYear = iDayOfEra - (365 * iYearOfEra + iYearOfEra / 4 - iYearOfEra / 100);
	iMonthIndex = (5 * iDayOfYear + 2) / 153;
	psTime->iMDay = (int32)(iDayOfYear - (153 * iMonthIndex + 2) / 5 + 1);
	iMonth = (iMonthIndex < 10) ? iMonthIndex + 3 : iMonthIndex - 9;
	iYear = iYearOfEra + iEra * 400 + ((iMonth <= 2) ? 1 : 0);

	psTime->iMon = (int32)(iMonth - 1);
	psTime->iYear = (int32)(iYear - 1900);
	psTime->iYDay = (int32)(iDays - TestLibc65DaysFromCivil(iYear, 1, 1));
	psTime->iIsDst = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Checks the 9 struct tm fields written from uiIndex.
//
//////////////////////////////////////////////////////////////////////////
static void TestLibc65AssertTime(STestLibc65Time* psExpected, STestLibc65Run* psRun, size uiIndex)
{
	AssertInt(psExpected->iSec, TestLibc65Result(psRun, uiIndex + 0));
	AssertInt(psExpected->iMin, TestLibc65Result(psRun, uiIndex + 1));
	AssertInt(psExpected->iHour, TestLibc65Result(psRun, uiIndex + 2));
	AssertInt(psExpected->iMDay, TestLibc65Result(psRun, uiIndex + 3));
	AssertInt(psExpected->iMon, TestLibc65Result(psRun, uiIndex + 4));
	AssertInt(psExpected->iYear, TestLibc65Result(psRun, uiIndex + 5));
	AssertInt(psExpected->iWDay, TestLibc65Result(psRun, uiIndex + 6));
	AssertInt(psExpected->iYDay, TestLibc65Result(psRun, uiIndex + 7));
	AssertInt(psExpected->iIsDst, TestLibc65Result(psRun, uiIndex + 8));
}


//////////////////////////////////////////////////////////////////////////
//
// gmtime and localtime (UTC on the 65C64) of each time, and mktime back again: time_t is 64 bits, so from year 1
// to 9999.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65TimeGmtime(void)
{
	static const char*	aszUnits[] = { "time.cpp", NULL };
	static const int64	aiTimes[] =
	{
		0,				//1970-01-01, a Thursday
		86399,
		86400,
		-1,				//1969-12-31 23:59:59
		951782400,		//2000-02-29
		951868800,		//2000-03-01
		978307199,		//2000-12-31 23:59:59, day 365 of a leap year
		1700000000,
		2147483647,		//2038-01-19 03:14:07, the last second of a 32 bit time_t
		-2147483647 - 1,	//1901-12-13 20:45:52
		2147483648LL,		//2038-01-19 03:14:08
		-2147483649LL,
		4102444799LL,		//2099-12-31 23:59:59
		4107456000LL,		//2100-02-28: 2100 isn't a leap year
		4107542400LL,		//2100-03-01
		253402300799LL,		//9999-12-31 23:59:59
		-62135596800LL,		//0001-01-01 00:00:00
	};
	STestLibc65Run		sRun;
	STestLibc65Time		sExpected;
	CChars				szSource;
	size				uiTimes;
	size				i;

	uiTimes = sizeof(aiTimes) / sizeof(int64);
	szSource.Init("#include <time.h>\ntime_t gaTimes[] = {");
	for (i = 0; i < uiTimes; i++)
	{
		if (aiTimes[i] == -2147483647 - 1)
		{
			szSource.Append(" -2147483647LL - 1,");
		}
		else
		{
			szSource.Append(' ')->Append(aiTimes[i])->Append("LL,");
		}
	}
	szSource.Append(" };\n");
	szSource.Append(
		"void Write(long** pp, struct tm* ps)\n"
		"{\n"
		"	long* p = *pp;\n"
		"	*p++ = ps->tm_sec;\n"
		"	*p++ = ps->tm_min;\n"
		"	*p++ = ps->tm_hour;\n"
		"	*p++ = ps->tm_mday;\n"
		"	*p++ = ps->tm_mon;\n"
		"	*p++ = ps->tm_year;\n"
		"	*p++ = ps->tm_wday;\n"
		"	*p++ = ps->tm_yday;\n"
		"	*p++ = ps->tm_isdst;\n"
		"	*pp = p;\n"
		"}\n"
		"int main()\n"
		"{\n"
		"	long* p = (long*)0x100000;\n"
		"	struct tm s;\n");
	szSource.Append("\tfor (int i = 0; i < ")->Append((int)uiTimes)->Append("; i++)\n");
	szSource.Append(
		"	{\n"
		"		s = *gmtime(&gaTimes[i]);\n"
		"		Write(&p, &s);\n"
		"		Write(&p, localtime(&gaTimes[i]));\n"
		"		time_t t = mktime(&s);\n"
		"		*p++ = (long)t;\n"
		"		*p++ = (long)(t >> 32);\n"
		"	}\n"
		"	return 0;\n"
		"}\n");

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "", szSource.Text()));
	AssertTrue(TestLibc65Run(&sRun, 20000000));

	for (i = 0; i < uiTimes; i++)
	{
		TestLibc65ExpectedTime(&sExpected, aiTimes[i]);
		TestLibc65AssertTime(&sExpected, &sRun, 20 * i);
		TestLibc65AssertTime(&sExpected, &sRun, 20 * i + 9);
		AssertInt((int32)aiTimes[i], TestLibc65Result(&sRun, 20 * i + 18));
		AssertInt((int32)(aiTimes[i] >> 32), TestLibc65Result(&sRun, 20 * i + 19));
	}

	TestLibc65End(&sRun);
	szSource.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// mktime brings fields outside their ranges into them and sets tm_wday and tm_yday, as the C standard says.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65TimeMktimeNormalise(void)
{
	static const char*	aszUnits[] = { "time.cpp", NULL };
	STestLibc65Run		sRun;
	STestLibc65Time		sExpected;

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <time.h>\n"
		"void Write(long** pp, long lTime, struct tm* ps)\n"
		"{\n"
		"	long* p = *pp;\n"
		"	*p++ = lTime;\n"
		"	*p++ = ps->tm_sec;\n"
		"	*p++ = ps->tm_min;\n"
		"	*p++ = ps->tm_hour;\n"
		"	*p++ = ps->tm_mday;\n"
		"	*p++ = ps->tm_mon;\n"
		"	*p++ = ps->tm_year;\n"
		"	*p++ = ps->tm_wday;\n"
		"	*p++ = ps->tm_yday;\n"
		"	*p++ = ps->tm_isdst;\n"
		"	*pp = p;\n"
		"}\n"
		"int main()\n"
		"{\n"
		"	long* p = (long*)0x100000;\n"
		"	struct tm s;\n"
		"	time_t t;\n"
		"	s.tm_year = 99;\n"
		"	s.tm_mon = 12;\n"
		"	s.tm_mday = 0;\n"
		"	s.tm_hour = 25;\n"
		"	s.tm_min = -1;\n"
		"	s.tm_sec = 60;\n"
		"	s.tm_wday = 3;\n"
		"	s.tm_yday = 77;\n"
		"	s.tm_isdst = 0;\n"
		"	Write(&p, mktime(&s), &s);\n"
		"	s.tm_year = 100;\n"
		"	s.tm_mon = -1;\n"
		"	s.tm_mday = 1;\n"
		"	s.tm_hour = 0;\n"
		"	s.tm_min = 0;\n"
		"	s.tm_sec = 0;\n"
		"	Write(&p, mktime(&s), &s);\n"
		"	t = 5;\n"
		"	*p++ = (long)time(NULL);\n"
		"	*p++ = (long)time(&t);\n"
		"	*p++ = (long)t;\n"
		"	*p++ = (long)clock();\n"
		"	return 0;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 20000000));

	//1999-12-00 25:-1:60 is 2000-01-01 01:00:00, a Saturday.
	AssertInt(946688400, TestLibc65Result(&sRun, 0));
	TestLibc65ExpectedTime(&sExpected, 946688400);
	TestLibc65AssertTime(&sExpected, &sRun, 1);

	//Month -1 of 2000 is 1999-12.
	AssertInt(944006400, TestLibc65Result(&sRun, 10));
	TestLibc65ExpectedTime(&sExpected, 944006400);
	TestLibc65AssertTime(&sExpected, &sRun, 11);

	//There is no clock: the time is 0 and processor time is unavailable.
	AssertInt(0, TestLibc65Result(&sRun, 20));
	AssertInt(0, TestLibc65Result(&sRun, 21));
	AssertInt(0, TestLibc65Result(&sRun, 22));
	AssertInt(-1, TestLibc65Result(&sRun, 23));

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// gmtime gives NULL for a time more than 11,000,000 days from 1970 (its
// year wouldn't fit the W65C816's 16 bit int), and mktime gives -1 for one.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65TimeOutOfRange(void)
{
	static const char*	aszUnits[] = { "time.cpp", NULL };
	STestLibc65Run		sRun;
	STestLibc65Time		sExpected;

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <time.h>\n"
		"int main()\n"
		"{\n"
		"	long* p = (long*)0x100000;\n"
		"	struct tm s;\n"
		"	time_t t;\n"
		"	t = 11000000LL * 86400 + 86399;\n"
		"	*p++ = gmtime(&t) != NULL;\n"
		"	*p++ = gmtime(&t)->tm_year;\n"
		"	t++;\n"
		"	*p++ = gmtime(&t) == NULL;\n"
		"	t = -11000000LL * 86400;\n"
		"	*p++ = gmtime(&t) != NULL;\n"
		"	*p++ = gmtime(&t)->tm_year;\n"
		"	t--;\n"
		"	*p++ = gmtime(&t) == NULL;\n"
		"	s.tm_year = 30500;\n"
		"	s.tm_mon = 0;\n"
		"	s.tm_mday = 1;\n"
		"	s.tm_hour = 0;\n"
		"	s.tm_min = 0;\n"
		"	s.tm_sec = 0;\n"
		"	s.tm_isdst = 0;\n"
		"	t = mktime(&s);\n"
		"	*p++ = (long)t;\n"
		"	*p++ = (long)(t >> 32);\n"
		"	return 0;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 20000000));

	AssertInt(1, TestLibc65Result(&sRun, 0));
	TestLibc65ExpectedTime(&sExpected, 11000000LL * 86400);
	AssertInt(sExpected.iYear, TestLibc65Result(&sRun, 1));
	AssertInt(1, TestLibc65Result(&sRun, 2));
	AssertInt(1, TestLibc65Result(&sRun, 3));
	TestLibc65ExpectedTime(&sExpected, -11000000LL * 86400);
	AssertInt(sExpected.iYear, TestLibc65Result(&sRun, 4));
	AssertInt(1, TestLibc65Result(&sRun, 5));
	AssertInt(-1, TestLibc65Result(&sRun, 6));
	AssertInt(-1, TestLibc65Result(&sRun, 7));

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// The W65C816's clock sums at their edges (HCP65CleanupPlan1 T12):
// __TimeFromRegisters refuses registers that aren't BCD, the 31st of a 30
// day month, the 29th of February 2100, 1999 and 2200 (giving 1980-01-01,
// the time with no clock), and takes the 29th of February 2000, the
// clock's first second and its last, 2199-12-31 23:59:59;
// __TimeKernalSet refuses the second before the first and after the last
// before it asks the kernal (there is none, so the clock's own are "no
// clock").  On the 65C64 the program writes what the W65C816 gives.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65TimeClockRegisters(void)
{
	static const char*	aszUnits[] = { "time.cpp", NULL };
	static const int32	aiResults[] = { 19, 19, 19, 0, 0, 19, 19, 0 };
	static const int64	aiTimes[] = { 315532800LL, 315532800LL, 315532800LL, 951825600LL, 7258118399LL, 315532800LL, 315532800LL, 946684800LL };
	static const int32	aiSets[] = { 20, 20, 19, 19 };
	STestLibc65Run		sRun;
	size				i;

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <time.h>\n"
		"#if defined(__W65C816__)\n"
		"extern \"C\" unsigned short __TimeFromRegisters(const unsigned char* puiRegisters, time_t* ptTime) noexcept;\n"
		"extern \"C\" unsigned short __TimeKernalSet(time_t tTime) noexcept;\n"
		"static long* From(long* p, unsigned char s, unsigned char m, unsigned char h, unsigned char d, unsigned char o, unsigned char y, unsigned char c)\n"
		"{\n"
		"	unsigned char	a[8] = { s, m, h, d, 1, o, y, c };\n"
		"	time_t			t;\n"
		"	*p++ = __TimeFromRegisters(a, &t);\n"
		"	*p++ = (long)t;\n"
		"	*p++ = (long)(t >> 32);\n"
		"	return p;\n"
		"}\n"
		"#endif\n"
		"int main()\n"
		"{\n"
		"	long* p = (long*)0x100000;\n"
		"#if defined(__W65C816__)\n"
		"	p = From(p, 0x5A, 0x00, 0x00, 0x01, 0x01, 0x26, 0x20);\n"
		"	p = From(p, 0x00, 0x00, 0x00, 0x31, 0x04, 0x26, 0x20);\n"
		"	p = From(p, 0x00, 0x00, 0x00, 0x29, 0x02, 0x00, 0x21);\n"
		"	p = From(p, 0x00, 0x00, 0x12, 0x29, 0x02, 0x00, 0x20);\n"
		"	p = From(p, 0x59, 0x59, 0x23, 0x31, 0x12, 0x99, 0x21);\n"
		"	p = From(p, 0x59, 0x59, 0x23, 0x31, 0x12, 0x99, 0x19);\n"
		"	p = From(p, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x22);\n"
		"	p = From(p, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x20);\n"
		"	*p++ = __TimeKernalSet(946684799LL);\n"
		"	*p++ = __TimeKernalSet(7258118400LL);\n"
		"	*p++ = __TimeKernalSet(946684800LL);\n"
		"	*p++ = __TimeKernalSet(7258118399LL);\n"
		"#else\n"
		"	//No clock on the 65C64: what the W65C816 gives.\n"
		"	*p++ = 19L;\n"
		"	*p++ = 315532800L;\n"
		"	*p++ = 0L;\n"
		"	*p++ = 19L;\n"
		"	*p++ = 315532800L;\n"
		"	*p++ = 0L;\n"
		"	*p++ = 19L;\n"
		"	*p++ = 315532800L;\n"
		"	*p++ = 0L;\n"
		"	*p++ = 0L;\n"
		"	*p++ = 951825600L;\n"
		"	*p++ = 0L;\n"
		"	*p++ = 0L;\n"
		"	*p++ = -1331816193L;\n"
		"	*p++ = 1L;\n"
		"	*p++ = 19L;\n"
		"	*p++ = 315532800L;\n"
		"	*p++ = 0L;\n"
		"	*p++ = 19L;\n"
		"	*p++ = 315532800L;\n"
		"	*p++ = 0L;\n"
		"	*p++ = 0L;\n"
		"	*p++ = 946684800L;\n"
		"	*p++ = 0L;\n"
		"	*p++ = 20L;\n"
		"	*p++ = 20L;\n"
		"	*p++ = 19L;\n"
		"	*p++ = 19L;\n"
		"#endif\n"
		"	return 0;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 20000000));

	for (i = 0; i < 8; i++)
	{
		AssertInt(aiResults[i], TestLibc65Result(&sRun, i * 3));
		AssertInt((int32)(aiTimes[i] & 0xFFFFFFFF), TestLibc65Result(&sRun, i * 3 + 1));
		AssertInt((int32)(aiTimes[i] >> 32), TestLibc65Result(&sRun, i * 3 + 2));
	}
	for (i = 0; i < 4; i++)
	{
		AssertInt(aiSets[i], TestLibc65Result(&sRun, 24 + i));
	}

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// strftime gives what the host's does for every conversion but the zone's,
// round the ends of years, where the ISO week's year isn't the date's, and
// for noon and midnight.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65TimeStrftime(void)
{
	static const char*	aszUnits[] = { "time.cpp", NULL };
	static const char*	aszFormats[] =
	{
		"%a|%A|%b|%B|%h|%c|%C|%d|%D|%e|%F",
		"%g|%G|%V|%u|%U|%w|%W|%j|%y|%Y",
		"%H|%I|%m|%M|%n|%p|%r|%R|%S|%t|%T|%x|%X|%%",
		"%Ey %Od, plain",
	};
	static const int64	aiTimes[] =
	{
		0,				//1970-01-01, a Thursday: week 1
		43200,			//Noon
		46799,
		951782400,		//2000-02-29
		946684799,		//1999-12-31, a Friday: week 52
		946684800,		//2000-01-01, a Saturday: week 52 of 1999
		978307199,		//2000-12-31, a Sunday: week 52, day 366
		978307200,		//2001-01-01, a Monday: week 1
		1230768000,		//2009-01-01, a Thursday: week 1
		1262304000,		//2010-01-01, a Friday: week 53 of 2009
		1230681600,		//2008-12-31, a Wednesday: week 1 of 2009
		1356998399,		//2012-12-31, a Monday: week 1 of 2013
		1483228800,		//2017-01-01, a Sunday: week 52 of 2016
		1766500000,
		253402300799LL,	//9999-12-31 23:59:59
	};
	STestLibc65Run		sRun;
	STestLibc65Time		sExpected;
	CChars				szSource;
	struct tm			sTime;
	char				szExpected[256];
	const char*			szActual;
	size				uiTimes;
	size				uiFormats;
	size				uiLength;
	size				i;
	size				j;

	uiTimes = sizeof(aiTimes) / sizeof(int64);
	uiFormats = sizeof(aszFormats) / sizeof(const char*);
	szSource.Init("#include <time.h>\ntime_t gaTimes[] = {");
	for (i = 0; i < uiTimes; i++)
	{
		szSource.Append(' ')->Append(aiTimes[i])->Append("LL,");
	}
	szSource.Append(" };\nconst char* gaszFormats[] = {");
	for (j = 0; j < uiFormats; j++)
	{
		szSource.Append(" \"")->Append(aszFormats[j])->Append("\",");
	}
	szSource.Append(" };\nint main()\n{\n	long* p = (long*)0x100000;\n	char* sz = (char*)0x108000;\n");
	szSource.Append("	for (int i = 0; i < ")->Append((int)uiTimes)->Append("; i++)\n");
	szSource.Append("		for (int j = 0; j < ")->Append((int)uiFormats)->Append("; j++)\n");
	szSource.Append(
		"		{\n"
		"			*p++ = (long)strftime(sz, 256, gaszFormats[j], gmtime(&gaTimes[i]));\n"
		"			sz += 256;\n"
		"		}\n"
		"	return 0;\n"
		"}\n");

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "", szSource.Text()));
	AssertTrue(TestLibc65Run(&sRun, 40000000));

	for (i = 0; i < uiTimes; i++)
	{
		TestLibc65ExpectedTime(&sExpected, aiTimes[i]);
		memset(&sTime, 0, sizeof(struct tm));
		sTime.tm_sec = sExpected.iSec;
		sTime.tm_min = sExpected.iMin;
		sTime.tm_hour = sExpected.iHour;
		sTime.tm_mday = sExpected.iMDay;
		sTime.tm_mon = sExpected.iMon;
		sTime.tm_year = sExpected.iYear;
		sTime.tm_wday = sExpected.iWDay;
		sTime.tm_yday = sExpected.iYDay;
		for (j = 0; j < uiFormats; j++)
		{
			uiLength = strftime(szExpected, 256, aszFormats[j], &sTime);
			AssertTrue(uiLength > 0);
			szActual = TestLibc65Bytes(&sRun, (uint32)((i * uiFormats + j) * 256));
			AssertInt((int32)uiLength, TestLibc65Result(&sRun, i * uiFormats + j));
			AssertString(szExpected, szActual);
		}
	}

	TestLibc65End(&sRun);
	szSource.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// strftime's edges: a text that just fits with its 0, and one that doesn't,
// which gives 0 and writes no further; no room at all; an empty text; names
// for a day and month there aren't; a year before 0; a conversion there
// isn't; a % at the end; the zone, which is UTC here.  difftime is the
// seconds between two times, past 32 bits and below 0.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65TimeStrftimeEdges(void)
{
	static const char*	aszUnits[] = { "time.cpp", "softfloat65C64.asm", "softfloat.cpp", "string.cpp", "string65C64.asm", NULL };
	STestLibc65Run		sRun;

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <time.h>\n"
		"int main()\n"
		"{\n"
		"	long* p = (long*)0x100000;\n"
		"	char* sz = (char*)0x108000;\n"
		"	struct tm s;\n"
		"	time_t t;\n"
		"	t = 0;\n"
		"	s = *gmtime(&t);\n"
		"	for (int i = 0; i < 256; i++) sz[i] = '#';\n"
		"	*p++ = (long)strftime(sz, 11, \"%Y-%m-%d\", &s);\n"
		"	*p++ = (long)strftime(sz + 32, 10, \"%Y-%m-%d\", &s);\n"
		"	*p++ = (long)strftime(sz + 64, 0, \"%Y\", &s);\n"
		"	*p++ = (long)strftime(sz + 80, 16, \"\", &s);\n"
		"	*p++ = (long)strftime(sz + 96, 32, \"%q %z%Z %\", &s);\n"
		"	s.tm_wday = 7;\n"
		"	s.tm_mon = -1;\n"
		"	s.tm_year = -1905;\n"
		"	*p++ = (long)strftime(sz + 128, 32, \"%a %B %Y %C %y\", &s);\n"
		"	*p++ = (long)difftime(5, 2);\n"
		"	*p++ = (long)difftime(2, 5);\n"
		"	*p++ = (long)(difftime(5000000000LL, 1) / 1000.0);\n"
		"	return 0;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 20000000));

	AssertInt(10, TestLibc65Result(&sRun, 0));
	AssertString("1970-01-01", TestLibc65Bytes(&sRun, 0));
	AssertInt('#', *TestLibc65Bytes(&sRun, 11));
	AssertInt(0, TestLibc65Result(&sRun, 1));
	AssertInt('#', *TestLibc65Bytes(&sRun, 42));
	AssertInt(0, TestLibc65Result(&sRun, 2));
	AssertInt('#', *TestLibc65Bytes(&sRun, 64));
	AssertInt(0, TestLibc65Result(&sRun, 3));
	AssertString("", TestLibc65Bytes(&sRun, 80));
	AssertInt(9, TestLibc65Result(&sRun, 4));
	AssertString("%q +0000 ", TestLibc65Bytes(&sRun, 96));
	AssertInt(12, TestLibc65Result(&sRun, 5));
	AssertString("? ? -5 -1 95", TestLibc65Bytes(&sRun, 128));
	AssertInt(3, TestLibc65Result(&sRun, 6));
	AssertInt(-3, TestLibc65Result(&sRun, 7));
	AssertInt(4999999, TestLibc65Result(&sRun, 8));

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65Time(void)
{
	BeginTests();

	TestLibc65TimeGmtime();
	TestLibc65TimeMktimeNormalise();
	TestLibc65TimeOutOfRange();
	TestLibc65TimeClockRegisters();
	TestLibc65TimeStrftime();
	TestLibc65TimeStrftimeEdges();

	TestStatistics();
}

