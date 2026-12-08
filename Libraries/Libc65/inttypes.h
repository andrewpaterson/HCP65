//inttypes.h: the fixed width integers (stdint.h), the printf and scanf format macros for them, and intmax_t's
//functions (C99 7.8, which C++11 takes).  No wide character functions are here, so wcstoimax and wcstoumax aren't.
#ifndef __LIBC65_INTTYPES_H__
#define __LIBC65_INTTYPES_H__
#include "stdint.h"


//The length modifier each width's types take, as stdint.h makes them on each target: on the W65C816 int16_t is int
//and int32_t long; on the 65C64 int16_t is short and int32_t int.  int8_t is signed char and int64_t long long on
//both.  printf is given its arguments promoted, so a type narrower than int takes none; scanf is given a pointer, so
//its modifier says the type exactly.  The fast 8 and 16 bit types are int on both.
#define __LIBC65_PRI8		""
#define __LIBC65_SCN8		"hh"
#define __LIBC65_PRI16		""
#ifdef __W65C816__
#define __LIBC65_SCN16		""
#define __LIBC65_PRI32		"l"
#else
#define __LIBC65_SCN16		"h"
#define __LIBC65_PRI32		""
#endif // __W65C816__
#define __LIBC65_SCN32		__LIBC65_PRI32
#define __LIBC65_PRI64		"ll"
#define __LIBC65_SCN64		"ll"
#define __LIBC65_PRIFAST	""
#define __LIBC65_SCNFAST	""


#define PRId8			__LIBC65_PRI8 "d"
#define PRIi8			__LIBC65_PRI8 "i"
#define PRIo8			__LIBC65_PRI8 "o"
#define PRIu8			__LIBC65_PRI8 "u"
#define PRIx8			__LIBC65_PRI8 "x"
#define PRIX8			__LIBC65_PRI8 "X"
#define PRId16			__LIBC65_PRI16 "d"
#define PRIi16			__LIBC65_PRI16 "i"
#define PRIo16			__LIBC65_PRI16 "o"
#define PRIu16			__LIBC65_PRI16 "u"
#define PRIx16			__LIBC65_PRI16 "x"
#define PRIX16			__LIBC65_PRI16 "X"
#define PRId32			__LIBC65_PRI32 "d"
#define PRIi32			__LIBC65_PRI32 "i"
#define PRIo32			__LIBC65_PRI32 "o"
#define PRIu32			__LIBC65_PRI32 "u"
#define PRIx32			__LIBC65_PRI32 "x"
#define PRIX32			__LIBC65_PRI32 "X"
#define PRId64			__LIBC65_PRI64 "d"
#define PRIi64			__LIBC65_PRI64 "i"
#define PRIo64			__LIBC65_PRI64 "o"
#define PRIu64			__LIBC65_PRI64 "u"
#define PRIx64			__LIBC65_PRI64 "x"
#define PRIX64			__LIBC65_PRI64 "X"

#define PRIdLEAST8		PRId8
#define PRIiLEAST8		PRIi8
#define PRIoLEAST8		PRIo8
#define PRIuLEAST8		PRIu8
#define PRIxLEAST8		PRIx8
#define PRIXLEAST8		PRIX8
#define PRIdLEAST16		PRId16
#define PRIiLEAST16		PRIi16
#define PRIoLEAST16		PRIo16
#define PRIuLEAST16		PRIu16
#define PRIxLEAST16		PRIx16
#define PRIXLEAST16		PRIX16
#define PRIdLEAST32		PRId32
#define PRIiLEAST32		PRIi32
#define PRIoLEAST32		PRIo32
#define PRIuLEAST32		PRIu32
#define PRIxLEAST32		PRIx32
#define PRIXLEAST32		PRIX32
#define PRIdLEAST64		PRId64
#define PRIiLEAST64		PRIi64
#define PRIoLEAST64		PRIo64
#define PRIuLEAST64		PRIu64
#define PRIxLEAST64		PRIx64
#define PRIXLEAST64		PRIX64

#define PRIdFAST8		__LIBC65_PRIFAST "d"
#define PRIiFAST8		__LIBC65_PRIFAST "i"
#define PRIoFAST8		__LIBC65_PRIFAST "o"
#define PRIuFAST8		__LIBC65_PRIFAST "u"
#define PRIxFAST8		__LIBC65_PRIFAST "x"
#define PRIXFAST8		__LIBC65_PRIFAST "X"
#define PRIdFAST16		__LIBC65_PRIFAST "d"
#define PRIiFAST16		__LIBC65_PRIFAST "i"
#define PRIoFAST16		__LIBC65_PRIFAST "o"
#define PRIuFAST16		__LIBC65_PRIFAST "u"
#define PRIxFAST16		__LIBC65_PRIFAST "x"
#define PRIXFAST16		__LIBC65_PRIFAST "X"
#define PRIdFAST32		PRId32
#define PRIiFAST32		PRIi32
#define PRIoFAST32		PRIo32
#define PRIuFAST32		PRIu32
#define PRIxFAST32		PRIx32
#define PRIXFAST32		PRIX32
#define PRIdFAST64		PRId64
#define PRIiFAST64		PRIi64
#define PRIoFAST64		PRIo64
#define PRIuFAST64		PRIu64
#define PRIxFAST64		PRIx64
#define PRIXFAST64		PRIX64

#define PRIdMAX			PRId64
#define PRIiMAX			PRIi64
#define PRIoMAX			PRIo64
#define PRIuMAX			PRIu64
#define PRIxMAX			PRIx64
#define PRIXMAX			PRIX64
#define PRIdPTR			PRId32
#define PRIiPTR			PRIi32
#define PRIoPTR			PRIo32
#define PRIuPTR			PRIu32
#define PRIxPTR			PRIx32
#define PRIXPTR			PRIX32


//scanf's: Libc65 has no scanf yet, but the macros are the header's.
#define SCNd8			__LIBC65_SCN8 "d"
#define SCNi8			__LIBC65_SCN8 "i"
#define SCNo8			__LIBC65_SCN8 "o"
#define SCNu8			__LIBC65_SCN8 "u"
#define SCNx8			__LIBC65_SCN8 "x"
#define SCNd16			__LIBC65_SCN16 "d"
#define SCNi16			__LIBC65_SCN16 "i"
#define SCNo16			__LIBC65_SCN16 "o"
#define SCNu16			__LIBC65_SCN16 "u"
#define SCNx16			__LIBC65_SCN16 "x"
#define SCNd32			__LIBC65_SCN32 "d"
#define SCNi32			__LIBC65_SCN32 "i"
#define SCNo32			__LIBC65_SCN32 "o"
#define SCNu32			__LIBC65_SCN32 "u"
#define SCNx32			__LIBC65_SCN32 "x"
#define SCNd64			__LIBC65_SCN64 "d"
#define SCNi64			__LIBC65_SCN64 "i"
#define SCNo64			__LIBC65_SCN64 "o"
#define SCNu64			__LIBC65_SCN64 "u"
#define SCNx64			__LIBC65_SCN64 "x"

#define SCNdLEAST8		SCNd8
#define SCNiLEAST8		SCNi8
#define SCNoLEAST8		SCNo8
#define SCNuLEAST8		SCNu8
#define SCNxLEAST8		SCNx8
#define SCNdLEAST16		SCNd16
#define SCNiLEAST16		SCNi16
#define SCNoLEAST16		SCNo16
#define SCNuLEAST16		SCNu16
#define SCNxLEAST16		SCNx16
#define SCNdLEAST32		SCNd32
#define SCNiLEAST32		SCNi32
#define SCNoLEAST32		SCNo32
#define SCNuLEAST32		SCNu32
#define SCNxLEAST32		SCNx32
#define SCNdLEAST64		SCNd64
#define SCNiLEAST64		SCNi64
#define SCNoLEAST64		SCNo64
#define SCNuLEAST64		SCNu64
#define SCNxLEAST64		SCNx64

#define SCNdFAST8		__LIBC65_SCNFAST "d"
#define SCNiFAST8		__LIBC65_SCNFAST "i"
#define SCNoFAST8		__LIBC65_SCNFAST "o"
#define SCNuFAST8		__LIBC65_SCNFAST "u"
#define SCNxFAST8		__LIBC65_SCNFAST "x"
#define SCNdFAST16		__LIBC65_SCNFAST "d"
#define SCNiFAST16		__LIBC65_SCNFAST "i"
#define SCNoFAST16		__LIBC65_SCNFAST "o"
#define SCNuFAST16		__LIBC65_SCNFAST "u"
#define SCNxFAST16		__LIBC65_SCNFAST "x"
#define SCNdFAST32		SCNd32
#define SCNiFAST32		SCNi32
#define SCNoFAST32		SCNo32
#define SCNuFAST32		SCNu32
#define SCNxFAST32		SCNx32
#define SCNdFAST64		SCNd64
#define SCNiFAST64		SCNi64
#define SCNoFAST64		SCNo64
#define SCNuFAST64		SCNu64
#define SCNxFAST64		SCNx64

#define SCNdMAX			SCNd64
#define SCNiMAX			SCNi64
#define SCNoMAX			SCNo64
#define SCNuMAX			SCNu64
#define SCNxMAX			SCNx64
#define SCNdPTR			SCNd32
#define SCNiPTR			SCNi32
#define SCNoPTR			SCNo32
#define SCNuPTR			SCNu32
#define SCNxPTR			SCNx32


//imaxdiv's quotient and remainder.
typedef struct { intmax_t quot; intmax_t rem; }	imaxdiv_t;


extern "C"
{
intmax_t	imaxabs(intmax_t i) noexcept;
imaxdiv_t	imaxdiv(intmax_t iNumerator, intmax_t iDenominator) noexcept;
intmax_t	strtoimax(const char* sz, char** pszEnd, int iBase) noexcept;
uintmax_t	strtoumax(const char* sz, char** pszEnd, int iBase) noexcept;
}


#endif // __LIBC65_INTTYPES_H__
