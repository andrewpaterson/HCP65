//Libc65's locks (Kernal/ThreadsPlan.txt T7, D1 and question 10).  In a program with threads (__HCP65_THREADS__, which
//hcp65build gives every unit of a program whose own project defines it, Libc65's too) malloc and free, the exceptions'
//pool, stdio, atexit and host.cpp each hold one of these around what the program's threads share, and errno and the
//exceptions' own state are each thread's (LIBC65_THREAD).  A lock is taken with interrupts held off, which the kernal
//doesn't switch threads in, and a thread finding it held by another sleeps on it (the kernal's wait on an address);
//the thread holding it may take it again, as stdio's functions call each other (stdlibW65C816.asm's __Libc65Lock).
//Without threads (the 65C64, the kernal, Boot, the coprocessors and programs that don't ask) they are nothing.
#ifndef __LIBC65_LOCK_H__
#define __LIBC65_LOCK_H__
#include <stdint.h>


struct SLibc65Lock
{
	volatile uint16_t	uiWord;		//0 free, 1 held, 2 held and waited for.
	uint16_t			uiDepth;	//How many times its thread has taken it.
	uint32_t			uiOwner;	//The __ThreadDelta of the thread holding it.
};


#if defined(__HCP65_THREADS__)
extern "C" void	__Libc65Lock(SLibc65Lock* psLock) noexcept;
extern "C" void	__Libc65Unlock(SLibc65Lock* psLock) noexcept;


//Holds a lock until the end of its block, a throw out of it too.
class CLibc65Locked
{
protected:
	SLibc65Lock*	mpsLock;

public:
	CLibc65Locked(SLibc65Lock* psLock) noexcept : mpsLock(psLock) { __Libc65Lock(psLock); }
	~CLibc65Locked() { __Libc65Unlock(mpsLock); }
};


#define LIBC65_LOCKS				1
#define LIBC65_LOCK_DECLARE(Name)	static SLibc65Lock	Name;	//Written without a semicolon, as it is nothing without threads.
#define LIBC65_LOCK(Name)			CLibc65Locked	cLibc65Locked(&(Name))
#define LIBC65_THREAD				thread_local
#else
#define LIBC65_LOCKS				0
#define LIBC65_LOCK_DECLARE(Name)
#define LIBC65_LOCK(Name)
#define LIBC65_THREAD
#endif // __HCP65_THREADS__


#endif // __LIBC65_LOCK_H__
