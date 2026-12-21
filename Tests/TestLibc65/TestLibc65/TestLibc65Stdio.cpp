#include <stdio.h>
#include "BaseLib/Chars.h"
#include "TestLib/Assert.h"
#include "TestLibc65Context.h"


//////////////////////////////////////////////////////////////////////////
//
// fread and fwrite with more bytes than 65535, on the host file device.
// A size and a count that each fit a size_t and whose product doesn't
// (500 by 200) are read and written whole on both targets.  On the
// W65C816, where a size_t is 16 bits, fread32 and fwrite32 take a count,
// or a size, of more than one holds (malloc32's blocks are what they
// read into and write from).  What is read is what was written, the
// files are as long as they should be, and the end is the end.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65StdioLargeReadWrite(void)
{
	static const char*	aszUnits[] = { "stdio.cpp", "host.cpp", "stdlib.cpp", "string.cpp", "string65C64.asm", "ctype.cpp", "softfloat.cpp", "softfloat65C64.asm", NULL };
	static const int32	aiExpected[] = { 1, 200, 100000, 200, 0, 1, 1, 100000, 1, 170000, 100000, 1, 1, 1, 0 };
	STestLibc65Run		sRun;
	FILE*				pFile;
	CChars				szFile;
	size				i;
	long				iLength;

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <stdio.h>\n"
		"#include <stdlib.h>\n"
		"#include <string.h>\n"
		"#if defined(__W65C816__)\n"
		"#define big_malloc malloc32\n"
		"#define big_fread fread32\n"
		"#define big_fwrite fwrite32\n"
		"#define big_memcmp memcmp32\n"
		"#else\n"
		"#define big_malloc malloc\n"
		"#define big_fread fread\n"
		"#define big_fwrite fwrite\n"
		"#define big_memcmp memcmp\n"
		"#endif\n"
		"int main()\n"
		"{\n"
		"	long*			p = (long*)0x100000;\n"
		"	unsigned char*	pucWrite = (unsigned char*)big_malloc(100000UL);\n"
		"	unsigned char*	pucRead = (unsigned char*)big_malloc(100000UL);\n"
		"	unsigned long	i;\n"
		"	FILE*			f;\n"
		"	for (i = 0; i < 100000UL; i++) { pucWrite[i] = (unsigned char)(i * 7 + (i >> 8)); pucRead[i] = 0; }\n"
		"	f = fopen(\"Product.bin\", \"wb\");\n"
		"	*p++ = f != NULL;\n"
		"	*p++ = (long)fwrite(pucWrite, 500, 200, f);\n"
		"	*p++ = ftell(f);\n"
		"	fclose(f);\n"
		"	f = fopen(\"Product.bin\", \"rb\");\n"
		"	*p++ = (long)fread(pucRead, 500, 200, f);\n"
		"	*p++ = (long)fread(pucRead, 1, 1, f);\n"
		"	*p++ = feof(f) != 0;\n"
		"	fclose(f);\n"
		"	*p++ = big_memcmp(pucWrite, pucRead, 100000UL) == 0;\n"
		"	for (i = 0; i < 100000UL; i++) { pucRead[i] = 0; }\n"
		"	f = fopen(\"Count.bin\", \"wb\");\n"
		"	*p++ = (long)big_fwrite(pucWrite, 1, 100000UL, f);\n"
		"	*p++ = (long)big_fwrite(pucWrite, 70000UL, 1, f);\n"
		"	*p++ = ftell(f);\n"
		"	fclose(f);\n"
		"	f = fopen(\"Count.bin\", \"rb\");\n"
		"	*p++ = (long)big_fread(pucRead, 1, 100000UL, f);\n"
		"	*p++ = big_memcmp(pucWrite, pucRead, 100000UL) == 0;\n"
		"	for (i = 0; i < 100000UL; i++) { pucRead[i] = 0; }\n"
		"	*p++ = (long)big_fread(pucRead, 70000UL, 1, f);\n"
		"	*p++ = big_memcmp(pucWrite, pucRead, 70000UL) == 0;\n"
		"	*p++ = (long)big_fread(pucRead, 70000UL, 1, f);\n"
		"	fclose(f);\n"
		"	return 0;\n"
		"}\n"));
	TestLibc65HostFiles(&sRun);
	AssertTrue(TestLibc65Run(&sRun, 200000000));

	for (i = 0; i < sizeof(aiExpected) / sizeof(int32); i++)
	{
		AssertInt(aiExpected[i], TestLibc65Result(&sRun, i));
	}

	//The host's files are as long as the program was told.
	szFile.Init("Output" _FS_ "Host");
	szFile.Append((gpcTestLibc65Target == TestTargetW65C816()) ? "W65C816" : "65C64")->Append(_FS_ "Count.bin");
	pFile = fopen(szFile.Text(), "rb");
	AssertNotNull(pFile);
	if (pFile)
	{
		fseek(pFile, 0, SEEK_END);
		iLength = ftell(pFile);
		fclose(pFile);
		AssertInt(170000, (int)iLength);
	}
	szFile.Kill();

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// stdin reads the console's input (CAsm65Memory's SetConsoleInput):
// getchar, and fgets to a new line, to the buffer's size and to the
// input's end; then EOF.  With no input the first read is EOF.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65StdioConsoleInput(void)
{
	static const char*	aszUnits[] = { "stdio.cpp", "host.cpp", "stdlib.cpp", "string.cpp", "string65C64.asm", "ctype.cpp", "softfloat.cpp", "softfloat65C64.asm", NULL };
	static const int32	aiExpected[] = { 0, 'a', 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -1 };
	static const char*	szSource =
		"#include <stdio.h>\n"
		"#include <string.h>\n"
		"int main()\n"
		"{\n"
		"	long*	p = (long*)0x100000;\n"
		"	char	sz[8];\n"
		"	*p++ = feof(stdin);\n"
		"	*p++ = getchar();\n"
		"	*p++ = fgets(sz, 8, stdin) == sz;\n"
		"	*p++ = strcmp(sz, \"b\\n\") == 0;\n"
		"	*p++ = fgets(sz, 5, stdin) == sz;\n"
		"	*p++ = strcmp(sz, \"line\") == 0;\n"
		"	*p++ = fgets(sz, 8, stdin) == sz;\n"
		"	*p++ = strcmp(sz, \" two\\n\") == 0;\n"
		"	*p++ = fgets(sz, 8, stdin) == sz;\n"
		"	*p++ = strcmp(sz, \"xyz\") == 0;\n"
		"	*p++ = feof(stdin) != 0;\n"
		"	*p++ = fgets(sz, 8, stdin) == NULL;\n"
		"	*p++ = getchar();\n"
		"	return 0;\n"
		"}\n";
	STestLibc65Run		sRun;
	CChars				szInput;
	size				i;

	szInput.Init("ab\nline two\nxyz");
	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "", szSource));
	sRun.pcMemory->SetConsoleInput(&szInput);
	AssertTrue(TestLibc65Run(&sRun, 10000000));
	for (i = 0; i < sizeof(aiExpected) / sizeof(int32); i++)
	{
		AssertInt(aiExpected[i], TestLibc65Result(&sRun, i));
	}
	TestLibc65End(&sRun);
	szInput.Kill();

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <stdio.h>\n"
		"int main()\n"
		"{\n"
		"	long*	p = (long*)0x100000;\n"
		"	*p++ = getchar();\n"
		"	*p++ = feof(stdin) != 0;\n"
		"	return 0;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 10000000));
	AssertInt(-1, TestLibc65Result(&sRun, 0));
	AssertInt(1, TestLibc65Result(&sRun, 1));
	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// setvbuf and setbuf on the host file device, where a file isn't
// buffered: a file takes each mode, the console and an unknown mode are
// refused, and what is written reads back.  The buffers themselves are
// the kernal's (TestHCP65Lib's FileTest).
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65StdioSetvbuf(void)
{
	static const char*	aszUnits[] = { "stdio.cpp", "host.cpp", "stdlib.cpp", "string.cpp", "string65C64.asm", "ctype.cpp", "softfloat.cpp", "softfloat65C64.asm", NULL };
	static const int32	aiExpected[] = { 1, 1, 1, 1, 1, 1, 1, 100, 1 };
	STestLibc65Run		sRun;
	size				i;

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <stdio.h>\n"
		"#include <string.h>\n"
		"int main()\n"
		"{\n"
		"	long*			p = (long*)0x100000;\n"
		"	static char		acBuffer[BUFSIZ];\n"
		"	unsigned char	aucWrite[100];\n"
		"	unsigned char	aucRead[120];\n"
		"	int				i;\n"
		"	FILE*			f;\n"
		"	for (i = 0; i < 100; i++) { aucWrite[i] = (unsigned char)(i * 7); }\n"
		"	*p++ = setvbuf(stdout, NULL, _IONBF, 0) != 0;\n"
		"	f = fopen(\"Buffered.bin\", \"wb\");\n"
		"	*p++ = setvbuf(f, NULL, 7, 0) != 0;\n"
		"	*p++ = setvbuf(f, NULL, _IONBF, 0) == 0;\n"
		"	*p++ = setvbuf(f, NULL, _IOLBF, 0) == 0;\n"
		"	*p++ = setvbuf(f, acBuffer, _IOFBF, 64) == 0;\n"
		"	setbuf(f, acBuffer);\n"
		"	*p++ = fwrite(aucWrite, 1, 60, f) == 60;\n"
		"	*p++ = fwrite(&aucWrite[60], 1, 40, f) == 40;\n"
		"	fclose(f);\n"
		"	f = fopen(\"Buffered.bin\", \"rb\");\n"
		"	*p++ = (long)fread(aucRead, 1, 120, f);\n"
		"	fclose(f);\n"
		"	*p++ = memcmp(aucWrite, aucRead, 100) == 0;\n"
		"	return 0;\n"
		"}\n"));
	TestLibc65HostFiles(&sRun);
	AssertTrue(TestLibc65Run(&sRun, 20000000));

	for (i = 0; i < sizeof(aiExpected) / sizeof(int32); i++)
	{
		AssertInt(aiExpected[i], TestLibc65Result(&sRun, i));
	}

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// inttypes.h's printf macros, which differ by target (int32_t is long on
// the W65C816, int on the 65C64): each width's d, i, o, u, x and X, and
// the LEAST, FAST, MAX and PTR forms, print a known value as g++'s do.
// And intmax_t's functions, imaxabs, imaxdiv, strtoimax and strtoumax.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65StdioFormatMacros(void)
{
	static const char*	aszUnits[] = { "stdio.cpp", "host.cpp", "stdlib.cpp", "string.cpp", "string65C64.asm", "ctype.cpp", "softfloat.cpp", "softfloat65C64.asm", NULL };
	static const int32	aiExpected[] = { 1, 1, 1, 1, 1, 1, 1, 1 };
	STestLibc65Run		sRun;
	size				i;

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <stdio.h>\n"
		"#include <inttypes.h>\n"
		"#include <errno.h>\n"
		"int main()\n"
		"{\n"
		"	long*		p = (long*)0x100000;\n"
		"	char*		pc = (char*)0x108000;\n"
		"	int8_t		i8 = -100;\n"
		"	uint8_t		u8 = 200;\n"
		"	int16_t		i16 = -30000;\n"
		"	uint16_t	u16 = 60000;\n"
		"	int32_t		i32 = -2000000000;\n"
		"	uint32_t	u32 = 4000000000UL;\n"
		"	int64_t		i64 = -9000000000000000000LL;\n"
		"	uint64_t	u64 = 18000000000000000000ULL;\n"
		"	imaxdiv_t	sDiv;\n"
		"	char*		szEnd;\n"
		"	pc += sprintf(pc, \"%\" PRId8 \" %\" PRIi8 \" %\" PRIo8 \" %\" PRIu8 \" %\" PRIx8 \" %\" PRIX8 \"|\", i8, i8, u8, u8, u8, u8);\n"
		"	pc += sprintf(pc, \"%\" PRId16 \" %\" PRIi16 \" %\" PRIo16 \" %\" PRIu16 \" %\" PRIx16 \" %\" PRIX16 \"|\", i16, i16, u16, u16, u16, u16);\n"
		"	pc += sprintf(pc, \"%\" PRId32 \" %\" PRIi32 \" %\" PRIo32 \" %\" PRIu32 \" %\" PRIx32 \" %\" PRIX32 \"|\", i32, i32, u32, u32, u32, u32);\n"
		"	pc += sprintf(pc, \"%\" PRId64 \" %\" PRIi64 \" %\" PRIo64 \" %\" PRIu64 \" %\" PRIx64 \" %\" PRIX64 \"|\", i64, i64, u64, u64, u64, u64);\n"
		"	pc += sprintf(pc, \"%\" PRIdLEAST8 \" %\" PRIuLEAST16 \" %\" PRIXLEAST32 \" %\" PRIdLEAST64 \"|\", (int_least8_t)i8, (uint_least16_t)u16, (uint_least32_t)u32, (int_least64_t)i64);\n"
		"	pc += sprintf(pc, \"%\" PRIdFAST8 \" %\" PRIuFAST16 \" %\" PRIXFAST32 \" %\" PRIdFAST64 \"|\", (int_fast8_t)i8, (uint_fast16_t)u16, (uint_fast32_t)u32, (int_fast64_t)i64);\n"
		"	pc += sprintf(pc, \"%\" PRIdMAX \" %\" PRIXMAX \" %\" PRIdPTR \" %\" PRIXPTR, (intmax_t)i64, (uintmax_t)u64, (intptr_t)i32, (uintptr_t)u32);\n"
		"	*p++ = imaxabs(i64) == 9000000000000000000LL;\n"
		"	*p++ = imaxabs(INTMAX_C(12)) == 12;\n"
		"	sDiv = imaxdiv(-9000000000000000007LL, 1000000000LL);\n"
		"	*p++ = (sDiv.quot == -9000000000LL) && (sDiv.rem == -7);\n"
		"	*p++ = (strtoimax(\"-9000000000000000000x\", &szEnd, 10) == i64) && (*szEnd == 'x');\n"
		"	*p++ = strtoumax(\"0xF9CCD8A1C5080000\", NULL, 16) == u64;\n"
		"	errno = 0;\n"
		"	*p++ = (strtoimax(\"99999999999999999999\", NULL, 10) == INTMAX_MAX) && (errno == ERANGE);\n"
		"	errno = 0;\n"
		"	*p++ = (strtoumax(\"99999999999999999999\", NULL, 10) == UINTMAX_MAX) && (errno == ERANGE);\n"
		"	*p++ = (sizeof(SCNd16) == ((sizeof(int16_t) == sizeof(int)) ? 2 : 3)) && (sizeof(SCNd32) == ((sizeof(int32_t) == sizeof(int)) ? 2 : 3)) && (sizeof(SCNu8) == 4);\n"
		"	return 0;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 20000000));

	AssertString("-100 -100 310 200 c8 C8|"
				 "-30000 -30000 165140 60000 ea60 EA60|"
				 "-2000000000 -2000000000 35632624000 4000000000 ee6b2800 EE6B2800|"
				 "-9000000000000000000 -9000000000000000000 1747146612070502000000 18000000000000000000 f9ccd8a1c5080000 F9CCD8A1C5080000|"
				 "-100 60000 EE6B2800 -9000000000000000000|"
				 "-100 60000 EE6B2800 -9000000000000000000|"
				 "-9000000000000000000 F9CCD8A1C5080000 -2000000000 EE6B2800", TestLibc65Bytes(&sRun, 0));
	for (i = 0; i < sizeof(aiExpected) / sizeof(int32); i++)
	{
		AssertInt(aiExpected[i], TestLibc65Result(&sRun, i));
	}

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// sscanf: each conversion, a width, a suppressed one, the lengths, sets,
// white space and literal text in the format, %n, and where it stops: a
// character that doesn't match, a number with no digits, the text's end
// (EOF when nothing was converted before it).  int is 16 bits on the
// W65C816, so the wide values are read with their lengths.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65StdioSscanf(void)
{
	static const char*	aszUnits[] = { "stdio.cpp", "host.cpp", "stdlib.cpp", "string.cpp", "string65C64.asm", "ctype.cpp", "softfloat.cpp", "softfloat65C64.asm", NULL };
	STestLibc65Run		sRun;

	AssertTrue(TestLibc65Begin(&sRun, aszUnits, "",
		"#include <stdio.h>\n"
		"#include <stdarg.h>\n"
		"static int Scan(const char* szText, const char* szFormat, ...)\n"
		"{\n"
		"	va_list	vaArguments;\n"
		"	int		iResult;\n"
		"	va_start(vaArguments, szFormat);\n"
		"	iResult = vsscanf(szText, szFormat, vaArguments);\n"
		"	va_end(vaArguments);\n"
		"	return iResult;\n"
		"}\n"
		"int main()\n"
		"{\n"
		"	char*				pc = (char*)0x108000;\n"
		"	int					n;\n"
		"	int					a;\n"
		"	int					b;\n"
		"	int					c;\n"
		"	int					d;\n"
		"	long				l;\n"
		"	long long			ll;\n"
		"	short				h;\n"
		"	signed char			hh;\n"
		"	unsigned long		ul;\n"
		"	size_t				z;\n"
		"	float				f;\n"
		"	float				f2;\n"
		"	double				dd;\n"
		"	long double			ld;\n"
		"	char				s1[20];\n"
		"	char				s2[20];\n"
		"	char				s3[20];\n"
		"#define RESET	a = b = c = d = -1; s1[0] = s2[0] = s3[0] = 0;\n"
		"	RESET n = sscanf(\"12 -34 0x1f 077\", \"%d %d %i %i\", &a, &b, &c, &d);\n"
		"	pc += sprintf(pc, \"%d:%d,%d,%d,%d|\", n, a, b, c, d);\n"
		"	RESET n = sscanf(\"ff7f00\", \"%2x%2x%2x%n\", &a, &b, &c, &d);\n"
		"	pc += sprintf(pc, \"%d:%d,%d,%d,%d|\", n, a, b, c, d);\n"
		"	RESET n = sscanf(\"ff7f0\", \"%2x%2x%2x%n\", &a, &b, &c, &d);\n"
		"	pc += sprintf(pc, \"%d:%d,%d,%d,%d|\", n, a, b, c, d);\n"
		"	RESET n = sscanf(\"zz\", \"%2x\", &a);\n"
		"	pc += sprintf(pc, \"%d:%d|\", n, a);\n"
		"	RESET n = sscanf(\"\", \"%d\", &a);\n"
		"	pc += sprintf(pc, \"%d:%d|\", n, a);\n"
		"	RESET n = sscanf(\"  \", \"%s\", s1);\n"
		"	pc += sprintf(pc, \"%d:%s|\", n, s1);\n"
		"	RESET n = sscanf(\"5\", \"%d %d\", &a, &b);\n"
		"	pc += sprintf(pc, \"%d:%d,%d|\", n, a, b);\n"
		"	RESET n = sscanf(\"x\", \"%d%n\", &a, &b);\n"
		"	pc += sprintf(pc, \"%d:%d,%d|\", n, a, b);\n"
		"	RESET n = sscanf(\"-12\", \"%2d%d\", &a, &b);\n"
		"	pc += sprintf(pc, \"%d:%d,%d|\", n, a, b);\n"
		"	RESET n = sscanf(\"1 2 3\", \"%d %*d %d\", &a, &b);\n"
		"	pc += sprintf(pc, \"%d:%d,%d|\", n, a, b);\n"
		"	RESET n = sscanf(\"100% 1;2\", \"%d%%%n %d,%d\", &a, &b, &c, &d);\n"
		"	pc += sprintf(pc, \"%d:%d,%d,%d,%d|\", n, a, b, c, d);\n"
		"	RESET n = sscanf(\"0x1 010 -0x10\", \"%i%n %i %i\", &a, &b, &c, &d);\n"
		"	pc += sprintf(pc, \"%d:%d,%d,%d,%d|\", n, a, b, c, d);\n"
		"	RESET n = sscanf(\"hello world\", \"%3s%s %s\", s1, s2, s3);\n"
		"	pc += sprintf(pc, \"%d:%s,%s,%s|\", n, s1, s2, s3);\n"
		"	RESET n = sscanf(\"key=value;rest\", \"%[^=]=%[^;];%s\", s1, s2, s3);\n"
		"	pc += sprintf(pc, \"%d:%s,%s,%s|\", n, s1, s2, s3);\n"
		"	RESET n = sscanf(\"abc123 ]]x a-b\", \"%[a-c]%d %[]]%s %[a-]\", s1, &a, s2, s3, s1);\n"
		"	pc += sprintf(pc, \"%d:%s,%d,%s,%s|\", n, s1, a, s2, s3);\n"
		"	RESET n = sscanf(\" x\", \"%c\", s1);\n"
		"	pc += sprintf(pc, \"%d:%d|\", n, (int)s1[0]);\n"
		"	RESET n = sscanf(\" xyz\", \" %2c%c\", s1, s2);\n"
		"	pc += sprintf(pc, \"%d:%d,%d,%d|\", n, (int)s1[0], (int)s1[1], (int)s2[0]);\n"
		"	n = sscanf(\"-70000 123456789012 200 -3\", \"%ld %lld %hhd %hd\", &l, &ll, &hh, &h);\n"
		"	pc += sprintf(pc, \"%d:%ld,%lld,%d,%d|\", n, l, ll, (int)hh, (int)h);\n"
		"	n = sscanf(\"4000000000 17 ffffffff\", \"%lu %zu %lx\", &ul, &z, &l);\n"
		"	pc += sprintf(pc, \"%d:%lu,%u,%ld|\", n, ul, (unsigned)z, l);\n"
		"	n = sscanf(\"3.25 -1e3 .5 1e\", \"%f %lf %f %lf%n\", &f, &dd, &f2, &dd, &a);\n"
		"	pc += sprintf(pc, \"%d:%d,%d,%d|\", n, (int)(f * 100), (int)(f2 * 10), (int)dd);\n"
		"	n = sscanf(\"-2.5e2x 12345 .\", \"%lf%c %2f%*d %f\", &dd, s1, &f, &f2);\n"
		"	pc += sprintf(pc, \"%d:%d,%d,%d|\", n, (int)dd, (int)s1[0], (int)f);\n"
		"	RESET n = sscanf(\"0xz 0x\", \"%i%n%c %i%n\", &a, &b, s1, &c, &d);\n"
		"	pc += sprintf(pc, \"%d:%d,%d,%d,%d,%d|\", n, a, b, (int)s1[0], c, d);\n"
		"	RESET n = sscanf(\"1e+z 2.5e\", \"%lf%n%c %f%n\", &dd, &a, s1, &f, &b);\n"
		"	pc += sprintf(pc, \"%d:%d,%d,%d,%d,%d|\", n, (int)dd, a, (int)s1[0], (int)(f * 10), b);\n"
		"	n = sscanf(\"inf -Infinity nan 2.5 1e2\", \"%f %lf %f %Lf %a\", &f, &dd, &f2, &ld, &f);\n"
		"	pc += sprintf(pc, \"%d:%d,%d,%d,%d|\", n, (int)(f2 != f2), (int)(dd < -1e300), (int)(ld * 10), (int)f);\n"
		"	RESET n = sscanf(\"infinity\", \"%3f%s\", &f, s1);\n"
		"	pc += sprintf(pc, \"%d:%d,%s|\", n, (int)(f > 1e30f), s1);\n"
		"	RESET n = Scan(\"7 up\", \"%d %s\", &a, s1);\n"
		"	pc += sprintf(pc, \"%d:%d,%s\", n, a, s1);\n"
		"	return 0;\n"
		"}\n"));
	AssertTrue(TestLibc65Run(&sRun, 100000000));

	AssertString("4:12,-34,31,63|"
				 "3:255,127,0,6|"
				 "3:255,127,0,5|"
				 "0:-1|"
				 "-1:-1|"
				 "-1:|"
				 "1:5,-1|"
				 "0:-1,-1|"
				 "2:-1,2|"
				 "2:1,3|"
				 "2:100,4,1,-1|"
				 "3:1,3,8,-16|"
				 "3:hel,lo,world|"
				 "3:key,value,rest|"
				 "5:a-,123,]],x|"
				 "1:32|"
				 "2:120,121,122|"
				 "4:-70000,123456789012,-56,-3|"
				 "3:4000000000,17,-1|"
				 "4:325,5,1|"
				 "3:-250,120,12|"
				 "3:0,2,122,0,6|"  //A 0x with no digit and an e with none are taken whole, as glibc's are.
				 "3:1,3,122,25,9|"
				 "5:1,1,25,100|"  //inf, infinity and nan, %Lf, and %a on a decimal (hex floats aren't read).
				 "2:1,inity|"
				 "2:7,up", TestLibc65Bytes(&sRun, 0));

	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65Stdio(void)
{
	BeginTests();

	TestLibc65StdioLargeReadWrite();
	TestLibc65StdioConsoleInput();
	TestLibc65StdioSetvbuf();
	TestLibc65StdioFormatMacros();
	TestLibc65StdioSscanf();

	TestStatistics();
}
