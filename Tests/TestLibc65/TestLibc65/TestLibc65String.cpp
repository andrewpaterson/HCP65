#include "BaseLib/TextFile.h"
#include "TestLib/Assert.h"
#include "TestLibc65Context.h"
#include "TestLibc65StringCases.h"


//////////////////////////////////////////////////////////////////////////
//
// string.h against the C standard.  Comparisons are checked by sign and found pointers as offsets (-1 for
// NULL).
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65StringFunctions(void)
{
	static const char*	aszUnits[] = { "string.cpp", "string65C64.asm", NULL };
	static const int32	aiExpected[] =
	{
		0, 1, 11,								//strlen
		0, -1, 1, -1, 1, 0, 1,					//strcmp, the last as unsigned char
		0, -1, 0, -1, 0,						//strncmp
		4, -1, 11, 7, -1, 11,					//strchr, strrchr
		6, 4, 0, -1, 1,							//strstr
		-1, 0, 1, 5, -1, 1,						//memcmp, memchr
		1, 1, 1, 1, 1, 1, 1,					//the functions return their destination
	};
	STestLibc65Run		sRun;
	size				i;

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <string.h>\n"
		"int Sign(int i)\n"
		"{\n"
		"	return (i > 0) - (i < 0);\n"
		"}\n"
		"int Offset(const void* pv, const char* szBase)\n"
		"{\n"
		"	return pv ? (int)((const char*)pv - szBase) : -1;\n"
		"}\n"
		"int main()\n"
		"{\n"
		"	long*		p;\n"
		"	char*		pc;\n"
		"	const char*	sz;\n"
		"	char		ac[16];\n"
		"	p = (long*)0x100000;\n"
		"	pc = (char*)0x108000;\n"
		"	*p++ = strlen(\"\");\n"
		"	*p++ = strlen(\"a\");\n"
		"	*p++ = strlen(\"hello world\");\n"
		"	*p++ = Sign(strcmp(\"abc\", \"abc\"));\n"
		"	*p++ = Sign(strcmp(\"abc\", \"abd\"));\n"
		"	*p++ = Sign(strcmp(\"abd\", \"abc\"));\n"
		"	*p++ = Sign(strcmp(\"ab\", \"abc\"));\n"
		"	*p++ = Sign(strcmp(\"abc\", \"ab\"));\n"
		"	*p++ = Sign(strcmp(\"\", \"\"));\n"
		"	*p++ = Sign(strcmp(\"\\x80\", \"a\"));\n"
		"	*p++ = Sign(strncmp(\"abcdef\", \"abcxyz\", 3));\n"
		"	*p++ = Sign(strncmp(\"abcdef\", \"abcxyz\", 4));\n"
		"	*p++ = Sign(strncmp(\"abc\", \"abd\", 0));\n"
		"	*p++ = Sign(strncmp(\"ab\", \"abc\", 5));\n"
		"	*p++ = Sign(strncmp(\"abc\", \"abc\", 10));\n"
		"	sz = \"hello world\";\n"
		"	*p++ = Offset(strchr(sz, 'o'), sz);\n"
		"	*p++ = Offset(strchr(sz, 'z'), sz);\n"
		"	*p++ = Offset(strchr(sz, '\\0'), sz);\n"
		"	*p++ = Offset(strrchr(sz, 'o'), sz);\n"
		"	*p++ = Offset(strrchr(sz, 'z'), sz);\n"
		"	*p++ = Offset(strrchr(sz, '\\0'), sz);\n"
		"	*p++ = Offset(strstr(sz, \"world\"), sz);\n"
		"	*p++ = Offset(strstr(sz, \"o w\"), sz);\n"
		"	*p++ = Offset(strstr(sz, \"\"), sz);\n"
		"	*p++ = Offset(strstr(sz, \"worlds\"), sz);\n"
		"	sz = \"aab\";\n"
		"	*p++ = Offset(strstr(sz, \"ab\"), sz);\n"
		"	*p++ = Sign(memcmp(\"abc\", \"abd\", 3));\n"
		"	*p++ = Sign(memcmp(\"abc\", \"abd\", 2));\n"
		"	*p++ = Sign(memcmp(\"\\x80\", \"\\x01\", 1));\n"
		"	sz = \"0123456789\";\n"
		"	*p++ = Offset(memchr(sz, '5', 10), sz);\n"
		"	*p++ = Offset(memchr(sz, '5', 5), sz);\n"
		"	sz = \"a\\200b\";\n"
		"	*p++ = Offset(memchr(sz, 0x180, 3), sz);\n"
		"	*p++ = strcpy(ac, \"x\") == ac;\n"
		"	*p++ = strcat(ac, \"y\") == ac;\n"
		"	*p++ = memset(ac, 0, 1) == ac;\n"
		"	*p++ = memcpy(ac, \"a\", 1) == ac;\n"
		"	*p++ = memmove(ac, \"a\", 1) == ac;\n"
		"	*p++ = strncpy(ac, \"a\", 2) == ac;\n"
		"	*p++ = strncat(ac, \"a\", 1) == ac;\n"
		"	strcpy(pc, \"abc\");\n"
		"	strcat(pc, \"def\");\n"
		"	memset(pc + 16, 'Z', 8);\n"
		"	strncpy(pc + 16, \"xy\", 5);\n"
		"	memset(pc + 32, 'Z', 8);\n"
		"	strncpy(pc + 32, \"abcdef\", 3);\n"
		"	memset(pc + 48, 'Z', 8);\n"
		"	strcpy(pc + 48, \"ab\");\n"
		"	strncat(pc + 48, \"cdef\", 2);\n"
		"	memcpy(pc + 64, \"0123456789\", 10);\n"
		"	memmove(pc + 66, pc + 64, 6);\n"
		"	memcpy(pc + 80, \"0123456789\", 10);\n"
		"	memmove(pc + 80, pc + 82, 6);\n"
		"	memset(pc + 96, 0x141, 4);\n"
		"	memcpy(pc + 112, \"0123456789ABCDEF\", 16);\n"
		"	memmove(pc + 116, pc + 112, 10);\n"
		"	return 0;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 2000000));
	AssertInt(0, TestLibc65Return(&sRun));

	for (i = 0; i < sizeof(aiExpected) / sizeof(int32); i++)
	{
		AssertInt(aiExpected[i], TestLibc65Result(&sRun, i));
	}

	AssertMemory("abcdef\0", TestLibc65Bytes(&sRun, 0), 7);
	AssertMemory("xy\0\0\0ZZZ", TestLibc65Bytes(&sRun, 16), 8);
	AssertMemory("abcZZZZZ", TestLibc65Bytes(&sRun, 32), 8);
	AssertMemory("abcd\0ZZZ", TestLibc65Bytes(&sRun, 48), 8);
	AssertMemory("0101234589", TestLibc65Bytes(&sRun, 64), 10);
	AssertMemory("2345676789", TestLibc65Bytes(&sRun, 80), 10);
	AssertMemory("AAAA\0", TestLibc65Bytes(&sRun, 96), 5);
	AssertMemory("01230123456789EF", TestLibc65Bytes(&sRun, 112), 16);

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// TestLibc65StringCases.h's random cases (any length, alignment and overlap, empty strings, bytes above $7F,
// searches for the zero) give the same results with Libc65's string65C64.asm on the 65C64 as with the host's C library.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65StringRandomCases(void)
{
	static const char*	aszUnits[] = { "string.cpp", "string65C64.asm", NULL };
	STestLibc65Run		sRun;
	CTextFile			cFile;
	CChars				szSource;
	unsigned char		aucA[STRING_CASES_BUFFER];
	unsigned char		aucB[STRING_CASES_BUFFER];
	int32_t				aiResults[STRING_CASES_COUNT * 32];
	int					iCount;
	int					i;

	cFile.Init();
	AssertTrue(cFile.Read("TestLibc65StringCases.h"));
	cFile.PassifyNewlines();
	szSource.Init(cFile.Text());
	cFile.Kill();
	szSource.Append(
		"int main()\n"
		"{\n"
		"	int32_t*	p;\n"
		"	p = (int32_t*)0x100000;\n"
		"	p[0] = RunStringCases(p + 1, (unsigned char*)0x110000, (unsigned char*)0x111000);\n"
		"	return 0;\n"
		"}\n");
	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "", szSource.Text()));
	szSource.Kill();
	AssertTrue(TestLibc65Run(&sRun, 100000000));

	iCount = RunStringCases(aiResults, aucA, aucB);
	AssertInt(iCount, TestLibc65Result(&sRun, 0));
	for (i = 0; i < iCount; i++)
	{
		AssertInt(aiResults[i], TestLibc65Result(&sRun, 1 + i));
	}

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// memcpy, memmove and memset across 64KB boundaries (the W65C816's banks: stringW65C816.asm's block moves stop at the
// end of a bank and go on in the next), the source and destination crossing at different places: a copy up, an
// overlapping copy down and a fill.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65StringBanks(void)
{
	static const char*	aszUnits[] = { "string.cpp", "string65C64.asm", NULL };
	STestLibc65Run		sRun;
	unsigned char		aucSource[512];
	unsigned char		aucMoved[512];
	unsigned char		aucFill[100];
	int					i;

	//The program's pc is 0x108000 (TestLibc65Bytes' offset 0); the banks start at 0x110000, 0x120000 and 0x130000.  i
	//is a long: an int is 16 bits on the W65C816, and 0x7F00 + i would be negative past 255.
	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <string.h>\n"
		"int main()\n"
		"{\n"
		"	unsigned char*	pc;\n"
		"	long			i;\n"
		"	pc = (unsigned char*)0x108000;\n"
		"	for (i = 0; i < 512; i++)\n"
		"	{\n"
		"		pc[0x7F00 + i] = (unsigned char)(i * 7 + 1);\n"
		"		pc[0x8F00 + i] = (unsigned char)(i * 7 + 1);\n"
		"	}\n"
		"	memcpy(pc + 0x17F40, pc + 0x7F00, 512);\n"
		"	memmove(pc + 0x8F00 + 37, pc + 0x8F00, 400);\n"
		"	memset(pc + 0x27FF0, 0x5A, 100);\n"
		"	return 0;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 2000000));
	AssertInt(0, TestLibc65Return(&sRun));

	for (i = 0; i < 512; i++)
	{
		aucSource[i] = (unsigned char)(i * 7 + 1);
		aucMoved[i] = (unsigned char)(i * 7 + 1);
	}
	memmove(aucMoved + 37, aucMoved, 400);
	memset(aucFill, 0x5A, 100);
	AssertMemory(aucSource, TestLibc65Bytes(&sRun, 0x17F40), 512);
	AssertMemory(aucMoved, TestLibc65Bytes(&sRun, 0x8F00), 512);
	AssertMemory(aucFill, TestLibc65Bytes(&sRun, 0x27FF0), 100);
	AssertTrue(TestLibc65Bytes(&sRun, 0x27FEF)[0] == 0);
	AssertTrue(TestLibc65Bytes(&sRun, 0x27FF0 + 100)[0] == 0);

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// memset of every length from 0 to 80 at four alignments (stringW65C816.asm
// stores 16 bytes at a time, then words, then a byte), the bytes round each
// fill unchanged.  Returns the bytes wrong.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65StringFills(void)
{
	static const char*	aszUnits[] = { "string.cpp", "string65C64.asm", NULL };
	STestLibc65Run		sRun;

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <string.h>\n"
		"int main()\n"
		"{\n"
		"	unsigned char	ac[100];\n"
		"	int				iLength;\n"
		"	int				iOffset;\n"
		"	int				i;\n"
		"	int				iWrong;\n"
		"	unsigned char	uc;\n"
		"	iWrong = 0;\n"
		"	for (iLength = 0; iLength <= 80; iLength++)\n"
		"	{\n"
		"		for (iOffset = 0; iOffset < 4; iOffset++)\n"
		"		{\n"
		"			for (i = 0; i < 100; i++)\n"
		"			{\n"
		"				ac[i] = 1;\n"
		"			}\n"
		"			memset(ac + 8 + iOffset, iLength + 0x100 + 3, iLength);\n"
		"			for (i = 0; i < 100; i++)\n"
		"			{\n"
		"				uc = ((i >= 8 + iOffset) && (i < 8 + iOffset + iLength)) ? (unsigned char)(iLength + 3) : 1;\n"
		"				if (ac[i] != uc)\n"
		"				{\n"
		"					iWrong++;\n"
		"				}\n"
		"			}\n"
		"		}\n"
		"	}\n"
		"	return iWrong;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 20000000));
	AssertInt(0, TestLibc65Return(&sRun));
	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// The W65C816's 16 bit count (size_t) memcpy, memmove, memset, memcmp, strlen and
// BaseLib's MemSwp (stringW65C816_16.asm, for C and BaseLib's natural arrays)
// across 64KB boundaries: a copy up, overlapping moves down and up, a fill
// across a bank and one within it, a fill of 0 bytes, compares that are
// equal or differ in a word's first or second byte, and a swap.  The program
// returns the compares and swapped bytes wrong.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65String16(void)
{
	static const char*	aszUnits[] = { "string.cpp", "string65C64.asm", NULL };
	STestLibc65Run		sRun;
	unsigned char		aucSource[512];
	unsigned char		aucDown[512];
	unsigned char		aucUp[512];
	unsigned char		aucFill[100];
	int					i;

	if (gpcTestLibc65Target != TestTargetW65C816())
	{
		return;
	}

	//The program's pc is 0x108000 (TestLibc65Bytes' offset 0); the banks start at offsets 0x8000, 0x18000 and on.
	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <string.h>\n"
		"void MemSwp(const void* pv1, const void* pv2, unsigned int uiLength);\n"
		"int main()\n"
		"{\n"
		"	unsigned char*	pc;\n"
		"	long			i;\n"
		"	int				iWrong;\n"
		"	pc = (unsigned char*)0x108000;\n"
		"	for (i = 0; i < 512; i++)\n"
		"	{\n"
		"		pc[0x7F00 + i] = (unsigned char)(i * 7 + 1);\n"
		"		pc[0x27F00 + i] = (unsigned char)(i * 7 + 1);\n"
		"		pc[0x37F00 + i] = (unsigned char)(i * 7 + 1);\n"
		"		pc[0x57F00 + i] = (unsigned char)(i * 3);\n"
		"		pc[0x67F00 + i] = (unsigned char)(i * 11 + 5);\n"
		"	}\n"
		"	memcpy(pc + 0x17F40, pc + 0x7F00, 512);\n"
		"	memmove(pc + 0x27F00 + 37, pc + 0x27F00, 400);\n"
		"	memmove(pc + 0x37F00, pc + 0x37F00 + 37, 400);\n"
		"	memset(pc + 0x47FF0, 0x5A, 100);\n"
		"	memset(pc + 0x50010, 0xA5, 77);\n"
		"	memset(pc + 0x50100, 0x11, 0);\n"
		"	iWrong = 0;\n"
		"	iWrong += memcmp(pc + 0x7F00, pc + 0x17F40, 512) != 0;\n"
		"	iWrong += memcmp(pc, pc + 1, 0) != 0;\n"
		"	pc[0x17F40 + 300] ^= 0x80;\n"
		"	iWrong += memcmp(pc + 0x7F00, pc + 0x17F40, 512) >= 0;\n"
		"	iWrong += memcmp(pc + 0x7F00, pc + 0x17F40, 300) != 0;\n"
		"	iWrong += memcmp(pc + 0x7F00, pc + 0x17F40, 301) >= 0;\n"
		"	pc[0x17F40 + 101] ^= 0x80;\n"
		"	iWrong += memcmp(pc + 0x7F00, pc + 0x17F40, 512) <= 0;\n"
		"	iWrong += memcmp(pc + 0x7F00, pc + 0x17F40, 101) != 0;\n"
		"	pc[0x17F40 + 101] ^= 0x80;\n"
		"	pc[0x17F40 + 300] ^= 0x80;\n"
		"	iWrong += strlen(\"hello\") != 5;\n"
		"	iWrong += strlen(\"\") != 0;\n"
		"	memset(pc + 0x70000, 'a', 65534);\n"
		"	pc[0x70000 + 65534] = 0;\n"
		"	iWrong += strlen((char*)pc + 0x70000) != 65534;\n"
		"	memset32(pc + 0x70000, 'a', 70000);\n"
		"	pc[0x70000 + 70000] = 0;\n"
		"	iWrong += strlen((char*)pc + 0x70000) != 65535;\n"
		"	MemSwp(pc + 0x57F00, pc + 0x67F00, 0);\n"
		"	MemSwp(pc + 0x57F00, pc + 0x67F00, 301);\n"
		"	for (i = 0; i < 512; i++)\n"
		"	{\n"
		"		iWrong += pc[0x57F00 + i] != ((i < 301) ? (unsigned char)(i * 11 + 5) : (unsigned char)(i * 3));\n"
		"		iWrong += pc[0x67F00 + i] != ((i < 301) ? (unsigned char)(i * 3) : (unsigned char)(i * 11 + 5));\n"
		"	}\n"
		"	return iWrong;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 4000000));
	AssertInt(0, TestLibc65Return(&sRun));

	for (i = 0; i < 512; i++)
	{
		aucSource[i] = (unsigned char)(i * 7 + 1);
		aucDown[i] = (unsigned char)(i * 7 + 1);
		aucUp[i] = (unsigned char)(i * 7 + 1);
	}
	memmove(aucDown + 37, aucDown, 400);
	memmove(aucUp, aucUp + 37, 400);
	memset(aucFill, 0x5A, 100);
	AssertMemory(aucSource, TestLibc65Bytes(&sRun, 0x17F40), 512);
	AssertMemory(aucDown, TestLibc65Bytes(&sRun, 0x27F00), 512);
	AssertMemory(aucUp, TestLibc65Bytes(&sRun, 0x37F00), 512);
	AssertMemory(aucFill, TestLibc65Bytes(&sRun, 0x47FF0), 100);
	AssertTrue(TestLibc65Bytes(&sRun, 0x47FEF)[0] == 0);
	AssertTrue(TestLibc65Bytes(&sRun, 0x47FF0 + 100)[0] == 0);
	memset(aucFill, 0xA5, 77);
	AssertMemory(aucFill, TestLibc65Bytes(&sRun, 0x50010), 77);
	AssertTrue(TestLibc65Bytes(&sRun, 0x5000F)[0] == 0);
	AssertTrue(TestLibc65Bytes(&sRun, 0x50010 + 77)[0] == 0);
	AssertTrue(TestLibc65Bytes(&sRun, 0x50100)[0] == 0);

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// strstr in a string of more than 64KB on the W65C816, where a size_t and
// strlen are 16 bits: it searches all of the string (with the 32 bit
// strlen32, memchr32 and memcmp32), so what is past 65535 characters is
// found, across a bank's end too, the first of two is the one found, and
// what isn't there is NULL.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65StringStrstrLong(void)
{
	static const char*	aszUnits[] = { "stdlib.cpp", "string.cpp", "string65C64.asm", "ctype.cpp", NULL };
	STestLibc65Run		sRun;
	size				i;

	if (gpcTestLibc65Target != TestTargetW65C816())
	{
		return;
	}
	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <stdlib.h>\n"
		"#include <string.h>\n"
		"int main()\n"
		"{\n"
		"	long*	p;\n"
		"	char*	a;\n"
		"	long	i;\n"
		"	p = (long*)0x100000;\n"
		"	a = (char*)malloc32(100000);\n"
		"	for (i = 0; i < 99999; i++) { a[i] = 'a'; }\n"
		"	a[99999] = 0;\n"
		"	memcpy(a + 65534, \"QRST\", 4);\n"
		"	memcpy(a + 80000, \"XYZ\", 3);\n"
		"	memcpy(a + 90000, \"XYZ\", 3);\n"
		"	*p++ = strstr(a, \"XYZ\") == a + 80000;\n"
		"	*p++ = strstr(a, \"QRST\") == a + 65534;\n"
		"	*p++ = strstr(a, \"QRSU\") == NULL;\n"
		"	*p++ = strstr(a + 80001, \"XYZ\") == a + 90000;\n"
		"	*p++ = strstr(a, \"aXYZa\") == a + 79999;\n"
		"	*p++ = strstr(a, \"\") == a;\n"
		"	*p++ = strstr(\"hello world\", \"wor\") != NULL;\n"
		"	*p++ = strstr(\"hello\", \"hello world\") == NULL;\n"
		"	return 0;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 200000000));

	for (i = 0; i < 8; i++)
	{
		AssertInt(1, TestLibc65Result(&sRun, i));
	}

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// On the W65C816 the 32 suffixed functions (Size16Plan.txt) work on more
// than a bank: malloc32's blocks of 100000 bytes (two whole banks each),
// copied, moved over themselves, set, compared, searched and measured past
// 64KB.  calloc32 clears, and realloc32 keeps what was there (into four
// banks, once the others are freed: the heap has seven whole banks here).
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65String32(void)
{
	static const char*	aszUnits[] = { "stdlib.cpp", "string.cpp", "string65C64.asm", "ctype.cpp", NULL };
	STestLibc65Run		sRun;
	size				i;

	if (gpcTestLibc65Target != TestTargetW65C816())
	{
		return;
	}
	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <stdlib.h>\n"
		"#include <string.h>\n"
		"int main()\n"
		"{\n"
		"	long*			p;\n"
		"	unsigned char*	a;\n"
		"	unsigned char*	b;\n"
		"	unsigned char*	c;\n"
		"	long			i;\n"
		"	int				iBad;\n"
		"	p = (long*)0x100000;\n"
		"	a = (unsigned char*)malloc32(100000);\n"
		"	b = (unsigned char*)malloc32(100000);\n"
		"	*p++ = (a != NULL) && (b != NULL);\n"
		"	for (i = 0; i < 100000; i++) { a[i] = (unsigned char)(i * 7 + (i >> 16)); }\n"
		"	*p++ = memcpy32(b, a, 100000) == b;\n"
		"	*p++ = (memcmp32(a, b, 100000) == 0) && (b[99999] == a[99999]) && (b[70000] == a[70000]);\n"
		"	b[90000]++;\n"
		"	*p++ = memcmp32(a, b, 100000) != 0;\n"
		"	memmove32(a + 1, a, 99999);\n"
		"	*p++ = (a[1] == (unsigned char)0) && (a[80001] == (unsigned char)(80000 * 7 + 1));\n"
		"	*p++ = memset32(a, 0x41, 99999) == a;\n"
		"	a[99999] = 0;\n"
		"	*p++ = strlen32((char*)a);\n"
		"	a[85000] = 0x42;\n"
		"	*p++ = (long)((unsigned char*)memchr32(a, 0x42, 100000) - a);\n"
		"	c = (unsigned char*)calloc32(1000, 100);\n"
		"	iBad = 0;\n"
		"	for (i = 0; i < 100000; i++) { if (c[i] != 0) { iBad++; } }\n"
		"	*p++ = iBad;\n"
		"	c[99999] = 9;\n"
		"	free(a);\n"
		"	free(b);\n"
		"	c = (unsigned char*)realloc32(c, 200000);\n"
		"	*p++ = (c != NULL) && (c[99999] == 9);\n"
		"	free(c);\n"
		"	return 0;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 200000000));

	for (i = 0; i < 6; i++)
	{
		AssertInt(1, TestLibc65Result(&sRun, i));
	}
	AssertInt(99999, TestLibc65Result(&sRun, 6));
	AssertInt(85000, TestLibc65Result(&sRun, 7));
	AssertInt(0, TestLibc65Result(&sRun, 8));
	AssertInt(1, TestLibc65Result(&sRun, 9));

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65String(void)
{
	BeginTests();

	TestLibc65StringFunctions();
	TestLibc65StringRandomCases();
	TestLibc65StringBanks();
	TestLibc65StringFills();
	TestLibc65String16();
	TestLibc65String32();
	TestLibc65StringStrstrLong();

	TestStatistics();
}

