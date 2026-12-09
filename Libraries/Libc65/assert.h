//assert does nothing on the 65C64 and under the HCP65 kernal yet.  In a coprocessor program (__HCP65_COPROCESSOR__,
//CoprocessorPlan.txt Q4) a failed assert aborts, which fails the job the host set busy (COPROCESSOR_JOB_EXITED), unless
//NDEBUG is defined.
#ifndef __LIBC65_ASSERT_H__
#define __LIBC65_ASSERT_H__


#if defined(__HCP65_COPROCESSOR__) && !defined(NDEBUG)
#include <stdlib.h>
#define assert(x)	((x) ? (void)0 : abort())
#else
#define assert(x)	((void)0)
#endif


#endif // __LIBC65_ASSERT_H__
