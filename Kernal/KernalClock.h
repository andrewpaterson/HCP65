#ifndef __KERNAL_CLOCK_H__
#define __KERNAL_CLOCK_H__
#include <time.h>
#include "BaseLib/PrimitiveTypes.h"
#include "UserLib/HCP65User.h"
#include "KernalProcess.h"


//SKernalStatus's uiClock.
#define KERNAL_CLOCK_NONE			0		//No clock: not MPU0, or device 2 holds something else, or nothing.
#define KERNAL_CLOCK_SET			1		//Found, its battery good (KernalSetTime makes it so).
#define KERNAL_CLOCK_NOT_SET		2		//Found, but its battery was flat at start up: until it is set.

//The Clock Device's BQ4802 (MPU0's device 2, A4 set; Kernal/ClockPlan.txt): its registers, all BCD.
#define KERNAL_CLOCK_ADDRESS		0x110010
#define KERNAL_CLOCK_SECONDS		0x0
#define KERNAL_CLOCK_MINUTES		0x2
#define KERNAL_CLOCK_HOURS			0x4
#define KERNAL_CLOCK_DAY			0x6
#define KERNAL_CLOCK_DAY_OF_WEEK	0x8		//1 to 7, Sunday 1.
#define KERNAL_CLOCK_MONTH			0x9
#define KERNAL_CLOCK_YEAR			0xA
#define KERNAL_CLOCK_ENABLES		0xC		//AIE, PIE, PWRIE, ABE.
#define KERNAL_CLOCK_FLAGS			0xD		//AF, PF, PWRF, BVF; the top four bits read 0.
#define KERNAL_CLOCK_CONTROL		0xE		//UTI, STOP, 24/12, DSE; the top four bits read 0.
#define KERNAL_CLOCK_CENTURY		0xF

#define KERNAL_CLOCK_FLAG_BVF		0x01	//The battery is good.
#define KERNAL_CLOCK_RUN			0x06	//The control register as the kernal keeps it: 24 hour, STOP set (runs on its battery), no DSE.
#define KERNAL_CLOCK_UTI			0x08	//Holds the registers still, to read or set them.

#define KERNAL_CLOCK_FLOOR			315532800LL		//1980-01-01 00:00:00: the time with no clock, FAT's first date.


//The mainboard's real time clock: the Clock Device's BQ4802 on MPU0's device 2, kept in UTC (Kernal/ClockPlan.txt).
//It has no device ROM, so KernalClockInit finds it by what device 2 reads after the scan found nothing there: the
//control and flags registers' unused top bits read 0, where an empty bus reads $FF.  It puts it in 24 hour mode with
//no daylight saving and no interrupts, and never writes the time at start up.  Only MPU0 has it: a satellite's
//programs ask MPU0 (KernalProgramCall forwards their calls).  No lock: kernal code isn't preempted, and the clock's
//handful of accesses don't sleep.
//
//For programs the kernal only moves the clock's registers (KernalClockCall, MPU0's side of HCP65User.h's KernalGetTime
//and KernalSetTime), with UTI holding them still: the calendar's sums, BCD to time_t and back and whether the
//registers are a date, are Libc65's (time.cpp), in the program.  The kernal's own time() reads them itself and does
//the sums with Libc65's __TimeFromRegisters (KernalClockNow: Kernal/SeldomCodePlan.txt F1), and its
//localtime adds the zone, so the files it writes are dated in local time (BaseLib's FatTime.cpp); both are
//KernalClock.cpp's, which Libc65's weak ones, a program's way to the clock, give way to.  Without a set clock its
//time is 1980-01-01 00:00:00, FAT's first date.  The zone is the kernal's until a reset, 0 at start up; the Shell keeps it on the card
//(\OS\CLOCK.TXT), so the kernal has no file of its own for it.
//Design page: Docs/hcp65/design/kernal.md
void		KernalClockInit(void);
uint16		KernalClockCall(SKernalProgramCall* psCall);
extern "C" KERNAL_NO_INLINE void	KernalClockNow(time_t* ptTime);


#endif // __KERNAL_CLOCK_H__
