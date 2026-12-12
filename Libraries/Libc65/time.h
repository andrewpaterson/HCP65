//Time: UTC from the HCP65 kernal's real time clock, and local time with its zone (time.cpp).
#ifndef __LIBC65_TIME_H__
#define __LIBC65_TIME_H__
#include <stddef.h>


#define CLOCKS_PER_SEC	1000


typedef long long	time_t;		//64 bits, so dates go on past 2038 (Kernal/ClockPlan.txt Q2).
typedef long		clock_t;


struct tm
{
	int		tm_sec;
	int		tm_min;
	int		tm_hour;
	int		tm_mday;
	int		tm_mon;
	int		tm_year;
	int		tm_wday;
	int		tm_yday;
	int		tm_isdst;
};


//An extension: the HCP65 kernal's timer's ticks since the program's processor started, __TIME_KERNAL_TICKS_PER_SECOND
//a second (HCP65User.h's KernalGetTicks and KERNAL_TICKS_PER_SECOND); 0 where there is no kernal.
#define __TIME_KERNAL_TICKS_PER_SECOND		256


extern "C"
{
unsigned long	__TimeKernalTicks(void) noexcept;
time_t		time(time_t* ptTime) noexcept;
clock_t		clock(void) noexcept;
struct tm*	localtime(const time_t* ptTime) noexcept;
struct tm*	gmtime(const time_t* ptTime) noexcept;
time_t		mktime(struct tm* psTime) noexcept;
double		difftime(time_t tEnd, time_t tStart) noexcept;
size_t		strftime(char* szDest, size_t uiMax, const char* szFormat, const struct tm* psTime) noexcept;
}


#endif // __LIBC65_TIME_H__
