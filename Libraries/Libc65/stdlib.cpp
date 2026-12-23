//Memory allocation and general functions for the 65C64, in C++ for the 65C64 generator.
#include <stdlib.h>
#include <cstdlib>
#include <string.h>
#include <limits.h>
#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <inttypes.h>
#include <libc65lock.h>
#include "BaseLib/TrueMallocator.h"
#if defined(__W65C816__)
#include <new>
#include "BaseLib/BankMallocator.h"
#endif // __W65C816__


LIBC65_THREAD int	errno = 0;

//malloc, calloc, realloc and free's lock in a program with threads (libc65lock.h).
LIBC65_LOCK_DECLARE(gsHeapLock)


//The heap is 0008:0000 to 000F:FFFF, or from 0020:0000 (or the end of a program that goes past it) to the top of
//memory when the memory size register (00FF:0300) says there is more than 2MB, or from 0100:0000 (past the devices'
//page) when there is more than 16MB.
//BaseLib's CTrueMallocator manages it: malloc and free take the same time however many blocks there are, and freed
//blocks are joined to the free blocks either side of them.  On the W65C816 it is by banks (below), and under the HCP65
//kernal its banks are the kernal's.
#define HEAP_START			0x80000
#define HEAP_END			0x100000
#define HIGH_HEAP_START		0x200000
#define DEVICES_START		0xFF0000		//The devices' page, 00FF:0000 to 00FF:FFFF, is never memory.
#define DEVICES_END			0x1000000
#define MEMORY_SIZE			(*(volatile uint32_t*)0x00FF0300)


//The linker's __end: the end of the program.
extern "C" char		_end;


//The start up's InitHeap and the kernal share one copy (the kernal is in ROM).
extern "C" void __HeapInit(void* pvStart, uint32_t uiBytes) __attribute__((noinline));


//Where the heap is, from the memory size register.
static void HeapRange(uint32_t* puiStart, uint32_t* puiEnd)
{
	uint32_t	uiMemorySize;
	uint32_t	uiStart;

	uiMemorySize = MEMORY_SIZE;
	if (uiMemorySize > DEVICES_END)
	{
		*puiStart = DEVICES_END;
		*puiEnd = uiMemorySize;
	}
	else if (uiMemorySize > HIGH_HEAP_START)
	{
		//After the program if it goes past 0020:0000.
		uiStart = (uint32_t)&_end;
		*puiStart = (uiStart > HIGH_HEAP_START) ? ((uiStart + 15) & ~(uint32_t)15) : HIGH_HEAP_START;
		*puiEnd = (uiMemorySize < DEVICES_START) ? uiMemorySize : DEVICES_START;
	}
	else
	{
		*puiStart = HEAP_START;
		*puiEnd = HEAP_END;
	}
}


#if defined(__W65C816__)
//On the W65C816 the heap is by banks (CppCompilerLib/Size16Plan.txt), so no block crosses a 64KB bank: an index
//register reaches all of one from its start.  BaseLib's CBankMallocator has it: a CTrueMallocator region for each bank
//small blocks are in, taken from the bottom and given back when they empty (but one kept spare), and whole banks of
//their own, from the top, for what doesn't fit a bank.  Under the HCP65 kernal (its heap block at 00FF:0300 has
//HEAP_MARKER) the heap's banks are mapped into the program as it needs them and unmapped as they empty, with the
//kernal's system calls; elsewhere all of the heap's memory is there from the start.  A coprocessor program
//(__HCP65_COPROCESSOR__, which CCPP65Builder::SetCoprocessor defines) has no kernal: its start up gives the heap its
//memory (HCP65/Coprocessor's CoprocStart.asm, with __HeapInit), and stdlibW65C816.asm, the kernal calls, isn't linked.
#define HEAP_BANK_SIZE			0x10000
#define HEAP_SPARE_BANKS		1

//HCP65User.h's SKernalHeapInfo after the memory size, and the system calls that map and unmap the heap's banks (Libc65
//doesn't use HCP65/User).  The maths tables' banks are never the heap's.
#define HEAP_INFO_MARKER		(*(volatile uint32_t*)0x00FF0304)
#define HEAP_INFO_START			(*(volatile uint32_t*)0x00FF0308)
#define HEAP_INFO_END			(*(volatile uint32_t*)0x00FF030C)
#define HEAP_MARKER				0x50414548
#define HEAP_TABLES_START		0xFB0000		//A process's address (HCP65User.h's KERNAL_MATH_MULT_ADDRESS); the kernal's heap ends there.
#define HEAP_TABLES_SIZE		0x40000
#define HEAP_CALL_MAP_BANKS		5
#define HEAP_CALL_UNMAP_BANKS	6

struct SHeapSystemCall
{
	uint16_t	uiCall;
	uint16_t	uiIndex;		//How many banks.
	uint32_t	uiPath;
	uint32_t	uiAddress;		//The first bank's.
	uint32_t	uiLength;
	uint32_t	uiResult;
};

#if !defined(__HCP65_COPROCESSOR__)
//stdlibW65C816.asm: COP 13, the kernal's system call.
extern "C" uint16_t	__HeapSystemCall(SHeapSystemCall* psCall) noexcept;


//The kernal's banks: mapped and unmapped.
class CHeapKernalBanks : public CBankSource
{
public:
	bool	Acquire(void* pvBank, size uiCount) override;
	void	Release(void* pvBank, size uiCount) override;
};


static uint16_t HeapBankCall(uint16_t uiCall, void* pvBank, size uiCount)
{
	SHeapSystemCall	sCall;

	memset(&sCall, 0, sizeof(SHeapSystemCall));
	sCall.uiCall = uiCall;
	sCall.uiIndex = (uint16_t)uiCount;
	sCall.uiAddress = (uint32_t)pvBank;
	return __HeapSystemCall(&sCall);
}


bool CHeapKernalBanks::Acquire(void* pvBank, size uiCount)
{
	return HeapBankCall(HEAP_CALL_MAP_BANKS, pvBank, uiCount) == 0;
}


void CHeapKernalBanks::Release(void* pvBank, size uiCount)
{
	HeapBankCall(HEAP_CALL_UNMAP_BANKS, pvBank, uiCount);
}
#endif // !__HCP65_COPROCESSOR__


CBankMallocator			gcHeap;
bool					gbHeap = false;

#if !defined(__HCP65_COPROCESSOR__)
//Made when the heap is (not a global with a constructor: malloc can be called by another global's).
static uint8_t			gauiHeapKernalBanks[sizeof(CHeapKernalBanks)];
#endif // !__HCP65_COPROCESSOR__

//malloc, calloc, realloc and free share one copy of each (the kernal is in ROM).
static void*		HeapMalloc(uint32_t uiBytes) __attribute__((noinline));
static void			HeapFree(void* pv) __attribute__((noinline));


//The heap over uiBytes from pvStart, all of it there (Libc65's start up, and the kernal's for MPU RAM).
extern "C" void __HeapInit(void* pvStart, uint32_t uiBytes)
{
	gcHeap.Init(pvStart, uiBytes, HEAP_BANK_SIZE, NULL, HEAP_SPARE_BANKS, false);
	gbHeap = true;
}


static void InitHeap(void)
{
	uint32_t			uiStart;
	uint32_t			uiEnd;

#if !defined(__HCP65_COPROCESSOR__)
	CHeapKernalBanks*	pcBanks;

	if (HEAP_INFO_MARKER == HEAP_MARKER)
	{
		uiStart = HEAP_INFO_START;
		uiEnd = HEAP_INFO_END;
		pcBanks = new (gauiHeapKernalBanks) CHeapKernalBanks();
		gcHeap.Init((void*)uiStart, uiEnd - uiStart, HEAP_BANK_SIZE, pcBanks, HEAP_SPARE_BANKS, false);
		if ((uiStart < HEAP_TABLES_START + HEAP_TABLES_SIZE) && (uiEnd > HEAP_TABLES_START))
		{
			gcHeap.Reserve((void*)HEAP_TABLES_START, HEAP_TABLES_SIZE);
		}
		gbHeap = true;
		return;
	}
#endif // !__HCP65_COPROCESSOR__

	HeapRange(&uiStart, &uiEnd);
	//No more banks than CBankMallocator has room for.
	if ((uiEnd - (uiStart & ~(uint32_t)(HEAP_BANK_SIZE - 1))) > (uint32_t)BANK_MALLOCATOR_MAX_BANKS * HEAP_BANK_SIZE)
	{
		uiEnd = (uiStart & ~(uint32_t)(HEAP_BANK_SIZE - 1)) + (uint32_t)BANK_MALLOCATOR_MAX_BANKS * HEAP_BANK_SIZE;
	}
	__HeapInit((void*)uiStart, uiEnd - uiStart);
}


static void* HeapMalloc(uint32_t uiBytes)
{
	LIBC65_LOCK(gsHeapLock);
	if (!gbHeap)
	{
		InitHeap();
	}
	return gcHeap.Malloc(uiBytes);
}


static void HeapFree(void* pv)
{
	LIBC65_LOCK(gsHeapLock);
	gcHeap.Free(pv);
}


static void* HeapRealloc(void* pv, uint32_t uiBytes)
{
	LIBC65_LOCK(gsHeapLock);
	if (!gbHeap)
	{
		InitHeap();
	}
	return gcHeap.Realloc(pv, uiBytes);
}


void* malloc32(unsigned long ulBytes) noexcept
{
	return HeapMalloc(ulBytes);
}


void* calloc32(unsigned long ulCount, unsigned long ulBytes) noexcept
{
	void*	pv;

	//ulCount * ulBytes must not wrap.
	if ((ulBytes != 0) && (ulCount > 0xFFFFFFFFUL / ulBytes))
	{
		return NULL;
	}
	pv = HeapMalloc(ulCount * ulBytes);
	if (pv)
	{
		memset32(pv, 0, ulCount * ulBytes);
	}
	return pv;
}


void* realloc32(void* pv, unsigned long ulBytes) noexcept
{
	return HeapRealloc(pv, ulBytes);
}

#else
CTrueMallocator		gcHeap;
bool				gbHeap = false;


extern "C" void __HeapInit(void* pvStart, uint32_t uiBytes)
{
	gcHeap.Init(pvStart, uiBytes);
	gbHeap = true;
}


static void InitHeap(void)
{
	uint32_t	uiStart;
	uint32_t	uiEnd;

	HeapRange(&uiStart, &uiEnd);
	__HeapInit((void*)uiStart, uiEnd - uiStart);
}


static void* HeapMalloc(uint32_t uiBytes)
{
	LIBC65_LOCK(gsHeapLock);
	if (!gbHeap)
	{
		InitHeap();
	}
	return gcHeap.Malloc(uiBytes);
}


static void HeapFree(void* pv)
{
	LIBC65_LOCK(gsHeapLock);
	gcHeap.Free(pv);
}


static void* HeapRealloc(void* pv, uint32_t uiBytes)
{
	LIBC65_LOCK(gsHeapLock);
	if (!gbHeap)
	{
		InitHeap();
	}
	return gcHeap.Realloc(pv, uiBytes);
}
#endif // __W65C816__


void* malloc(size_t uiBytes) noexcept
{
	return HeapMalloc(uiBytes);
}


void free(void* pv) noexcept
{
	HeapFree(pv);
}


void* calloc(size_t uiCount, size_t uiBytes) noexcept
{
	void*	pv;

	//uiCount * uiBytes must not wrap.
	if ((uiBytes != 0) && (uiCount > (size_t)-1 / uiBytes))
	{
		return NULL;
	}
	pv = malloc(uiCount * uiBytes);
	if (pv)
	{
		memset(pv, 0, uiCount * uiBytes);
	}
	return pv;
}


void* realloc(void* pv, size_t uiBytes) noexcept
{
	return HeapRealloc(pv, uiBytes);
}


//There is no environment: no name has a value.
char* getenv(const char* szName) noexcept
{
	(void)szName;
	return NULL;
}


int abs(int i) noexcept
{
	return (i < 0) ? -i : i;
}


long labs(long i) noexcept
{
	return (i < 0) ? -i : i;
}


long long llabs(long long i) noexcept
{
	return (i < 0) ? -i : i;
}


//The quotient rounded toward zero and the remainder with the numerator's sign, as / and % give them.
div_t div(int iNumerator, int iDenominator) noexcept
{
	div_t	sResult;

	sResult.quot = iNumerator / iDenominator;
	sResult.rem = iNumerator % iDenominator;
	return sResult;
}


ldiv_t ldiv(long iNumerator, long iDenominator) noexcept
{
	ldiv_t	sResult;

	sResult.quot = iNumerator / iDenominator;
	sResult.rem = iNumerator % iDenominator;
	return sResult;
}


lldiv_t lldiv(long long iNumerator, long long iDenominator) noexcept
{
	lldiv_t	sResult;

	sResult.quot = iNumerator / iDenominator;
	sResult.rem = iNumerator % iDenominator;
	return sResult;
}


//inttypes.h's: intmax_t is long long on both targets.
intmax_t imaxabs(intmax_t i) noexcept
{
	return (i < 0) ? -i : i;
}


imaxdiv_t imaxdiv(intmax_t iNumerator, intmax_t iDenominator) noexcept
{
	imaxdiv_t	sResult;

	sResult.quot = iNumerator / iDenominator;
	sResult.rem = iNumerator % iDenominator;
	return sResult;
}


//The value of c as a digit, or 36 if it isn't one in any base.
static int DigitValue(char c)
{
	if (isdigit(c))
	{
		return c - '0';
	}
	if (islower(c))
	{
		return c - 'a' + 10;
	}
	if (isupper(c))
	{
		return c - 'A' + 10;
	}
	return 36;
}


//Reads the sign and magnitude of a number for strtol and strtoul.  *pbOverflow is set if the magnitude doesn't
//fit in an unsigned long.  Without any digits *pszEnd is sz and false is returned.
//Parses an integer of at most ullMaximum (its sign is in *pbNegative).  *pbOverflow is set if it is bigger.
static bool ParseInteger(const char* sz, char** pszEnd, int iBase, unsigned long long ullMaximum, unsigned long long* pullValue, bool* pbNegative, bool* pbOverflow)
{
	const char*			szStart;
	unsigned long long	ullValue;
	unsigned long long	ullLimit;
	int					iLimitDigit;
	int					iDigit;
	bool				bDigits;

	szStart = sz;
	while (isspace(*sz))
	{
		sz++;
	}
	*pbNegative = false;
	if ((*sz == '-') || (*sz == '+'))
	{
		*pbNegative = *sz == '-';
		sz++;
	}

	//0x is only a prefix if a hex digit follows it; otherwise the 0 is the number.
	if (((iBase == 0) || (iBase == 16)) && (sz[0] == '0') && ((sz[1] == 'x') || (sz[1] == 'X')) && (DigitValue(sz[2]) < 16))
	{
		iBase = 16;
		sz += 2;
	}
	else if (iBase == 0)
	{
		iBase = (sz[0] == '0') ? 8 : 10;
	}

	ullLimit = ullMaximum / (unsigned)iBase;
	iLimitDigit = (int)(ullMaximum % (unsigned)iBase);
	ullValue = 0;
	bDigits = false;
	*pbOverflow = false;
	for (;;)
	{
		iDigit = DigitValue(*sz);
		if (iDigit >= iBase)
		{
			break;
		}
		if ((ullValue > ullLimit) || ((ullValue == ullLimit) && (iDigit > iLimitDigit)))
		{
			*pbOverflow = true;
		}
		else
		{
			ullValue = ullValue * (unsigned)iBase + (unsigned)iDigit;
		}
		bDigits = true;
		sz++;
	}

	if (pszEnd)
	{
		*pszEnd = (char*)(bDigits ? sz : szStart);
	}
	*pullValue = ullValue;
	return bDigits;
}


//Out of range values are LONG_MIN or LONG_MAX, and errno is ERANGE.
long strtol(const char* sz, char** pszEnd, int iBase) noexcept
{
	unsigned long long	ullValue;
	bool				bNegative;
	bool				bOverflow;

	if (!ParseInteger(sz, pszEnd, iBase, ULONG_MAX, &ullValue, &bNegative, &bOverflow))
	{
		return 0;
	}
	if (bNegative)
	{
		if (bOverflow || (ullValue > (unsigned long)LONG_MAX + 1))
		{
			errno = ERANGE;
			return LONG_MIN;
		}
		return (long)((unsigned long)0 - (unsigned long)ullValue);
	}
	if (bOverflow || (ullValue > (unsigned long)LONG_MAX))
	{
		errno = ERANGE;
		return LONG_MAX;
	}
	return (long)ullValue;
}


//Out of range values are ULONG_MAX, and errno is ERANGE.  A negative number is negated as an unsigned long.
unsigned long strtoul(const char* sz, char** pszEnd, int iBase) noexcept
{
	unsigned long long	ullValue;
	bool				bNegative;
	bool				bOverflow;

	if (!ParseInteger(sz, pszEnd, iBase, ULONG_MAX, &ullValue, &bNegative, &bOverflow))
	{
		return 0;
	}
	if (bOverflow)
	{
		errno = ERANGE;
		return ULONG_MAX;
	}
	return bNegative ? (unsigned long)0 - (unsigned long)ullValue : (unsigned long)ullValue;
}


//Out of range values are LLONG_MIN or LLONG_MAX, and errno is ERANGE.
long long strtoll(const char* sz, char** pszEnd, int iBase) noexcept
{
	unsigned long long	ullValue;
	bool				bNegative;
	bool				bOverflow;

	if (!ParseInteger(sz, pszEnd, iBase, ULLONG_MAX, &ullValue, &bNegative, &bOverflow))
	{
		return 0;
	}
	if (bNegative)
	{
		if (bOverflow || (ullValue > (unsigned long long)LLONG_MAX + 1))
		{
			errno = ERANGE;
			return LLONG_MIN;
		}
		return (long long)((unsigned long long)0 - ullValue);
	}
	if (bOverflow || (ullValue > (unsigned long long)LLONG_MAX))
	{
		errno = ERANGE;
		return LLONG_MAX;
	}
	return (long long)ullValue;
}


//Out of range values are ULLONG_MAX, and errno is ERANGE.  A negative number is negated as an unsigned long long.
unsigned long long strtoull(const char* sz, char** pszEnd, int iBase) noexcept
{
	unsigned long long	ullValue;
	bool				bNegative;
	bool				bOverflow;

	if (!ParseInteger(sz, pszEnd, iBase, ULLONG_MAX, &ullValue, &bNegative, &bOverflow))
	{
		return 0;
	}
	if (bOverflow)
	{
		errno = ERANGE;
		return ULLONG_MAX;
	}
	return bNegative ? (unsigned long long)0 - ullValue : ullValue;
}


//inttypes.h's: intmax_t and uintmax_t are long long and unsigned long long on both targets.
intmax_t strtoimax(const char* sz, char** pszEnd, int iBase) noexcept
{
	return strtoll(sz, pszEnd, iBase);
}


uintmax_t strtoumax(const char* sz, char** pszEnd, int iBase) noexcept
{
	return strtoull(sz, pszEnd, iBase);
}


static bool MatchIgnoreCase(const char* sz, const char* szWord)
{
	while (*szWord)
	{
		if (tolower((unsigned char)*sz) != *szWord)
		{
			return false;
		}
		sz++;
		szWord++;
	}
	return true;
}


//Decimal (with an exponent), inf, infinity and nan.  Up to 19 significant digits are kept and scaled by powers of
//ten, so the result is within an ulp or so but not always correctly rounded.  Out of range values are HUGE_VAL (or
//0) with errno ERANGE.
double strtod(const char* sz, char** pszEnd) noexcept
{
	const char*			szStart;
	const char*			szExponent;
	unsigned long long	ullDigits;
	int					iDigits;
	int					iExponent;
	int					iExponentValue;
	bool				bNegative;
	bool				bNegativeExponent;
	bool				bAny;
	double				dValue;
	double				dScale;
	double				dPower;
	int					iPower;

	szStart = sz;
	while (isspace((unsigned char)*sz))
	{
		sz++;
	}
	bNegative = false;
	if ((*sz == '-') || (*sz == '+'))
	{
		bNegative = *sz == '-';
		sz++;
	}

	if (MatchIgnoreCase(sz, "inf"))
	{
		sz += MatchIgnoreCase(sz, "infinity") ? 8 : 3;
		if (pszEnd)
		{
			*pszEnd = (char*)sz;
		}
		return bNegative ? -__builtin_huge_val() : __builtin_huge_val();
	}
	if (MatchIgnoreCase(sz, "nan"))
	{
		if (pszEnd)
		{
			*pszEnd = (char*)(sz + 3);
		}
		ullDigits = 0x7FF8000000000000ULL;
		memcpy(&dValue, &ullDigits, sizeof(double));
		return dValue;
	}

	ullDigits = 0;
	iDigits = 0;
	iExponent = 0;
	bAny = false;
	while ((*sz >= '0') && (*sz <= '9'))
	{
		if (iDigits < 19)
		{
			ullDigits = ullDigits * 10 + (unsigned)(*sz - '0');
			if (ullDigits != 0)
			{
				iDigits++;
			}
		}
		else
		{
			iExponent++;
		}
		bAny = true;
		sz++;
	}
	if (*sz == '.')
	{
		sz++;
		while ((*sz >= '0') && (*sz <= '9'))
		{
			if (iDigits < 19)
			{
				ullDigits = ullDigits * 10 + (unsigned)(*sz - '0');
				if (ullDigits != 0)
				{
					iDigits++;
				}
				iExponent--;
			}
			bAny = true;
			sz++;
		}
	}
	if (!bAny)
	{
		if (pszEnd)
		{
			*pszEnd = (char*)szStart;
		}
		return 0.0;
	}

	if ((*sz == 'e') || (*sz == 'E'))
	{
		szExponent = sz;
		sz++;
		bNegativeExponent = false;
		if ((*sz == '-') || (*sz == '+'))
		{
			bNegativeExponent = *sz == '-';
			sz++;
		}
		if ((*sz >= '0') && (*sz <= '9'))
		{
			iExponentValue = 0;
			while ((*sz >= '0') && (*sz <= '9'))
			{
				if (iExponentValue < 10000)
				{
					iExponentValue = iExponentValue * 10 + (*sz - '0');
				}
				sz++;
			}
			iExponent += bNegativeExponent ? -iExponentValue : iExponentValue;
		}
		else
		{
			sz = szExponent;
		}
	}
	if (pszEnd)
	{
		*pszEnd = (char*)sz;
	}

	dValue = (double)ullDigits;
	if (dValue != 0.0)
	{
		//10^|exponent| by squaring, then one multiply or divide.
		iPower = (iExponent < 0) ? -iExponent : iExponent;
		dScale = 1.0;
		dPower = 10.0;
		while (iPower > 0)
		{
			if (iPower & 1)
			{
				dScale *= dPower;
			}
			dPower *= dPower;
			iPower >>= 1;
		}
		if (iExponent < 0)
		{
			//Very small values are divided in two steps so the scale doesn't overflow first.
			if (iExponent < -300)
			{
				dValue /= 1e300;
				dScale /= 1e300;
			}
			dValue /= dScale;
		}
		else
		{
			dValue *= dScale;
		}
		if ((dValue == 0.0) || (dValue > 1.7976931348623157e308))
		{
			errno = ERANGE;
		}
	}
	return bNegative ? -dValue : dValue;
}


float strtof(const char* sz, char** pszEnd) noexcept
{
	return (float)strtod(sz, pszEnd);
}


long double strtold(const char* sz, char** pszEnd) noexcept
{
	return strtod(sz, pszEnd);
}


double atof(const char* sz) noexcept
{
	return strtod(sz, NULL);
}


int atoi(const char* sz) noexcept
{
	return (int)strtol(sz, NULL, 10);
}


long atol(const char* sz) noexcept
{
	return strtol(sz, NULL, 10);
}


long long atoll(const char* sz) noexcept
{
	return strtoll(sz, NULL, 10);
}


//A linear congruential generator, as the C standard's example (with 32 bits of state where int is 16 bits).
uint32_t	guiRandom = 1;


int rand(void) noexcept
{
	guiRandom = guiRandom * 1103515245UL + 12345;
	return (int)((guiRandom / 65536) % ((uint32_t)RAND_MAX + 1));
}


void srand(unsigned int uiSeed) noexcept
{
	guiRandom = uiSeed;
}


//An insertion sort.
void qsort(void* pvBase, size_t uiCount, size_t uiBytes, int (*fCompare)(const void*, const void*))
{
	char*	pcBase;
	char*	pcKey;
	char*	pcBefore;
	size_t	i;
	size_t	j;
	size_t	k;
	char	c;

	//The element before is a pointer of its own: k - uiBytes, unsigned, would be k + 65536 - uiBytes on the W65C816
	//(a 16 bit size_t and 32 bit pointers).
	pcBase = (char*)pvBase;
	for (i = 1; i < uiCount; i++)
	{
		for (j = i; j > 0; j--)
		{
			pcKey = pcBase + j * uiBytes;
			pcBefore = pcKey - uiBytes;
			if (fCompare(pcBefore, pcKey) <= 0)
			{
				break;
			}
			for (k = 0; k < uiBytes; k++)
			{
				c = pcKey[k];
				pcKey[k] = pcBefore[k];
				pcBefore[k] = c;
			}
		}
	}
}


//A binary search of uiCount elements sorted as fCompare orders them, for one fCompare(pvKey, element) says is equal:
//any such one, or NULL.
void* bsearch(const void* pvKey, const void* pvBase, size_t uiCount, size_t uiBytes, int (*fCompare)(const void*, const void*))
{
	const char*	pcElement;
	size_t		uiFirst;
	size_t		uiEnd;
	size_t		uiMiddle;
	int			iCompare;

	uiFirst = 0;
	uiEnd = uiCount;
	while (uiFirst < uiEnd)
	{
		uiMiddle = uiFirst + (uiEnd - uiFirst) / 2;
		pcElement = (const char*)pvBase + uiMiddle * uiBytes;
		iCompare = fCompare(pvKey, pcElement);
		if (iCompare == 0)
		{
			return (void*)pcElement;
		}
		if (iCompare < 0)
		{
			uiEnd = uiMiddle;
		}
		else
		{
			uiFirst = uiMiddle + 1;
		}
	}
	return NULL;
}


//Stops at once, unsuccessfully: neither the atexit functions nor the destructors of globals run.
void abort(void) noexcept
{
	_Exit(EXIT_FAILURE);
}


#if defined(__W65C816__) && !defined(__HCP65_COPROCESSOR__)
extern "C" void		__StdioFlush(void) noexcept;		//stdio.cpp's: what waits for the kernal's console.
extern "C" void		__KernalBreak(uint16_t uiGoOn) noexcept;	//stdlibW65C816.asm: the kernal's break call, COP 15.
#endif // __W65C816__ && !__HCP65_COPROCESSOR__


static bool	gbBreakGoesOn = false;		//__BreakGoesOnUnwatched's.


//Whether a failed check under the HCP65 kernal goes on when no debugger watches (TestLib's, so a run counts its
//failures and ends with its totals) or ends the program, as it does by default.  Under a debugger it always stops.
extern "C" void __BreakGoesOnUnwatched(bool bGoOn) noexcept
{
	gbBreakGoesOn = bGoOn;
}


//A failed check (BaseLib's BREAK()).  Under the HCP65 kernal what is waiting for its console is written, then the
//kernal's break call tells a debugger where and ends the program with exit code -1 (0xFFFF); the machine goes on.  If
//__BreakGoesOnUnwatched asked and no debugger watches, the kernal returns and so does this.  On a bare machine, and in
//a coprocessor program, it stops the processor, as it always did.
extern "C" void __Break(void) noexcept
{
#if defined(__W65C816__) && !defined(__HCP65_COPROCESSOR__)
	if (HEAP_INFO_MARKER == HEAP_MARKER)
	{
		__StdioFlush();
		__KernalBreak(gbBreakGoesOn ? 1 : 0);
		return;
	}
#endif // __W65C816__ && !__HCP65_COPROCESSOR__
	__builtin_trap();
}


//The start up's exit lists: what is done when the program ends, last pushed first.  An object made at start up or a
//static local is pushed when it has been made (the compiler's CCPP65IRFrontEnd::PushExitNode), and a function atexit
//registers when it is registered, so they interleave; thread_local objects have their own list, run first, each
//thread's own (the compiler's CCPPTarget::HasThreadBlocks).  [basic.start.term] 1, 3
struct SExitNode
{
	SExitNode*	psNext;
	void		(*pfFunction)(void);
};
extern "C" SExitNode*	_ExitList;
extern "C" thread_local SExitNode*	_ThreadExitList;


//The nodes of the functions atexit registered.
#define ATEXIT_MAX		32
static SExitNode	gasAtExit[ATEXIT_MAX];
static int			giAtExits;

//atexit's and at_quick_exit's lock in a program with threads (libc65lock.h).  The exit list itself is linked with
//interrupts held off (stdlibW65C816.asm's __PushExitNode), as the compiled code pushes a static local's whose guard the
//threads share (the compiler's CCPP65IRFrontEnd::PushExitNode), which no lock of Libc65's can see.
LIBC65_LOCK_DECLARE(gsAtExitLock)
#if LIBC65_LOCKS
extern "C" void	__PushExitNode(SExitNode* psNode) noexcept;
#endif // LIBC65_LOCKS


//Registers fFunction to be called by exit.  Returns -1 when ATEXIT_MAX are registered already.
int atexit(void (*fFunction)(void)) noexcept
{
	SExitNode*	psNode;

	{
		LIBC65_LOCK(gsAtExitLock);
		if (giAtExits == ATEXIT_MAX)
		{
			return -1;
		}
		psNode = &gasAtExit[giAtExits];
		giAtExits++;
	}
	psNode->pfFunction = fFunction;
#if LIBC65_LOCKS
	__PushExitNode(psNode);
#else
	psNode->psNext = _ExitList;
	_ExitList = psNode;
#endif // LIBC65_LOCKS
	return 0;
}


//Each node on the list, last pushed first, taken off before its function is called (which may push more).  An exception
//that leaves one is std::terminate.  [support.start.term] 8, 12
static void RunExitList(SExitNode** ppsList) noexcept
{
	SExitNode*	psNode;

	while (*ppsList)
	{
		psNode = *ppsList;
		*ppsList = psNode->psNext;
		psNode->pfFunction();
	}
}


//The thread_local objects' exit list, then the other: the destructors of what was made at start up and of static
//locals, and the atexit functions, last first.  The start up calls it (when stdlib.cpp is linked) after main returns,
//before the fini table.
extern "C" void __RunAtExit(void);
void __RunAtExit(void)
{
	RunExitList(&_ThreadExitList);
	RunExitList(&_ExitList);
}


//The linker's fini table: each global's R_Finalise, in link order.  _Exit is in the start up.
typedef void (*FFinalise)(void);
extern "C" char	_fini_start;
extern "C" char	_fini_end;


//Runs the exit lists (the atexit functions and the destructors of what was made at start up), then the fini table
//(the destructors of globals made in the data) backwards, as returning from main does, then stops.
void exit(int iStatus) noexcept
{
	FFinalise*	pfFinalise;

	__RunAtExit();
	pfFinalise = (FFinalise*)&_fini_end;
	while (pfFinalise != (FFinalise*)&_fini_start)
	{
		pfFinalise--;
		(*pfFinalise)();
	}
	_Exit(iStatus);
}


//The nodes of the functions at_quick_exit registered (at least 32, [support.start.term] 11), on a list of their own.
#define AT_QUICK_EXIT_MAX	32
static SExitNode	gasAtQuickExit[AT_QUICK_EXIT_MAX];
static int			giAtQuickExits;
static SExitNode*	gpsQuickExitList;


//Registers fFunction to be called by quick_exit.  Nonzero when AT_QUICK_EXIT_MAX are registered already.
int at_quick_exit(void (*fFunction)(void)) noexcept
{
	SExitNode*	psNode;

	LIBC65_LOCK(gsAtExitLock);
	if (giAtQuickExits == AT_QUICK_EXIT_MAX)
	{
		return -1;
	}
	psNode = &gasAtQuickExit[giAtQuickExits];
	giAtQuickExits++;
	psNode->pfFunction = fFunction;
	psNode->psNext = gpsQuickExitList;
	gpsQuickExitList = psNode;
	return 0;
}


//Calls the at_quick_exit functions, the last registered first, and stops: neither the atexit functions nor the
//destructors of globals and static locals run.  _Exit under the kernal still writes what waits for the console
//(UserStart.asm's UserExit).  [support.start.term] 12
void quick_exit(int iStatus) noexcept
{
	RunExitList(&gpsQuickExitList);
	_Exit(iStatus);
}


#if defined(__W65C816__) && !defined(__HCP65_COPROCESSOR__)
//The program's command line under the HCP65 kernal (HCP65User.h's SKernalCommandLine, which the kernal writes at
//KERNAL_COMMAND_LINE_ADDRESS in the program's bank $FF: its path, then its arguments), split into main's argc and
//argv by UserStart.asm before it calls main (DRGView/DRGViewPlan.txt G2).  argv[0] is the path; the words follow, split
//at spaces and tabs, double quotes keeping spaces in a word and taken off; argv[argc] is NULL.
#define MAIN_PATH_ADDRESS		((const char*)0x00FF0400)
#define MAIN_PATH_LENGTH		128
#define MAIN_ARGUMENTS_ADDRESS	((const char*)0x00FF0480)
#define MAIN_ARGUMENTS_LENGTH	128
#define MAIN_MOST_WORDS			(MAIN_ARGUMENTS_LENGTH / 2)

static char		gszMainPath[MAIN_PATH_LENGTH];
static char		gszMainWords[MAIN_ARGUMENTS_LENGTH];
extern "C"
{
char*			__MainArgv[MAIN_MOST_WORDS + 2];	//Defined here: in braces, as "extern "C" T x;" alone only declares it.
}


//Splits the command line into __MainArgv and returns how many words it has, the path included.
extern "C" int __MainArguments(void)
{
	const char*	szFrom;
	char*		szTo;
	char*		szEnd;
	int			iArgc;
	bool		bQuoted;

	strncpy(gszMainPath, MAIN_PATH_ADDRESS, MAIN_PATH_LENGTH - 1);
	gszMainPath[MAIN_PATH_LENGTH - 1] = '\0';
	__MainArgv[0] = gszMainPath;
	iArgc = 1;

	szFrom = MAIN_ARGUMENTS_ADDRESS;
	szTo = gszMainWords;
	szEnd = &gszMainWords[MAIN_ARGUMENTS_LENGTH - 1];
	for (;;)
	{
		while ((*szFrom == ' ') || (*szFrom == '\t'))
		{
			szFrom++;
		}
		if ((*szFrom == '\0') || (szTo >= szEnd) || (iArgc > MAIN_MOST_WORDS))
		{
			break;
		}

		//A word, to a space or a tab outside quotes.
		__MainArgv[iArgc] = szTo;
		iArgc++;
		bQuoted = false;
		while ((*szFrom != '\0') && (szTo < szEnd) && (bQuoted || ((*szFrom != ' ') && (*szFrom != '\t'))))
		{
			if (*szFrom == '"')
			{
				bQuoted = !bQuoted;
			}
			else
			{
				*szTo = *szFrom;
				szTo++;
			}
			szFrom++;
		}
		*szTo = '\0';
		szTo++;
	}
	__MainArgv[iArgc] = NULL;
	return iArgc;
}
#endif // __W65C816__ && !__HCP65_COPROCESSOR__
