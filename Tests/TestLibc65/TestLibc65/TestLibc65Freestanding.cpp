#include <stdio.h>
#include "BaseLib/Chars.h"
#include "TestLib/Assert.h"
#include "TestLibc65Context.h"


//A freestanding header's program (Input/Freestanding): what its main returns, or the status it ends with, wherever
//the header is right; ../FreestandingHostCheck.py says what that is with the host's compiler and its own headers.
struct STestLibc65Freestanding
{
	const char*		szFile;
	int32			iExpected;
	const char**	aszUnits;	//The Libc65 units it is linked with.
	bool			bExits;		//It ends in _Exit (from quick_exit's functions), its status the value, not from main.
};


static const char*	gaszFreestandingNone[] = { NULL };
static const char*	gaszFreestandingStdlib[] = { "stdlib.cpp", "string.cpp", "string65C64.asm", "ctype.cpp", NULL };
static const char*	gaszFreestandingFloat[] = { "softfloat.cpp", "softfloat65C64.asm", "string65C64.asm", NULL };
static const char*	gaszFreestandingAtomic[] = { "atomic65C64.asm", NULL };


//The headers of a freestanding C++14 implementation ([compliance] Table 16; CppCompilerLib's Cpp14CompliancePlan.txt
//D1), a program or more each, and <utility>, which isn't one of them but is header only too.
static const STestLibc65Freestanding gasTestLibc65Freestanding[] =
{
	{ "cstddef.cpp",								511,	gaszFreestandingNone, false },
	{ "climits.cpp",								31,		gaszFreestandingNone, false },
	{ "cfloat.cpp",									511,	gaszFreestandingFloat, false },
	{ "cstdlib.cpp",								255,	gaszFreestandingStdlib, true },
	{ "initializer_list.cpp",						63,		gaszFreestandingNone, false },
	{ "type_traits.cpp",							32767,	gaszFreestandingNone, false },
	{ "utility.cpp",								255,	gaszFreestandingNone, false },
	{ "atomic.cpp",									4095,	gaszFreestandingAtomic, false },
	{ "limits.cpp",									32767,	gaszFreestandingFloat, false },
	{ "cstdint.cpp",								255,	gaszFreestandingNone, false },
	{ "cstdarg_cstdbool_cstdalign_ciso646.cpp",		11116,	gaszFreestandingNone, false },
};


//<atomic> against an interrupt handler: main adds 1 to each shared object again and again while the handler adds to
//the same objects (1 << 32, 1 << 16, 1 << 8 and 1 << 4), as often as the host can make it.  Not one add of either is
//lost if each atomic operation is done or not started when the handler runs.  31 if every total is right and the
//handler ran often.
static const char gszFreestandingAtomicInterrupts[] =
	"#include <atomic>\n"
	"extern \"C\" { volatile unsigned short guiInterrupts; std::atomic<long long> gllShared; std::atomic<long> glShared; std::atomic<short> gsShared; std::atomic<signed char> gcShared; void TestInterruptsOn(); void TestInterruptsOff(); }\n"
	"int main()\n"
	"{\n"
	"	long long	llInterrupts;\n"
	"	int			i;\n"
	"	TestInterruptsOn();\n"
	"	for (i = 0; i < 400; i++)\n"
	"	{\n"
	"		gllShared.fetch_add(1);\n"
	"		glShared.fetch_add(1);\n"
	"		gsShared.fetch_add(1);\n"
	"		gcShared.fetch_add(1);\n"
	"	}\n"
	"	TestInterruptsOff();\n"
	"	llInterrupts = guiInterrupts;\n"
	"	return (gllShared.load() == 400 + (llInterrupts << 32)) + (glShared.load() == 400 + llInterrupts * 0x10000L) * 2 + (gsShared.load() == (short)(400 + llInterrupts * 0x100)) * 4 + (gcShared.load() == (signed char)(400 + llInterrupts * 0x10)) * 8 + (llInterrupts > 400) * 16;\n"
	"}\n";


//The 65C64's handler for gszFreestandingAtomicInterrupts (the level interrupt), and its routines that let it in and
//keep it out.
static const char gszFreestandingAtomicInterrupts65C64[] =
	"		.section text.TestInterrupt\n"
	"		.global TestInterrupt, _TestInterruptsOn, _TestInterruptsOn.a, _TestInterruptsOff, _TestInterruptsOff.a\n"
	"TestInterrupt:\n"
	"		psh P\n"
	"		wth A, 64\n"
	"		psh A\n"
	"		cpy A, [_gllShared]\n"
	"		add A, 0x100000000\n"
	"		cpy [_gllShared], A\n"
	"		cpyx A, [_glShared]:32\n"
	"		add A, 0x10000\n"
	"		cpyx [_glShared]:32, A\n"
	"		cpyx A, [_gsShared]:16\n"
	"		add A, 0x100\n"
	"		cpyx [_gsShared]:16, A\n"
	"		cpyx A, [_gcShared]:8\n"
	"		add A, 0x10\n"
	"		cpyx [_gcShared]:8, A\n"
	"		cpyx A, [_guiInterrupts]:16\n"
	"		add A, 1\n"
	"		cpyx [_guiInterrupts]:16, A\n"
	"		pul A\n"
	"		pul P\n"
	"		rti\n"
	"_TestInterruptsOn:\n"
	"_TestInterruptsOn.a:\n"
	"		cep l\n"
	"		ret\n"
	"_TestInterruptsOff:\n"
	"_TestInterruptsOff.a:\n"
	"		sep l\n"
	"		ret\n";


//The W65C816's: IRQB's native vector in bank 0, a stub there that goes to the handler, and the handler.
static const char gszFreestandingAtomicInterruptsW65C816[] =
	"		.section rodata.TestInterruptVector, at 0xFFEE, keep\n"
	"		.word TestInterruptStub\n"
	"		.section text.TestInterruptStub, at 0xFF10, keep\n"
	"TestInterruptStub:\n"
	"		jml TestInterrupt\n"
	"		.section text.TestInterrupt\n"
	"		.global TestInterrupt, _TestInterruptsOn, _TestInterruptsOn.ax, _TestInterruptsOff, _TestInterruptsOff.ax\n"
	"TestInterrupt:\n"
	"		rep (m, x)\n"
	"		.width (A, X), 16\n"
	"		pha\n"
	"		lda [_gllShared + 4]:24\n"
	"		clc\n"
	"		adc 1\n"
	"		sta [_gllShared + 4]:24\n"
	"		lda [_gllShared + 6]:24\n"
	"		adc 0\n"
	"		sta [_gllShared + 6]:24\n"
	"		lda [_glShared + 2]:24\n"
	"		inc A\n"
	"		sta [_glShared + 2]:24\n"
	"		lda [_gsShared]:24\n"
	"		clc\n"
	"		adc 0x100\n"
	"		sta [_gsShared]:24\n"
	"		sep m\n"
	"		.width A, 8\n"
	"		lda [_gcShared]:24\n"
	"		clc\n"
	"		adc 0x10\n"
	"		sta [_gcShared]:24\n"
	"		rep m\n"
	"		.width A, 16\n"
	"		lda [_guiInterrupts]:24\n"
	"		inc A\n"
	"		sta [_guiInterrupts]:24\n"
	"		pla\n"
	"		rti\n"
	"_TestInterruptsOn:\n"
	"_TestInterruptsOn.ax:\n"
	"		cli\n"
	"		rtl\n"
	"_TestInterruptsOff:\n"
	"_TestInterruptsOff.ax:\n"
	"		sei\n"
	"		rtl\n";


//The W65C816's own 32 bit load and store (Libc65's __AtomicLoad32Word and __AtomicStore32Word, Kernal/ThreadsPlan.txt
//Q18) against an interrupt handler: main stores a long with its two halves the same again and again, which the handler
//adds to a sum each (so the sums are the same if no store was seen half done), and loads a long whose halves the
//handler adds 1 to (so its halves are the same if no load was half done).  A plain volatile long the handler changes
//the same way shows the interrupts come between a load's two words.  31 if none was half done, the plain one was, and
//the handler ran often.
static const char gszFreestandingAtomicWords[] =
	"#include <atomic>\n"
	"extern \"C\" { volatile unsigned short guiInterrupts; volatile unsigned short guiHighSum; volatile unsigned short guiLowSum; volatile long glPlain; std::atomic<long> glCounted; std::atomic<long> glStored; void TestInterruptsOn(); void TestInterruptsOff(); }\n"
	"int main()\n"
	"{\n"
	"	long	l;\n"
	"	int		iTorn;\n"
	"	int		iPlainTorn;\n"
	"	int		i;\n"
	"	iTorn = 0;\n"
	"	iPlainTorn = 0;\n"
	"	TestInterruptsOn();\n"
	"	for (i = 0; i < 400; i++)\n"
	"	{\n"
	"		glStored.store(i * 0x10001L);\n"
	"		l = glCounted.load();\n"
	"		iTorn += (unsigned short)(l >> 16) != (unsigned short)l;\n"
	"		l = glPlain;\n"
	"		iPlainTorn += (unsigned short)(l >> 16) != (unsigned short)l;\n"
	"	}\n"
	"	TestInterruptsOff();\n"
	"	return (iTorn == 0) + (guiHighSum == guiLowSum) * 2 + (iPlainTorn > 0) * 4 + (glCounted.load() == (long)((unsigned long)guiInterrupts * 0x10001UL)) * 8 + (guiInterrupts > 400) * 16;\n"
	"}\n";


//gszFreestandingAtomicWords's handler, as gszFreestandingAtomicInterruptsW65C816's.
static const char gszFreestandingAtomicWordsW65C816[] =
	"		.section rodata.TestInterruptVector, at 0xFFEE, keep\n"
	"		.word TestInterruptStub\n"
	"		.section text.TestInterruptStub, at 0xFF10, keep\n"
	"TestInterruptStub:\n"
	"		jml TestInterrupt\n"
	"		.section text.TestInterrupt\n"
	"		.global TestInterrupt, _TestInterruptsOn, _TestInterruptsOn.ax, _TestInterruptsOff, _TestInterruptsOff.ax\n"
	"TestInterrupt:\n"
	"		rep (m, x)\n"
	"		.width (A, X), 16\n"
	"		pha\n"
	"		lda [_glCounted]:24\n"
	"		inc A\n"
	"		sta [_glCounted]:24\n"
	"		lda [_glCounted + 2]:24\n"
	"		inc A\n"
	"		sta [_glCounted + 2]:24\n"
	"		lda [_glPlain]:24\n"
	"		inc A\n"
	"		sta [_glPlain]:24\n"
	"		lda [_glPlain + 2]:24\n"
	"		inc A\n"
	"		sta [_glPlain + 2]:24\n"
	"		lda [_glStored + 2]:24\n"
	"		clc\n"
	"		adc [_guiHighSum]:24\n"
	"		sta [_guiHighSum]:24\n"
	"		lda [_glStored]:24\n"
	"		clc\n"
	"		adc [_guiLowSum]:24\n"
	"		sta [_guiLowSum]:24\n"
	"		lda [_guiInterrupts]:24\n"
	"		inc A\n"
	"		sta [_guiInterrupts]:24\n"
	"		pla\n"
	"		rti\n"
	"_TestInterruptsOn:\n"
	"_TestInterruptsOn.ax:\n"
	"		cli\n"
	"		rtl\n"
	"_TestInterruptsOff:\n"
	"_TestInterruptsOff.ax:\n"
	"		sei\n"
	"		rtl\n";

//////////////////////////////////////////////////////////////////////////
//
// The text of a file of Input/Freestanding into pszSource.  False if it
// can't be read.
//
//////////////////////////////////////////////////////////////////////////
static bool TestLibc65FreestandingRead(const char* szFile, CChars* pszSource)
{
	CChars	szPath;
	FILE*	pFile;
	char	ac[4096];
	size	uiRead;

	szPath.Init("Input" _FS_ "Freestanding" _FS_);
	szPath.Append(szFile);
	pFile = fopen(szPath.Text(), "rb");
	szPath.Kill();
	if (!pFile)
	{
		return false;
	}
	for (uiRead = fread(ac, 1, sizeof(ac), pFile); uiRead > 0; uiRead = fread(ac, 1, sizeof(ac), pFile))
	{
		pszSource->Append(ac, uiRead);
	}
	fclose(pFile);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Each freestanding header's program compiled for the target with
// Libc65's headers, linked and run: it returns what the table says.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65FreestandingHeaders(void)
{
	const STestLibc65Freestanding*	psProgram;
	STestLibc65Run					sRun;
	CChars							szSource;
	CChars							szNotRight;
	size							i;
	int32							iResult;

	szNotRight.Init();
	for (i = 0; i < sizeof(gasTestLibc65Freestanding) / sizeof(STestLibc65Freestanding); i++)
	{
		psProgram = &gasTestLibc65Freestanding[i];
		szSource.Init();
		if (!TestLibc65FreestandingRead(psProgram->szFile, &szSource))
		{
			szNotRight.Append(psProgram->szFile)->Append(" (not read) ");
			szSource.Kill();
			continue;
		}
		if (!TestLibc65Begin(&sRun, psProgram->aszUnits, "", szSource.Text()))
		{
			szNotRight.Append(psProgram->szFile)->Append(" (not built) ");
		}
		else if (psProgram->bExits ? !TestLibc65RunToStop(&sRun, 20000000) : !TestLibc65Run(&sRun, 20000000))
		{
			szNotRight.Append(psProgram->szFile)->Append(" (not finished) ");
		}
		else
		{
			iResult = TestLibc65Return(&sRun);
			if (iResult != psProgram->iExpected)
			{
				szNotRight.Append(psProgram->szFile)->Append(" (")->Append((int)iResult)->Append(", not ")->Append((int)psProgram->iExpected)->Append(") ");
			}
		}
		TestLibc65End(&sRun);
		szSource.Kill();
	}
	AssertString("", szNotRight.Text());
	szNotRight.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// <atomic>'s operations against an interrupt handler that changes the same
// objects (gszFreestandingAtomicInterrupts), with the interrupt line raised
// as often as the program lets the handler in.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65FreestandingAtomicInterrupts(void)
{
	STestLibc65Run	sRun;
	size			uiRaised;
	bool			bResult;

	bResult = TestLibc65Begin(&sRun, gaszFreestandingAtomic, "", gszFreestandingAtomicInterrupts, (gpcTestLibc65Target == TestTargetW65C816()) ? gszFreestandingAtomicInterruptsW65C816 : gszFreestandingAtomicInterrupts65C64);
	AssertTrue(bResult);
	if (bResult)
	{
		AssertTrue(TestLibc65RunInterrupted(&sRun, 2000000, &uiRaised));
		AssertInt(31, TestLibc65Return(&sRun));
		AssertTrue(uiRaised > 400);
	}
	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
// The W65C816's 32 bit atomic load and store against an interrupt handler
// (gszFreestandingAtomicWords).  The 65C64 loads and stores 32 bits in one
// instruction, so it has no such routines.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65FreestandingAtomicWords(void)
{
	STestLibc65Run	sRun;
	size			uiRaised;
	bool			bResult;

	if (gpcTestLibc65Target != TestTargetW65C816())
	{
		return;
	}
	bResult = TestLibc65Begin(&sRun, gaszFreestandingAtomic, "", gszFreestandingAtomicWords, gszFreestandingAtomicWordsW65C816);
	AssertTrue(bResult);
	if (bResult)
	{
		AssertTrue(TestLibc65RunInterrupted(&sRun, 2000000, &uiRaised));
		AssertInt(31, TestLibc65Return(&sRun));
		AssertTrue(uiRaised > 400);
	}
	TestLibc65End(&sRun);
}

//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65Freestanding(void)
{
	BeginTests();

	TestLibc65FreestandingHeaders();
	TestLibc65FreestandingAtomicInterrupts();
	TestLibc65FreestandingAtomicWords();

	TestStatistics();
}
