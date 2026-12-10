//print.exe, TestHCP65KernalPrint's program: Libc65's stdout under the kernal (HCP65-IDE's TestBaseLibOnHCP65Plan.txt
//T3), which the test reads back from the UART Board's TTL port.  Lines of printf, puts and putchar; one longer than
//Libc65's line, which goes in two calls; one to stderr; and one with no newline, which goes when the program ends.
//With argument 1 it fails a check instead (T5): a line, one not ended, then BaseLib's BREAK(), Libc65's __Break.
//With argument 2 it fails one as TestLib's do (question 11): it goes on, unless a debugger watches, and exits with 2.
//With argument 3 it multiplies, through the maths tables (it is linked with them), and says if the products are right:
//STARTUP.TXT's program with no INIT before it, its UserStart has had the kernal load them (question 10).
//With argument 4 it ends with quick_exit(4) (CommonLibraries Cpp14CompliancePlan.txt D1 j): the at_quick_exit
//functions run, the last registered first, and the last of them leaves a line not ended, which _Exit writes; neither
//the atexit function nor the global's destructor runs.
//With argument 5 it works without the kernal, profiled by TestHCP65KernalProfile (HCP65-IDE's NextIDEWork.txt item 17
//step 3): PrintProfileWork calls PrintProfileFib(10) (177 calls, recursive) and PrintProfileLeaf 50 times, and the
//program ends with 5.
//With argument 6 it lists the boards (KernalDeviceInfo), a line each: the processor and socket, the name, the units
//and the driver file, as TestHCP65KernalFull reads them (Kernal/MultiprocessingPlan.txt C5: one list for the machine).
#include <stdio.h>
#include <stdlib.h>
#include "HCP65User.h"


extern "C" void	__Break(void) noexcept;
extern "C" void	__BreakGoesOnUnwatched(bool bGoOn) noexcept;


static bool	gbQuickExit = false;


//A global whose destructor prints once argument 4 has asked: quick_exit doesn't run it.
struct SPrintDestroyed
{
	~SPrintDestroyed()
	{
		if (gbQuickExit)
		{
			printf("Destroyed\n");
		}
	}
};
static SPrintDestroyed	gsPrintDestroyed;


static void PrintAtExit(void)
{
	printf("At exit\n");
}


static void PrintAtQuickExitFirst(void)
{
	fputs("Registered first, run last", stdout);
}


static void PrintAtQuickExitSecond(void)
{
	printf("Registered second, run first\n");
}


//Products of 16 bit numbers, the runtime's multiply (the maths tables' MULT), against shifts and adds.
static bool PrintProductsRight(void)
{
	uint16	uiX;
	uint16	uiA;
	uint16	uiB;
	uint16	uiShift;
	uint32	uiSum;
	uint32	uiAdd;
	int		i;

	uiX = (uint16)(KernalGetArgument() + 0x1234);
	for (i = 0; i < 200; i++)
	{
		uiX ^= (uint16)(uiX << 7);
		uiX ^= (uint16)(uiX >> 9);
		uiX ^= (uint16)(uiX << 8);
		uiA = uiX;
		uiB = (uint16)((uiX >> 5) ^ (uiX << 3));
		uiSum = 0;
		uiAdd = uiA;
		for (uiShift = uiB; uiShift != 0; uiShift >>= 1)
		{
			if (uiShift & 1)
			{
				uiSum += uiAdd;
			}
			uiAdd <<= 1;
		}
		if ((uint32)uiA * uiB != uiSum)
		{
			return false;
		}
	}
	return true;
}


//Argument 5's work: calls whose counts are known, none of them the kernal's.
__attribute__((noinline)) int PrintProfileFib(int n)
{
	if (n < 2)
	{
		return n;
	}
	return PrintProfileFib(n - 1) + PrintProfileFib(n - 2);
}


__attribute__((noinline)) int PrintProfileLeaf(int i)
{
	return (i * 3) ^ 0x55;
}


__attribute__((noinline)) int PrintProfileWork(void)
{
	int		iSum;
	int		i;

	iSum = PrintProfileFib(10);
	for (i = 0; i < 50; i++)
	{
		iSum += PrintProfileLeaf(i);
	}
	return iSum;
}


int main(void)
{
	int		i;

	if (KernalGetArgument() == 1)
	{
		printf("Failing a check\n");
		fputs("Not flushed yet", stdout);
		__Break();
		return 0;
	}
	if (KernalGetArgument() == 3)
	{
		printf(PrintProductsRight() ? "Products right\n" : "Products wrong\n");
		return 3;
	}
	if (KernalGetArgument() == 4)
	{
		gbQuickExit = true;
		atexit(PrintAtExit);
		at_quick_exit(PrintAtQuickExitFirst);
		at_quick_exit(PrintAtQuickExitSecond);
		printf("Before quick_exit\n");
		quick_exit(4);
	}
	if (KernalGetArgument() == 5)
	{
		return (PrintProfileWork() != 0) ? 5 : 6;
	}
	if (KernalGetArgument() == 6)
	{
		SKernalDeviceInfo	sInfo;
		uint16				uiIndex;

		for (uiIndex = 0; KernalDeviceInfo(uiIndex, &sInfo) == KERNAL_DEVICE_SUCCESS; uiIndex++)
		{
			printf("Board %u:%u %s, %u units, %s\n", (unsigned int)(sInfo.uiSlot >> KERNAL_DEVICE_PROCESSOR_SHIFT), (unsigned int)(sInfo.uiSlot & KERNAL_DEVICE_SOCKET_MASK),
				   sInfo.szName, (unsigned int)sInfo.uiNumUnits, sInfo.szDriverFile[0] ? sInfo.szDriverFile : "-");
		}
		return 0;
	}
	if (KernalGetArgument() == 2)
	{
		__BreakGoesOnUnwatched(true);
		printf("Failing a check\n");
		__Break();
		printf("Went on\n");
		return 2;
	}

	printf("Total Failed: %d\n", 0);
	for (i = 1; i <= 3; i++)
	{
		printf("Line %d of %d\n", i, 3);
	}
	puts("puts");
	fputs("stderr\n", stderr);
	for (i = 0; i < 150; i++)
	{
		putchar('a' + (i % 26));
	}
	putchar('\n');
	fputs("No newline at the end", stdout);
	return 0;
}
