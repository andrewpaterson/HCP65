#include <string.h>
#include "BaseLib/Chars.h"
#include "BaseLib/DataMemory.h"
#include "BaseLib/FileUtil.h"
#include "BaseLib/TextFile.h"
#include "HCP65Lib/HCP65ClockDevice.h"
#include "HCP65Lib/HCP65Mainboard.h"
#include "TestLib/Assert.h"
#include "TestHCP65Machine.h"


#define TEST_CLOCK_SECOND	((uint64)HCP65_CRYSTAL_RATE)


//////////////////////////////////////////////////////////////////////////
//
// The UTC time of a date and time.
//
//////////////////////////////////////////////////////////////////////////
static int64 TestHCP65ClockTime(int iYear, int iMonth, int iDay, int iHour, int iMinute, int iSecond)
{
	return CHCP65ClockDevice::TimeFromCivil(iYear, iMonth, iDay, iHour, iMinute, iSecond);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a Full Mainboard whose <Clock> starts at szStart is read
// (bGood), or refused, saying why.
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65MainboardClockStart(const char* szStart, bool bGood)
{
	CHCP65Mainboard	cMainboard;
	CChars			szText;
	CChars			szError;

	szText.Init("<Mainboard Type=\"Full\"><Clock Start=\"");
	szText.Append(szStart);
	szText.Append("\"/></Mainboard>");
	TestHCP65WriteFile("Output" _FS_ "MainboardClockStart.xml", szText.Text(), 0);
	szText.Kill();
	szError.Init();
	cMainboard.Init();
	AssertBool(bGood, cMainboard.Read("Output" _FS_ "MainboardClockStart.xml", &szError));
	AssertBool(!bGood, szError.Contains("Start"));
	cMainboard.Kill();
	szError.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The clock's register iRegister, at an offset with A4 set.
//
//////////////////////////////////////////////////////////////////////////
static uint8 TestHCP65ClockRead(CHCP65ClockDevice* pcClock, int iRegister)
{
	return pcClock->Read(HCP65_CLOCK_A4 | iRegister);
}


static void TestHCP65ClockWrite(CHCP65ClockDevice* pcClock, int iRegister, uint8 uiValue)
{
	pcClock->Write(HCP65_CLOCK_A4 | iRegister, uiValue);
}


//////////////////////////////////////////////////////////////////////////
//
// Sets the clock the way the datasheet says: UTI set, the time registers
// written (BCD), UTI cleared.  uiControl is the control register's other
// bits.
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65ClockSet(CHCP65ClockDevice* pcClock, uint8 uiControl, uint8 uiCentury, uint8 uiYear, uint8 uiMonth, uint8 uiDay, uint8 uiWeekday, uint8 uiHours, uint8 uiMinutes, uint8 uiSeconds)
{
	TestHCP65ClockWrite(pcClock, HCP65_CLOCK_CONTROL, (uint8)(uiControl | HCP65_CLOCK_CONTROL_UTI));
	TestHCP65ClockWrite(pcClock, HCP65_CLOCK_SECONDS, uiSeconds);
	TestHCP65ClockWrite(pcClock, HCP65_CLOCK_MINUTES, uiMinutes);
	TestHCP65ClockWrite(pcClock, HCP65_CLOCK_HOURS, uiHours);
	TestHCP65ClockWrite(pcClock, HCP65_CLOCK_DAY, uiDay);
	TestHCP65ClockWrite(pcClock, HCP65_CLOCK_DAY_OF_WEEK, uiWeekday);
	TestHCP65ClockWrite(pcClock, HCP65_CLOCK_MONTH, uiMonth);
	TestHCP65ClockWrite(pcClock, HCP65_CLOCK_YEAR, uiYear);
	TestHCP65ClockWrite(pcClock, HCP65_CLOCK_CENTURY, uiCentury);
	TestHCP65ClockWrite(pcClock, HCP65_CLOCK_CONTROL, uiControl);
}


//////////////////////////////////////////////////////////////////////////
//
// The date and time registers against the expected BCD.
//
//////////////////////////////////////////////////////////////////////////
static void TestHCP65ClockAssert(CHCP65ClockDevice* pcClock, uint8 uiCentury, uint8 uiYear, uint8 uiMonth, uint8 uiDay, uint8 uiWeekday, uint8 uiHours, uint8 uiMinutes, uint8 uiSeconds)
{
	AssertIntHex(uiSeconds, TestHCP65ClockRead(pcClock, HCP65_CLOCK_SECONDS));
	AssertIntHex(uiMinutes, TestHCP65ClockRead(pcClock, HCP65_CLOCK_MINUTES));
	AssertIntHex(uiHours, TestHCP65ClockRead(pcClock, HCP65_CLOCK_HOURS));
	AssertIntHex(uiDay, TestHCP65ClockRead(pcClock, HCP65_CLOCK_DAY));
	AssertIntHex(uiWeekday, TestHCP65ClockRead(pcClock, HCP65_CLOCK_DAY_OF_WEEK));
	AssertIntHex(uiMonth, TestHCP65ClockRead(pcClock, HCP65_CLOCK_MONTH));
	AssertIntHex(uiYear, TestHCP65ClockRead(pcClock, HCP65_CLOCK_YEAR));
	AssertIntHex(uiCentury, TestHCP65ClockRead(pcClock, HCP65_CLOCK_CENTURY));
}


//////////////////////////////////////////////////////////////////////////
//
// The days and dates either way, against dates worked out by hand.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65ClockCivil(void)
{
	int64	iYear;
	int		iMonth;
	int		iDay;

	AssertLong(0, CHCP65ClockDevice::DaysFromCivil(1970, 1, 1));
	AssertLong(11016, CHCP65ClockDevice::DaysFromCivil(2000, 2, 29));
	AssertLong(-1, CHCP65ClockDevice::DaysFromCivil(1969, 12, 31));
	AssertLong(1767225600, TestHCP65ClockTime(2026, 1, 1, 0, 0, 0));
	CHCP65ClockDevice::CivilFromDays(CHCP65ClockDevice::DaysFromCivil(2100, 3, 1) - 1, &iYear, &iMonth, &iDay);
	AssertLong(2100, iYear);
	AssertInt(2, iMonth);
	AssertInt(28, iDay);
	CHCP65ClockDevice::CivilFromDays(-719468, &iYear, &iMonth, &iDay);
	AssertLong(0, iYear);
	AssertInt(3, iMonth);
	AssertInt(1, iDay);

	AssertInt(29, CHCP65ClockDevice::DaysInMonth(2028, 2));
	AssertInt(28, CHCP65ClockDevice::DaysInMonth(2026, 2));
	AssertInt(28, CHCP65ClockDevice::DaysInMonth(2100, 2));
	AssertInt(29, CHCP65ClockDevice::DaysInMonth(2000, 2));
	AssertInt(31, CHCP65ClockDevice::DaysInMonth(2026, 12));
	AssertInt(30, CHCP65ClockDevice::DaysInMonth(2026, 11));
	AssertLong(14 * 3600 + 35 * 60 + 2, CHCP65ClockDevice::CivilFromTime(TestHCP65ClockTime(2026, 12, 11, 14, 35, 2), &iYear, &iMonth, &iDay));
	AssertLong(2026, iYear);
	AssertInt(12, iMonth);
	AssertInt(11, iDay);
	AssertLong(23 * 3600 + 59 * 60 + 59, CHCP65ClockDevice::CivilFromTime(-1, &iYear, &iMonth, &iDay));
	AssertLong(1969, iYear);
	AssertInt(12, iMonth);
	AssertInt(31, iDay);
}


//////////////////////////////////////////////////////////////////////////
//
// The clock counts a second each 32,768 crystal ticks from its time, in
// BCD and 24 hour mode, with Friday 2026-12-11 day 6 (Sunday 1); the A4
// clear half is the Status Device's open bus, and every 32 bytes alias
// the registers.  Unused bits read 0, and the flags can't be written.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65ClockCounts(void)
{
	CHCP65ClockDevice	cClock;

	cClock.Init();
	AssertLong(HCP65_CLOCK_DEFAULT_START, cClock.GetTime());
	cClock.SetTime(TestHCP65ClockTime(2026, 12, 11, 14, 35, 2), true);
	cClock.CatchUpTick(1000);
	TestHCP65ClockAssert(&cClock, 0x20, 0x26, 0x12, 0x11, 6, 0x14, 0x35, 0x02);
	AssertIntHex(HCP65_CLOCK_FLAG_BVF, TestHCP65ClockRead(&cClock, HCP65_CLOCK_FLAGS));
	AssertIntHex(HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP, TestHCP65ClockRead(&cClock, HCP65_CLOCK_CONTROL));

	cClock.CatchUpTick(1000 + TEST_CLOCK_SECOND - 1);
	AssertIntHex(0x02, TestHCP65ClockRead(&cClock, HCP65_CLOCK_SECONDS));
	cClock.CatchUpTick(1000 + TEST_CLOCK_SECOND);
	AssertIntHex(0x03, TestHCP65ClockRead(&cClock, HCP65_CLOCK_SECONDS));
	cClock.CatchUpTick(1000 + TEST_CLOCK_SECOND * (58 + 10 * 3600));
	TestHCP65ClockAssert(&cClock, 0x20, 0x26, 0x12, 0x12, 7, 0x00, 0x36, 0x00);
	AssertLong(TestHCP65ClockTime(2026, 12, 12, 0, 36, 0), cClock.GetTime());

	AssertIntHex(HCP65_CLOCK_OPEN_BUS, cClock.Read(HCP65_CLOCK_SECONDS));
	AssertIntHex(HCP65_CLOCK_OPEN_BUS, cClock.Read(0x0E));
	cClock.Write(HCP65_CLOCK_CONTROL, HCP65_CLOCK_CONTROL_UTI);
	AssertIntHex(HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP, TestHCP65ClockRead(&cClock, HCP65_CLOCK_CONTROL));
	AssertIntHex(0x12, cClock.Read(0x7FF0 | HCP65_CLOCK_MONTH));

	TestHCP65ClockWrite(&cClock, HCP65_CLOCK_ENABLES, 0xFF);
	AssertIntHex(0x0F, TestHCP65ClockRead(&cClock, HCP65_CLOCK_ENABLES));
	TestHCP65ClockWrite(&cClock, HCP65_CLOCK_RATES, 0xFF);
	AssertIntHex(0x7F, TestHCP65ClockRead(&cClock, HCP65_CLOCK_RATES));
	TestHCP65ClockWrite(&cClock, HCP65_CLOCK_SECONDS_ALARM, 0xC5);
	AssertIntHex(0xC5, TestHCP65ClockRead(&cClock, HCP65_CLOCK_SECONDS_ALARM));
	TestHCP65ClockWrite(&cClock, HCP65_CLOCK_FLAGS, 0x00);
	AssertIntHex(HCP65_CLOCK_FLAG_BVF, TestHCP65ClockRead(&cClock, HCP65_CLOCK_FLAGS));

	//Reset does nothing: the battery keeps it.
	cClock.Reset();
	AssertIntHex(0x0F, TestHCP65ClockRead(&cClock, HCP65_CLOCK_ENABLES));
	AssertLong(TestHCP65ClockTime(2026, 12, 12, 0, 36, 0), cClock.GetTime());
	cClock.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// UTI freezes the copy while the counters go on; time registers written
// while it is set start the counters when it clears, and ones written
// while it is clear are lost.  The century turns over into 2100, which
// isn't a leap year.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65ClockSetting(void)
{
	CHCP65ClockDevice	cClock;
	uint64				uiTick;

	cClock.Init();
	uiTick = 0;
	cClock.CatchUpTick(uiTick);
	TestHCP65ClockWrite(&cClock, HCP65_CLOCK_CONTROL, HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP | HCP65_CLOCK_CONTROL_UTI);
	uiTick += TEST_CLOCK_SECOND * 5;
	cClock.CatchUpTick(uiTick);
	TestHCP65ClockAssert(&cClock, 0x20, 0x26, 0x01, 0x01, 5, 0x00, 0x00, 0x00);
	TestHCP65ClockWrite(&cClock, HCP65_CLOCK_CONTROL, HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP);
	AssertIntHex(0x05, TestHCP65ClockRead(&cClock, HCP65_CLOCK_SECONDS));

	TestHCP65ClockWrite(&cClock, HCP65_CLOCK_MINUTES, 0x45);
	AssertIntHex(0x00, TestHCP65ClockRead(&cClock, HCP65_CLOCK_MINUTES));

	TestHCP65ClockSet(&cClock, HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP, 0x20, 0x99, 0x12, 0x31, 5, 0x23, 0x59, 0x58);
	TestHCP65ClockAssert(&cClock, 0x20, 0x99, 0x12, 0x31, 5, 0x23, 0x59, 0x58);
	uiTick += TEST_CLOCK_SECOND * 3;
	cClock.CatchUpTick(uiTick);
	TestHCP65ClockAssert(&cClock, 0x21, 0x00, 0x01, 0x01, 6, 0x00, 0x00, 0x01);
	AssertLong(TestHCP65ClockTime(2100, 1, 1, 0, 0, 1), cClock.GetTime());

	TestHCP65ClockSet(&cClock, HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP, 0x21, 0x00, 0x02, 0x28, 1, 0x23, 0x59, 0x59);
	uiTick += TEST_CLOCK_SECOND;
	cClock.CatchUpTick(uiTick);
	TestHCP65ClockAssert(&cClock, 0x21, 0x00, 0x03, 0x01, 2, 0x00, 0x00, 0x00);

	//A day of week that isn't the date's is kept, and counts on.
	TestHCP65ClockSet(&cClock, HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP, 0x20, 0x26, 0x12, 0x11, 2, 0x23, 0x59, 0x59);
	uiTick += TEST_CLOCK_SECOND;
	cClock.CatchUpTick(uiTick);
	AssertIntHex(3, TestHCP65ClockRead(&cClock, HCP65_CLOCK_DAY_OF_WEEK));
	cClock.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// 12 hour mode: D7 is PM, midnight 12 AM and noon 12 PM, both read and
// written.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65ClockTwelveHour(void)
{
	CHCP65ClockDevice	cClock;

	cClock.Init();
	cClock.SetTime(TestHCP65ClockTime(2026, 12, 11, 14, 35, 2), true);
	cClock.CatchUpTick(0);
	TestHCP65ClockWrite(&cClock, HCP65_CLOCK_CONTROL, HCP65_CLOCK_CONTROL_STOP);
	AssertIntHex(HCP65_CLOCK_HOURS_PM | 0x02, TestHCP65ClockRead(&cClock, HCP65_CLOCK_HOURS));
	cClock.SetTime(TestHCP65ClockTime(2026, 12, 11, 0, 5, 0), true);
	TestHCP65ClockWrite(&cClock, HCP65_CLOCK_CONTROL, HCP65_CLOCK_CONTROL_STOP);
	AssertIntHex(0x12, TestHCP65ClockRead(&cClock, HCP65_CLOCK_HOURS));
	cClock.SetTime(TestHCP65ClockTime(2026, 12, 11, 12, 5, 0), true);
	TestHCP65ClockWrite(&cClock, HCP65_CLOCK_CONTROL, HCP65_CLOCK_CONTROL_STOP);
	AssertIntHex(HCP65_CLOCK_HOURS_PM | 0x12, TestHCP65ClockRead(&cClock, HCP65_CLOCK_HOURS));

	TestHCP65ClockSet(&cClock, HCP65_CLOCK_CONTROL_STOP, 0x20, 0x26, 0x12, 0x11, 6, HCP65_CLOCK_HOURS_PM | 0x11, 0x00, 0x00);
	AssertLong(TestHCP65ClockTime(2026, 12, 11, 23, 0, 0), cClock.GetTime());
	TestHCP65ClockSet(&cClock, HCP65_CLOCK_CONTROL_STOP, 0x20, 0x26, 0x12, 0x11, 6, 0x12, 0x30, 0x00);
	AssertLong(TestHCP65ClockTime(2026, 12, 11, 0, 30, 0), cClock.GetTime());
	cClock.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A flat battery: BVF clear and registers of 0, not a date, so the clock
// is stopped until one is written; a copy that isn't a date (BCD out of
// range, the 29th of February 2100) stops it again.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65ClockFlat(void)
{
	CHCP65ClockDevice	cClock;

	cClock.Init();
	cClock.SetTime(TestHCP65ClockTime(2026, 12, 11, 14, 35, 2), false);
	cClock.CatchUpTick(0);
	AssertFalse(cClock.IsRunning());
	AssertIntHex(0, TestHCP65ClockRead(&cClock, HCP65_CLOCK_FLAGS));
	AssertIntHex(0, TestHCP65ClockRead(&cClock, HCP65_CLOCK_CONTROL));
	TestHCP65ClockAssert(&cClock, 0x00, 0x00, 0x00, 0x00, 0, 0x00, 0x00, 0x00);
	cClock.CatchUpTick(TEST_CLOCK_SECOND * 10);
	AssertIntHex(0x00, TestHCP65ClockRead(&cClock, HCP65_CLOCK_SECONDS));

	TestHCP65ClockSet(&cClock, HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP, 0x20, 0x26, 0x12, 0x11, 6, 0x14, 0x35, 0x02);
	AssertTrue(cClock.IsRunning());
	cClock.CatchUpTick(TEST_CLOCK_SECOND * 12);
	AssertIntHex(0x04, TestHCP65ClockRead(&cClock, HCP65_CLOCK_SECONDS));
	AssertIntHex(0, TestHCP65ClockRead(&cClock, HCP65_CLOCK_FLAGS));

	TestHCP65ClockSet(&cClock, HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP, 0x20, 0x26, 0x13, 0x11, 6, 0x14, 0x35, 0x02);
	AssertFalse(cClock.IsRunning());
	AssertIntHex(0x13, TestHCP65ClockRead(&cClock, HCP65_CLOCK_MONTH));
	TestHCP65ClockSet(&cClock, HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP, 0x21, 0x00, 0x02, 0x29, 2, 0x00, 0x00, 0x00);
	AssertFalse(cClock.IsRunning());
	TestHCP65ClockSet(&cClock, HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP, 0x20, 0x26, 0x12, 0x11, 6, 0x24, 0x00, 0x00);
	AssertFalse(cClock.IsRunning());
	TestHCP65ClockSet(&cClock, HCP65_CLOCK_CONTROL_24 | HCP65_CLOCK_CONTROL_STOP, 0x20, 0x26, 0x12, 0x1A, 6, 0x00, 0x00, 0x00);
	AssertFalse(cClock.IsRunning());
	cClock.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The mainboard's clock: plugged into MPU0's device 2 on Small and Full,
// not Any; the <Clock> tag's start and battery, kept when written; its
// errors.  A program reads it at $110010 and sees it count with the
// crystal.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65ClockMainboard(void)
{
	CHCP65Mainboard		cMainboard;
	CHCP65				cHCP65;
	CChars				szError;
	CFileUtil			cFileUtil;
	CTextFile			cText;

	static const uint8 auiReadSeconds[] = {
		0x18, 0xFB,					//8000 clc  xce
		0xAF, 0x10, 0x00, 0x11,		//8002 lda $110010	The clock's seconds.
		0x8D, 0x00, 0x83,			//8006 sta $8300
		0x80, 0xF7 };				//8009 bra $8002

	DataMemoryInit();
	szError.Init();
	cFileUtil.TouchDir("Output");

	TestHCP65WriteFile("Output" _FS_ "MainboardClock.xml",
		"<Mainboard Type=\"Small\">"
		"<Processor><Board Socket=\"18\" Type=\"Memory Board\"/></Processor>"
		"<Clock Start=\"2026-12-11T14:35:02\" Battery=\"Flat\"/>"
		"</Mainboard>", 0);
	cMainboard.Init();
	cMainboard.SetClockStart(TestHCP65ClockTime(2030, 1, 1, 0, 0, 0));
	AssertTrue(cMainboard.Read("Output" _FS_ "MainboardClock.xml", &szError));
	AssertString("", szError.Text());
	AssertTrue(cMainboard.HasClockDevice());
	AssertFalse(cMainboard.GetClockDevice()->IsRunning());
	AssertTrue(cMainboard.Write("Output" _FS_ "MainboardClockWritten.xml", &szError));
	cText.Init();
	AssertTrue(cText.Read("Output" _FS_ "MainboardClockWritten.xml"));
	AssertTrue(strstr(cText.Text(), "<Clock Start=\"2026-12-11T14:35:02\" Battery=\"Flat\"/>") != NULL);
	cText.Kill();
	cMainboard.Kill();

	//Without a <Clock> tag it starts at the program's time, with a good battery; the tag's Start alone keeps it good.
	TestHCP65WriteFile("Output" _FS_ "MainboardClock.xml", "<Mainboard Type=\"Small\"/>", 0);
	cMainboard.Init();
	AssertTrue(cMainboard.Read("Output" _FS_ "MainboardClock.xml", &szError));
	AssertLong(HCP65_CLOCK_DEFAULT_START, cMainboard.GetClockDevice()->GetTime());
	cMainboard.SetClockStart(TestHCP65ClockTime(2030, 1, 1, 0, 0, 0));
	AssertLong(TestHCP65ClockTime(2030, 1, 1, 0, 0, 0), cMainboard.GetClockDevice()->GetTime());
	AssertTrue(cMainboard.Write("Output" _FS_ "MainboardClockWritten.xml", &szError));
	cText.Init();
	AssertTrue(cText.Read("Output" _FS_ "MainboardClockWritten.xml"));
	AssertTrue(strstr(cText.Text(), "<Clock") == NULL);
	cText.Kill();
	cMainboard.Kill();

	TestHCP65WriteFile("Output" _FS_ "MainboardClockBad.xml", "<Mainboard Type=\"Any\"><Clock/></Mainboard>", 0);
	cMainboard.Init();
	AssertFalse(cMainboard.Read("Output" _FS_ "MainboardClockBad.xml", &szError));
	AssertTrue(szError.Contains("Clock Device"));
	cMainboard.Kill();
	szError.Set("");
	TestHCP65MainboardClockStart("2026-02-30T00:00:00", false);
	TestHCP65MainboardClockStart("2026-02-29T00:00:00", false);
	TestHCP65MainboardClockStart("2028-02-29T00:00:00", true);
	TestHCP65MainboardClockStart("2100-02-29T00:00:00", false);
	TestHCP65MainboardClockStart("2026-12-11T14:35:02Z", false);
	TestHCP65MainboardClockStart("2026-12-11", false);
	TestHCP65WriteFile("Output" _FS_ "MainboardClockBad.xml", "<Mainboard Type=\"Small\"><Clock Battery=\"Low\"/></Mainboard>", 0);
	cMainboard.Init();
	AssertFalse(cMainboard.Read("Output" _FS_ "MainboardClockBad.xml", &szError));
	AssertTrue(szError.Contains("Battery"));
	cMainboard.Kill();
	szError.Set("");

	//Any has no clock in device 2; Small has, and a program reads it counting.
	TestHCP65WriteFile("Output" _FS_ "MainboardClock.xml", "<Mainboard Type=\"Any\"/>", 0);
	cMainboard.Init();
	AssertTrue(cMainboard.Read("Output" _FS_ "MainboardClock.xml", &szError));
	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	AssertTrue(cMainboard.PlugIn(&cHCP65));
	AssertNull(cHCP65.GetDevice(HCP65_CLOCK_DEVICE_SOCKET));
	cHCP65.Kill();
	cMainboard.Kill();

	TestHCP65WriteFile("Output" _FS_ "MainboardClock.xml", "<Mainboard Type=\"Small\"><Clock Start=\"2026-12-11T14:35:02\"/></Mainboard>", 0);
	cMainboard.Init();
	AssertTrue(cMainboard.Read("Output" _FS_ "MainboardClock.xml", &szError));
	cHCP65.Init(TEST_HCP65_MACHINE_CLOCK_RATE);
	TestHCP65Program(&cHCP65, auiReadSeconds, sizeof(auiReadSeconds));
	AssertTrue(cMainboard.PlugIn(&cHCP65));
	AssertTrue(cMainboard.GetClockDevice() == cHCP65.GetDevice(HCP65_CLOCK_DEVICE_SOCKET));
	cHCP65.Reset();
	cHCP65.Run(1000);
	AssertIntHex(0x02, cHCP65.GetMPURAM()[0x8300]);
	cHCP65.Run(TEST_HCP65_MACHINE_CLOCK_RATE * 3);
	AssertIntHex(0x05, cHCP65.GetMPURAM()[0x8300]);
	cHCP65.Kill();
	cMainboard.Kill();

	szError.Kill();
	DataMemoryKill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65Clock(void)
{
	BeginTests();

	TestHCP65ClockCivil();
	TestHCP65ClockCounts();
	TestHCP65ClockSetting();
	TestHCP65ClockTwelveHour();
	TestHCP65ClockFlat();
	TestHCP65ClockMainboard();

	TestStatistics();
}
