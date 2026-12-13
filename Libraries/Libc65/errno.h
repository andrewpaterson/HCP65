//Error numbers for the 65C64.  errno is in stdlib.cpp.
#ifndef __LIBC65_ERRNO_H__
#define __LIBC65_ERRNO_H__


#define EDOM		33
#define ERANGE		34
#define EINVAL		22
#define ENOMEM		12


#if defined(__HCP65_THREADS__)
extern thread_local int	errno;		//Each thread's own in a program with threads (libc65lock.h).
#else
extern int	errno;
#endif // __HCP65_THREADS__


#endif // __LIBC65_ERRNO_H__
