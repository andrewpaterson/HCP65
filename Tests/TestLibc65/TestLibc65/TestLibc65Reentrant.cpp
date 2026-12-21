#include "TestLib/Assert.h"
#include "TestLibc65Context.h"


//Libc65's reentrant functions called from an interrupt handler while main calls them too: sprintf, strtol, strlen,
//strchr, strcpy, memcmp, toupper, div, abs, qsort, the soft float, the runtime's multiply and divide, an object's
//copy (90 bytes: a call of the runtime's R816_CopyBytes on the W65C816, of memcpy on the 65C64), and memcpy,
//memmove (down and up, short and long: on the W65C816 each runs its mvn or mvp from the stack, HCP65's
//Kernal/ThreadsPlan.txt Q15) and memset, into main's block
//from malloc (another bank than the stack, on the W65C816) or the handler's on its stack.  Work checks
//each answer against another worked out a different way, and gives a bit for each that is wrong.  The handler does
//Work every 32nd time it is let in, so that main gets on, and counts the times it went wrong in guiWrong.  7 if main
//and the handler were never wrong and the handler ran often.  The handler's assembly counts each time in guiInterrupts
//as it returns, as the interrupt line is raised again a few instructions after.
static const char gszReentrantInterrupts[] =
	"#include <stdio.h>\n"
	"#include <stdlib.h>\n"
	"#include <string.h>\n"
	"#include <ctype.h>\n"
	"extern \"C\" { volatile unsigned short guiInterrupts; volatile unsigned short guiWrong; void TestInterruptsOn(); void TestInterruptsOff(); void InterruptWork(); }\n"
	"static int Compare(const void* pv1, const void* pv2) { return *(const int*)pv1 - *(const int*)pv2; }\n"
	"static int Work(int i, unsigned char* puc)\n"
	"{\n"
	"	char	sz[24];\n"
	"	char	szCopy[24];\n"
	"	char*	pcEnd;\n"
	"	int		ai[5];\n"
	"	int		k;\n"
	"	int		iDigits;\n"
	"	int		iWrong;\n"
	"	long	l;\n"
	"	div_t	sDiv;\n"
	"	float	f;\n"
	"	double	d;\n"
	"	struct SBlock { unsigned char auc[90]; } sFrom, sTo;\n"
	"	iWrong = 0;\n"
	"	sprintf(sz, \"%d-%x\", i, i);\n"
	"	l = strtol(sz, &pcEnd, 10);\n"
	"	if ((l != i) || (*pcEnd != '-') || (strtol(pcEnd + 1, NULL, 16) != i)) iWrong |= 1;\n"
	"	iDigits = 1;\n"
	"	for (k = i; k; k /= 10) iDigits++;\n"
	"	for (k = i; k; k >>= 4) iDigits++;\n"
	"	if (strlen(sz) != (size_t)iDigits) iWrong |= 2;\n"
	"	if (strchr(sz, '-') != pcEnd) iWrong |= 4;\n"
	"	strcpy(szCopy, sz);\n"
	"	if (memcmp(szCopy, sz, strlen(sz) + 1) != 0) iWrong |= 8;\n"
	"	if (toupper('a' + i % 26) != 'A' + i % 26) iWrong |= 16;\n"
	"	sDiv = div(i, 7);\n"
	"	if ((sDiv.quot * 7 + sDiv.rem != i) || (abs(-i) != i)) iWrong |= 32;\n"
	"	l = (long)i * 100003L;\n"
	"	if (l / 100003L != i) iWrong |= 64;\n"
	"	f = (float)i;\n"
	"	if (f * 0.5f + f * 0.5f != f) iWrong |= 128;\n"
	"	d = (double)i / 3.0;\n"
	"	if ((int)(d * 3.0 + 0.5) != i) iWrong |= 256;\n"
	"	for (k = 0; k < 5; k++) ai[k] = (i * (k + 3)) % 11;\n"
	"	qsort(ai, 5, sizeof(int), Compare);\n"
	"	for (k = 1; k < 5; k++) if (ai[k - 1] > ai[k]) iWrong |= 512;\n"
	"	for (k = 0; k < 90; k++) sFrom.auc[k] = (unsigned char)(i + k * 3);\n"
	"	sTo = sFrom;\n"
	"	for (k = 0; k < 90; k++) if (sTo.auc[k] != (unsigned char)(i + k * 3)) iWrong |= 1024;\n"
	"	memset(puc, 0, 90);\n"
	"	memcpy(puc, sFrom.auc, 90);\n"
	"	if (memcmp(puc, sFrom.auc, 90) != 0) iWrong |= 2048;\n"
	"	memmove(puc + 3, puc, 6);\n"
	"	memmove(puc + 50, puc + 20, 40);\n"
	"	memmove(puc + 10, puc + 12, 5);\n"
	"	memmove(puc + 30, puc + 60, 20);\n"
	"	for (k = 0; k < 3; k++) if (puc[k] != (unsigned char)(i + k * 3)) iWrong |= 4096;\n"
	"	for (k = 3; k < 9; k++) if (puc[k] != (unsigned char)(i + (k - 3) * 3)) iWrong |= 4096;\n"
	"	for (k = 10; k < 15; k++) if (puc[k] != (unsigned char)(i + (k + 2) * 3)) iWrong |= 4096;\n"
	"	for (k = 30; k < 50; k++) if (puc[k] != (unsigned char)(i + k * 3)) iWrong |= 4096;\n"
	"	for (k = 70; k < 90; k++) if (puc[k] != (unsigned char)(i + (k - 30) * 3)) iWrong |= 4096;\n"
	"	memset(puc + 1, i, 50);\n"
	"	for (k = 1; k < 51; k++) if (puc[k] != (unsigned char)i) iWrong |= 8192;\n"
	"	if (puc[0] != (unsigned char)i || puc[51] != (unsigned char)(i + 21 * 3)) iWrong |= 8192;\n"
	"	return iWrong;\n"
	"}\n"
	"extern \"C\" void InterruptWork()\n"
	"{\n"
	"	static int	siCalls;\n"
	"	if (((siCalls++) & 31) == 0)\n"
	"	{\n"
	"		unsigned char	auc[90];\n"
	"		if (Work(1000 + (siCalls & 1023), auc) != 0) guiWrong++;\n"
	"	}\n"
	"}\n"
	"int main()\n"
	"{\n"
	"	int				i;\n"
	"	int				iWrong;\n"
	"	unsigned char*	puc;\n"
	"	iWrong = 0;\n"
	"	puc = (unsigned char*)malloc(90);\n"
	"	TestInterruptsOn();\n"
	"	for (i = 1; i <= 30; i++) iWrong |= Work(i, puc);\n"
	"	TestInterruptsOff();\n"
	"	free(puc);\n"
	"	return (iWrong == 0) + (guiWrong == 0) * 2 + (guiInterrupts > 1000) * 4;\n"
	"}\n";


//The 65C64's handler for gszReentrantInterrupts (the level interrupt): it saves what a call may change, A, B, W, X
//and Y at their widths (in P) and the pseudo registers [$00] to [$7F], calls InterruptWork with the registers 32 bits
//wide, and counts.
static const char gszReentrantInterrupts65C64[] =
	"		.section text.TestInterrupt\n"
	"		.global TestInterrupt, _TestInterruptsOn, _TestInterruptsOn.a, _TestInterruptsOff, _TestInterruptsOff.a\n"
	"TestInterrupt:\n"
	"		psh P\n"
	"		wtth (A, B), 64\n"
	"		wtth (X, Y), 64\n"
	"		psh (A, B, W, X, Y)\n"
	"		cpy A, [0x00]\n"
	"		psh A\n"
	"		cpy A, [0x08]\n"
	"		psh A\n"
	"		cpy A, [0x10]\n"
	"		psh A\n"
	"		cpy A, [0x18]\n"
	"		psh A\n"
	"		cpy A, [0x20]\n"
	"		psh A\n"
	"		cpy A, [0x28]\n"
	"		psh A\n"
	"		cpy A, [0x30]\n"
	"		psh A\n"
	"		cpy A, [0x38]\n"
	"		psh A\n"
	"		cpy A, [0x40]\n"
	"		psh A\n"
	"		cpy A, [0x48]\n"
	"		psh A\n"
	"		cpy A, [0x50]\n"
	"		psh A\n"
	"		cpy A, [0x58]\n"
	"		psh A\n"
	"		cpy A, [0x60]\n"
	"		psh A\n"
	"		cpy A, [0x68]\n"
	"		psh A\n"
	"		cpy A, [0x70]\n"
	"		psh A\n"
	"		cpy A, [0x78]\n"
	"		psh A\n"
	"		wtth (A, B), 32\n"
	"		wtth (X, Y), 32\n"
	"		jsr _InterruptWork\n"
	"		wth A, 64\n"
	"		pul A\n"
	"		cpy [0x78], A\n"
	"		pul A\n"
	"		cpy [0x70], A\n"
	"		pul A\n"
	"		cpy [0x68], A\n"
	"		pul A\n"
	"		cpy [0x60], A\n"
	"		pul A\n"
	"		cpy [0x58], A\n"
	"		pul A\n"
	"		cpy [0x50], A\n"
	"		pul A\n"
	"		cpy [0x48], A\n"
	"		pul A\n"
	"		cpy [0x40], A\n"
	"		pul A\n"
	"		cpy [0x38], A\n"
	"		pul A\n"
	"		cpy [0x30], A\n"
	"		pul A\n"
	"		cpy [0x28], A\n"
	"		pul A\n"
	"		cpy [0x20], A\n"
	"		pul A\n"
	"		cpy [0x18], A\n"
	"		pul A\n"
	"		cpy [0x10], A\n"
	"		pul A\n"
	"		cpy [0x08], A\n"
	"		pul A\n"
	"		cpy [0x00], A\n"
	"		cpyx A, [_guiInterrupts]:16\n"
	"		add A, 1\n"
	"		cpyx [_guiInterrupts]:16, A\n"
	"		wtth (A, B), 64\n"
	"		wtth (X, Y), 64\n"
	"		pul (A, B, W, X, Y)\n"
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


//The W65C816's: IRQB's native vector in bank 0, a stub there that goes to the handler, and the handler.  It saves A,
//X, Y, B and D (InterruptWork's prologue points D at its own frame), calls InterruptWork in native mode with m, x and
//the decimal flag clear and B 0, and counts.
static const char gszReentrantInterruptsW65C816[] =
	"		.section rodata.TestInterruptVector, at 0xFFEE, keep\n"
	"		.word TestInterruptStub\n"
	"		.section text.TestInterruptStub, at 0xFF10, keep\n"
	"TestInterruptStub:\n"
	"		jml TestInterrupt\n"
	"		.section text.TestInterrupt\n"
	"		.global TestInterrupt, _TestInterruptsOn, _TestInterruptsOn.ax, _TestInterruptsOff, _TestInterruptsOff.ax\n"
	"TestInterrupt:\n"
	"		rep (m, x, d)\n"
	"		.width (A, X), 16\n"
	"		pha\n"
	"		phx\n"
	"		phy\n"
	"		phb\n"
	"		phd\n"
	"		pea 0\n"
	"		plb\n"
	"		plb\n"
	"		jsl _InterruptWork\n"
	"		lda [_guiInterrupts]:24\n"
	"		inc A\n"
	"		sta [_guiInterrupts]:24\n"
	"		pld\n"
	"		plb\n"
	"		ply\n"
	"		plx\n"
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
// Libc65's reentrant functions against an interrupt handler that calls
// them too (gszReentrantInterrupts), with the interrupt line raised as
// often as the program lets the handler in.
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65ReentrantInterrupts(void)
{
	static const char*	aszUnits[] = { "stdio.cpp", "host.cpp", "stdlib.cpp", "string.cpp", "string65C64.asm", "ctype.cpp", "softfloat.cpp", "softfloat65C64.asm", NULL };
	STestLibc65Run		sRun;
	size				uiRaised;
	bool				bResult;

	bResult = TestLibc65Begin(&sRun, aszUnits, "", gszReentrantInterrupts, (gpcTestLibc65Target == TestTargetW65C816()) ? gszReentrantInterruptsW65C816 : gszReentrantInterrupts65C64);
	AssertTrue(bResult);
	if (bResult)
	{
		AssertTrue(TestLibc65RunInterrupted(&sRun, 200000000, &uiRaised));
		AssertInt(7, TestLibc65Return(&sRun));
		AssertTrue(uiRaised > 1000);
	}
	TestLibc65End(&sRun);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestLibc65Reentrant(void)
{
	BeginTests();

	TestLibc65ReentrantInterrupts();

	TestStatistics();
}
