#ifndef __HCP65_CLOCK_DEVICE_H__
#define __HCP65_CLOCK_DEVICE_H__
#include "HCP65Device.h"


#define HCP65_CLOCK_DEVICE_NAME			"Clock Device"
#define HCP65_CLOCK_DEVICE_SOCKET		2				//MPU0's device 2 on Mainboard Small and Full, shared with the Status Device.
#define HCP65_CLOCK_DEFAULT_START		1767225600LL	//2026-01-01 00:00:00 UTC: where a clock no one has set starts (Kernal/ClockPlan.txt Q4).
#define HCP65_CLOCK_SECONDS_PER_DAY		86400

//The BQ4802's registers, at offsets with A4 set (A0-A3 pick one; every 32 bytes alias them).  All BCD.
#define HCP65_CLOCK_A4					0x10
#define HCP65_CLOCK_SECONDS				0x0
#define HCP65_CLOCK_SECONDS_ALARM		0x1
#define HCP65_CLOCK_MINUTES				0x2
#define HCP65_CLOCK_MINUTES_ALARM		0x3
#define HCP65_CLOCK_HOURS				0x4				//D7 is PM in 12 hour mode.
#define HCP65_CLOCK_HOURS_ALARM			0x5
#define HCP65_CLOCK_DAY					0x6
#define HCP65_CLOCK_DAY_ALARM			0x7
#define HCP65_CLOCK_DAY_OF_WEEK			0x8				//1 to 7, Sunday 1.
#define HCP65_CLOCK_MONTH				0x9
#define HCP65_CLOCK_YEAR				0xA
#define HCP65_CLOCK_RATES				0xB				//WD2-0 (D6-D4), RS3-0 (D3-D0).
#define HCP65_CLOCK_ENABLES				0xC				//AIE, PIE, PWRIE, ABE (D3-D0).
#define HCP65_CLOCK_FLAGS				0xD				//AF, PF, PWRF, BVF (D3-D0); reading clears AF and PF.
#define HCP65_CLOCK_CONTROL				0xE				//UTI, STOP, 24/12, DSE (D3-D0).
#define HCP65_CLOCK_CENTURY				0xF
#define HCP65_CLOCK_REGISTERS			16

#define HCP65_CLOCK_FLAG_BVF			0x01
#define HCP65_CLOCK_CONTROL_DSE			0x01
#define HCP65_CLOCK_CONTROL_24			0x02
#define HCP65_CLOCK_CONTROL_STOP		0x04
#define HCP65_CLOCK_CONTROL_UTI			0x08
#define HCP65_CLOCK_HOURS_PM			0x80

#define HCP65_CLOCK_OPEN_BUS			0xFF			//The Status Device's half (A4 clear): it only latches writes.


//The Clock Device board (B8 on both mainboards): a BQ4802LY real time clock with its battery, on MPU0's device 2 with
//A4 set; A4 clear is the Status Device, a display that is only written, so a read there is the bus's pull-ups.  The
//mainboard makes it (CHCP65Mainboard, not the description's boards) and plugs it in on Mainboard Small and Full.
//
//It keeps time from the HCP65's 32.768kHz crystal ticks (as the chip counts its own crystal), so a run gives the same
//times every time; it starts from SetTime's time at the first tick it sees.  The chip's user registers are a copy of
//its counters made each second: UTI set freezes them, writes to the time registers while it is set go to the copy, and
//clearing it starts the counters from the copy if it was written.  A copy that isn't a date (a flat battery's, or BCD
//that isn't) stops the clock until a date is written.  12 hour mode, the alarm, rate and enable registers and the
//century are kept as the chip keeps them.  Not emulated: the alarm and periodic interrupts, the watchdog, power fail
//and battery backup (the emulated machine never loses power), and DSE's daylight saving.  Reset does nothing: the
//chip has no reset line and its battery keeps it.
//Design page: Docs/hcp65/design/hardware.md
class CHCP65ClockDevice : public CHCP65Device
{
protected:
	int64	miTime;					//The counters' time, UTC seconds since 1970, at muiTimeTick.
	uint64	muiTimeTick;			//The crystal tick miTime is at.
	uint64	muiTick;				//The tick CatchUp has reached.
	bool	mbTicking;				//muiTimeTick has been set from a tick seen.
	bool	mbRunning;				//The counters hold a date and count.
	bool	mbWritten;				//A time register was written while UTI was set.
	int		miWeekdayOffset;		//The day of week register less the date's (0 to 6): the chip only counts it.
	uint8	mauiRegisters[HCP65_CLOCK_REGISTERS];	//The user registers: the frozen copy, and the others.

public:
	void	Init(void);
	void	Kill(void) override;

	void	SetTime(int64 iTime, bool bBatteryGood);
	int64	GetTime(void);
	bool	IsRunning(void) const;

	uint8	Read(uint32 uiOffset) override;
	void	Write(uint32 uiOffset, uint8 uiValue) override;
	void	Reset(void) override;
	void	CatchUp(uint64 uiCycle) override;
	void	CatchUpTick(uint64 uiTick);

	static int64	DaysFromCivil(int64 iYear, int iMonth, int iDay);
	static void		CivilFromDays(int64 iDays, int64* piYear, int* piMonth, int* piDay);
	static int		DaysInMonth(int64 iYear, int iMonth);
	static int64	TimeFromCivil(int64 iYear, int iMonth, int iDay, int iHour, int iMinute, int iSecond);
	static int64	CivilFromTime(int64 iTime, int64* piYear, int* piMonth, int* piDay);

protected:
	void	Advance(void);
	void	Freeze(void);
	void	Thaw(void);
	uint8	TimeRegister(int iRegister);
};


#endif // __HCP65_CLOCK_DEVICE_H__
