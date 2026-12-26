#include <string.h>
#include "BaseLib/PrimitiveTypes.h"
#include "BaseLib/Chars.h"
#include "BaseLib/FileUtil.h"
#include "Assembler65Lib/Asm65Memory.h"
#include "MicroprocessorLib/FastW65C816.h"
#include "CppCompiler65Lib/CPP65Builder.h"
#include "CppCompilerLib/CPPTarget.h"
#include "TestLib/Assert.h"
#include "TestCPP65Context.h"
#include "TestCPPW65C816.h"


//Derived classes, declarations, declarators, access and special members on each processor, as the compiler's
//reference states them (derived.md, declarations.md, declarators.md, access.md, special.md): rules no other test showed.


//////////////////////////////////////////////////////////////////////////
//
// Builds szSource as a program for pcTarget, with the start up (and the
// W65C816's math tables).  False if it was refused.
//
//////////////////////////////////////////////////////////////////////////
static bool TestCPPDeclarationsAndAccessBuild(CCPP65Builder* pcBuilder, const char* szSource, CCPPTarget* pcTarget)
{
	CFileUtil	cFileUtil;
	CChars		szLibc65;
	bool		bBuilt;

	pcBuilder->Init();
	pcBuilder->SetTarget(pcTarget);
	TestCPP65AddIncludeDirectories(pcBuilder);
	bBuilt = pcBuilder->AddStartUp();
	if (pcTarget == TestCPPTargetW65C816())
	{
		TestCPP65LibrariesDirectory(&szLibc65, "Libc65");
		szLibc65.Append("Libc65");
		cFileUtil.FullPath(&szLibc65);
		pcBuilder->AddMathTables(szLibc65.Text());
		szLibc65.Kill();
	}
	bBuilt &= pcBuilder->AddSource("Test.cpp", szSource);
	bBuilt &= pcBuilder->Link();
	return bBuilt && (pcBuilder->GetErrors()[0] == '\0');
}


//////////////////////////////////////////////////////////////////////////
//
// Whether szSource builds for pcTarget, and, if szError is given, whether
// the errors of one that doesn't have it in them.
//
//////////////////////////////////////////////////////////////////////////
static bool TestCPPDeclarationsAndAccessBuilds(const char* szSource, CCPPTarget* pcTarget, const char* szError = NULL)
{
	CCPP65Builder	cBuilder;
	bool			bBuilt;

	bBuilt = TestCPPDeclarationsAndAccessBuild(&cBuilder, szSource, pcTarget);
	if (!bBuilt && szError)
	{
		AssertTrue(strstr(cBuilder.GetErrors(), szError) != NULL);
	}
	cBuilder.Kill();
	return bBuilt;
}


//////////////////////////////////////////////////////////////////////////
//
// Builds and runs szSource on pcTarget: whether the processor stopped at
// the label szLabel, a routine that is only an stp: on it or past it, by
// up to the 65C64's longest encoding of stp (it has an extend code).
//
//////////////////////////////////////////////////////////////////////////
static bool TestCPPDeclarationsAndAccessStopsAt(const char* szSource, CCPPTarget* pcTarget, const char* szLabel)
{
	CCPP65Builder	cBuilder;
	STestCPP65Run	sRun;
	CAsm65Memory	cMemory;
	CFastW65C816	cFast;
	int64			lliLabel;
	int64			lliProgramCounter;
	bool			bStopped;

	bStopped = false;
	lliProgramCounter = -1;
	lliLabel = -2;
	AssertTrue(TestCPPDeclarationsAndAccessBuild(&cBuilder, szSource, pcTarget));
	AssertString("", cBuilder.GetErrors());
	AssertTrue(cBuilder.GetSymbol(szLabel, &lliLabel));
	if (pcTarget == TestCPPTargetW65C816())
	{
		cMemory.Init(ASM65_MEMORY_LOW_SIZE);
		cMemory.Load(cBuilder.GetOutput());
		cMemory.InitFast65816(&cFast);
		cFast.Reset();
		bStopped = (cFast.Run(1000000) < 1000000) && cFast.IsStopped();
		lliProgramCounter = ((int64)cFast.GetProgramBank() << 16) | cFast.GetProgramCounter();
		cFast.Kill();
		cMemory.Kill();
	}
	else
	{
		TestCPP65BeginBuilt(&sRun, &cBuilder);
		bStopped = (TestCPP65Run(&sRun, 1000000) < 1000000) && TestCPP65MPU(&sRun)->IsStopped();
		lliProgramCounter = TestCPP65MPU(&sRun)->GetProgramCounter();
		TestCPP65End(&sRun);
	}
	cBuilder.Kill();
	return bStopped && (lliProgramCounter >= lliLabel) && (lliProgramCounter <= lliLabel + 4);
}


//////////////////////////////////////////////////////////////////////////
//
// An attribute on a base specifier is taken and changes nothing: the
// bases are made, converted to and read as without it ([class.derived]
// p1).  g++ refuses the attribute, so this isn't a clause case.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDerivedBaseAttribute(void)
{
	const char*	szSource =
		"struct A { int a = 1; };\n"
		"struct B { int b = 2; };\n"
		"struct E : [[maybe_unused]] A, [[hcp::unknown(1)]] virtual B { };\n"
		"int main() { E e; A* p = &e; B& q = e; return e.a + e.b * 10 + p->a * 100 + q.b * 1000; }\n";

	AssertInt(2121, TestCPP65Main(szSource));
	AssertInt(2121, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// The copy assignment the compiler writes assigns a virtual base once, in
// C : B, A with B and A each : virtual V ([class.copy] p28 leaves it open;
// g++ assigns V twice, giving 25).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDerivedVirtualBaseAssignedOnce(void)
{
	const char*	szSource =
		"int giAssigned = 0;\n"
		"struct V { int v = 0; V& operator=(const V& o) { v = o.v; giAssigned++; return *this; } };\n"
		"struct B : virtual V { int b = 0; };\n"
		"struct A : virtual V { int a = 0; };\n"
		"struct C : B, A { };\n"
		"int main()\n"
		"{\n"
		"	C x;\n"
		"	C y;\n"
		"	y.v = 5;\n"
		"	x = y;\n"
		"	return giAssigned * 10 + x.v;\n"
		"}\n";

	AssertInt(15, TestCPP65Main(szSource));
	AssertInt(15, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// A virtual call that reaches a pure virtual function, from the abstract
// class's constructor, is undefined ([class.abstract] p6): the program
// stops in R_Pure, on both processors, and main never returns.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDerivedPureCallStops(void)
{
	const char*	szSource =
		"struct A { A() { Call(); } void Call() { F(); } virtual int F() = 0; };\n"
		"struct B : A { int F() override { return 1; } };\n"
		"int main() { B b; return 5; }\n";

	AssertTrue(TestCPPDeclarationsAndAccessStopsAt(szSource, TestCPPTarget65C64(), "R_Pure"));
	AssertTrue(TestCPPDeclarationsAndAccessStopsAt(szSource, TestCPPTargetW65C816(), "R_Pure"));
}


//////////////////////////////////////////////////////////////////////////
//
// A value cast to an enumeration from outside its range, unspecified in
// C++14 ([expr.static.cast] p10), is the underlying type's value:
// static_cast<E>(300) keeps 300, and is 44 with an unsigned char base, in
// a constant expression too.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDclEnumValueOutside(void)
{
	const char*	szSource =
		"enum E { A, B };\n"
		"enum F : unsigned char { C, D };\n"
		"constexpr E ge = static_cast<E>(5);\n"
		"constexpr F gf = static_cast<F>(300);\n"
		"static_assert(ge == 5 && gf == 44, \"kept\");\n"
		"int main()\n"
		"{\n"
		"	int i = 300;\n"
		"	E e = static_cast<E>(i);\n"
		"	F f = static_cast<F>(i);\n"
		"	int r = 0;\n"
		"	if (e == 300) r += 1;\n"
		"	if (f == 44) r += 2;\n"
		"	if ((int)ge == 5) r += 4;\n"
		"	if ((int)gf == 44) r += 8;\n"
		"	if (static_cast<E>(300) == 300) r += 16;\n"
		"	return r;\n"
		"}\n";

	AssertInt(31, TestCPP65Main(szSource));
	AssertInt(31, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// Language linkage isn't part of a function's type, as in g++ (C++14's
// [dcl.link] p1 makes it so): a pointer to an extern "C" function and one
// to a C++ function are one type, and Call(CF*) and Call(int (*)(int)) one
// function.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDclLinkageNotInType(void)
{
	const char*	szSource =
		"extern \"C\" typedef int CF(int);\n"
		"extern \"C\" int CInc(int a) { return a + 1; }\n"
		"int Dbl(int a) { return a * 2; }\n"
		"int Call(CF* p);\n"
		"int Call(int (*p)(int)) { return p(10); }\n"
		"int main()\n"
		"{\n"
		"	CF* q = Dbl;\n"
		"	int (*r)(int) = CInc;\n"
		"	return Call(q) + Call(r) + Call(CInc) + Call(Dbl);\n"
		"}\n";

	AssertInt(62, TestCPP65Main(szSource));
	AssertInt(62, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// A reference member takes a pointer's 4 bytes on both processors
// ([dcl.ref] p4 leaves whether it takes storage open).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDclReferenceMemberSize(void)
{
	const char*	szSource =
		"struct R { int& r; };\n"
		"int main() { return sizeof(R) * 10 + sizeof(int*); }\n";

	AssertInt(44, TestCPP65Main(szSource));
	AssertInt(44, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// Whether an integer conversion in braces narrows depends on the processor
// ([dcl.init.list] p7): int is 16 bits on the W65C816 and 32 on the 65C64,
// so a long, an unsigned short and 70000 narrow to int only on the
// W65C816, and a long long on both.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDclNarrowingByProcessor(void)
{
	const char*	szLong = "int main() { long l = 5; int x{ l }; return x == 5 ? 1 : 2; }\n";
	const char*	szUnsignedShort = "int main() { unsigned short u = 5; int x{ u }; return x == 5 ? 1 : 2; }\n";
	const char*	szConstant = "int main() { int x{ 70000 }; return x == 5 ? 1 : 2; }\n";
	const char*	szLongLong = "int main() { long long l = 5; int x{ l }; return x == 5 ? 1 : 2; }\n";
	const char*	szNarrows = "The conversion could lose some of the value";

	AssertInt(1, TestCPP65Main(szLong));
	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szLong, TestCPPTargetW65C816(), szNarrows));
	AssertInt(1, TestCPP65Main(szUnsignedShort));
	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szUnsignedShort, TestCPPTargetW65C816(), szNarrows));
	AssertInt(2, TestCPP65Main(szConstant));
	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szConstant, TestCPPTargetW65C816(), szNarrows));
	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szLongLong, TestCPPTarget65C64(), szNarrows));
	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szLongLong, TestCPPTargetW65C816(), szNarrows));
}


//////////////////////////////////////////////////////////////////////////
//
// The largest array, left to the implementation: a global array past 64KB
// works on both, reached by a long index, but its sizeof is cut modulo
// 65536 on the W65C816 (main returns 7 there, 9 on the 65C64).  A local
// array is limited by the W65C816's frame: 50000 bytes are refused, 40000
// work; the 65C64 takes 100000.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDclLargestArray(void)
{
	const char*	szGlobal =
		"char ga[100000];\n"
		"char gb[0x30000];\n"
		"int main()\n"
		"{\n"
		"	long i;\n"
		"	for (i = 0; i < 100000L; i += 999L) ga[i] = (char)(i & 0x7F);\n"
		"	int r = 0;\n"
		"	if (ga[99900L] == (char)(99900L & 0x7F) && ga[999L * 70] == (char)((999L * 70) & 0x7F)) r += 1;\n"
		"	if (sizeof(gb) == 0) r += 2;\n"
		"	if (sizeof(ga) == (unsigned)(100000L & 0xFFFF)) r += 4;\n"
		"	if (sizeof(gb) == (unsigned long)0x30000) r += 8;\n"
		"	return r;\n"
		"}\n";
	const char*	szLocal100000 =
		"int Fill(int n)\n"
		"{\n"
		"	char a[100000];\n"
		"	long i;\n"
		"	for (i = 0; i < 100000L; i += 1000L) a[i] = (char)n;\n"
		"	return a[99000L] + (sizeof(a) == 100000L);\n"
		"}\n"
		"int main() { return Fill(6); }\n";
	const char*	szLocal50000 =
		"int Fill(int n)\n"
		"{\n"
		"	char a[50000];\n"
		"	long i;\n"
		"	for (i = 0; i < 50000L; i += 1000L) a[i] = (char)n;\n"
		"	return a[49000L] + (sizeof(a) == 50000L);\n"
		"}\n"
		"int main() { return Fill(6); }\n";
	const char*	szLocal40000 =
		"int Fill(int n)\n"
		"{\n"
		"	char a[40000];\n"
		"	long i;\n"
		"	for (i = 0; i < 40000L; i += 1000L) a[i] = (char)n;\n"
		"	return a[39000L] + (sizeof(a) == 40000L);\n"
		"}\n"
		"int main() { return Fill(6); }\n";
	const char*	szFrame = "The frame is too big for the W65C816's stack";

	AssertInt(9, TestCPP65Main(szGlobal));
	AssertInt(7, TestCPP816Run(szGlobal, false));
	AssertInt(7, TestCPP65Main(szLocal100000));
	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szLocal100000, TestCPPTargetW65C816(), szFrame));
	AssertInt(7, TestCPP65Main(szLocal50000));
	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szLocal50000, TestCPPTargetW65C816(), szFrame));
	AssertInt(7, TestCPP65Main(szLocal40000));
	AssertInt(7, TestCPP816Run(szLocal40000, false));
}


//////////////////////////////////////////////////////////////////////////
//
// A constructor that delegates to itself, directly or through another, is
// ill-formed with no diagnostic required ([class.base.init] p6): the
// compiler takes it without a word (g++ refuses it), and a program that
// doesn't call it runs.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPSpecialDelegatesToItself(void)
{
	const char*	szSource =
		"struct S\n"
		"{\n"
		"	int a;\n"
		"	S() : a(3) { }\n"
		"	S(int x) : S(x + 1) { }\n"
		"	S(char c, int x) : S(x, c) { }\n"
		"	S(int x, char c) : S(c, x) { }\n"
		"};\n"
		"int main()\n"
		"{\n"
		"	S s;\n"
		"	return s.a;\n"
		"}\n";

	AssertInt(3, TestCPP65Main(szSource));
	AssertInt(3, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// Which copies and moves the compiler leaves out, which [class.copy] p31
// leaves open: each bit of main's result is one row of special.md's copy
// elision table, set when the copies and moves counted are the table's.
// Temporaries initialising an object of their class with =, returned or
// passed are made in place (no copy); a named local or a parameter
// returned, a direct initialisation from a temporary, new T(T(1)) and a
// braced temporary T{ 1 } are moved once; static_cast<T>(T(1)) is moved
// twice.  g++ leaves out more (it gives 95).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPSpecialCopyElision(void)
{
	const char*	szSource =
		"typedef decltype(sizeof(0)) size_t;\n"
		"char gacHeap[64];\n"
		"void* operator new(size_t n) { return gacHeap; }\n"
		"void operator delete(void* p, size_t n) noexcept { }\n"
		"int giCopies = 0;\n"
		"struct T\n"
		"{\n"
		"	int v;\n"
		"	T(int a) : v(a) { }\n"
		"	T(const T& o) : v(o.v) { giCopies++; }\n"
		"	T(T&& o) : v(o.v) { giCopies++; }\n"
		"};\n"
		"T F() { return T(1); }\n"
		"T G() { return F(); }\n"
		"T H() { return { 1 }; }\n"
		"T Local() { T t(1); return t; }\n"
		"T Parameter(T t) { return t; }\n"
		"T Braced() { return T{ 1 }; }\n"
		"int Take(T t) { return t.v; }\n"
		"int Copies(int iBefore) { return giCopies - iBefore; }\n"
		"int main()\n"
		"{\n"
		"	int r = 0;\n"
		"	int n;\n"
		"	bool c = true;\n"
		"	n = giCopies; { T x = T(1); } if (Copies(n) == 0) r |= 1;\n"
		"	n = giCopies; { T x = F(); } if (Copies(n) == 0) r |= 2;\n"
		"	n = giCopies; { T x = c ? T(1) : T(2); } if (Copies(n) == 0) r |= 4;\n"
		"	n = giCopies; { T x = G(); T y = H(); } if (Copies(n) == 0) r |= 8;\n"
		"	n = giCopies; Take(T(1)); Take(F()); Take({ 1 }); Take(1); if (Copies(n) == 0) r |= 16;\n"
		"	n = giCopies; { T x = Local(); } if (Copies(n) == 1) r |= 32;\n"
		"	n = giCopies; { T x = Parameter(T(1)); } if (Copies(n) == 1) r |= 64;\n"
		"	n = giCopies; { T x(T(1)); } if (Copies(n) == 1) r |= 128;\n"
		"	n = giCopies; { T x(F()); } if (Copies(n) == 1) r |= 256;\n"
		"	n = giCopies; { T x{ T(1) }; } if (Copies(n) == 1) r |= 512;\n"
		"	n = giCopies; { T* p = new T(T(1)); delete p; } if (Copies(n) == 1) r |= 1024;\n"
		"	n = giCopies; { T x = T{ 1 }; } if (Copies(n) == 1) r |= 2048;\n"
		"	n = giCopies; { T x = Braced(); } if (Copies(n) == 1) r |= 4096;\n"
		"	n = giCopies; Take(T{ 1 }); if (Copies(n) == 1) r |= 8192;\n"
		"	n = giCopies; { T x = static_cast<T>(T(1)); } if (Copies(n) == 2) r |= 16384;\n"
		"	return r;\n"
		"}\n";

	AssertInt(32767, TestCPP65Main(szSource));
	AssertInt(32767, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// szSource compiles for pcTarget but uses a label with szClass in it that
// nothing defines.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDeclarationsAndAccessMissing(const char* szClass, const char* szSource, CCPPTarget* pcTarget)
{
	CCPP65Builder	cBuilder;
	CChars			szMissing;

	szMissing.Init();
	TestCPPDeclarationsAndAccessBuild(&cBuilder, szSource, pcTarget);
	AssertString("", cBuilder.GetErrors());
	cBuilder.GetMissingNames(&szMissing);
	AssertTrue(szMissing.Contains(szClass));
	szMissing.Kill();
	cBuilder.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A reference to an array bound to a list in braces is refused, where
// C++14 binds it to a temporary array ([dcl.init.list] p3).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDclReferenceToListRefused(void)
{
	const char*	szSource =
		"int main() { const int (&a)[2] = { 3, 4 }; return a[0]; }\n";

	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szSource, TestCPPTarget65C64(), "A number or a pointer is initialised by one value"));
	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szSource, TestCPPTargetW65C816(), "A number or a pointer is initialised by one value"));
}


//////////////////////////////////////////////////////////////////////////
//
// A constructor's arguments in braces aren't checked for narrowing, which
// C++14 refuses ([dcl.init.list] p3, p7).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDclNarrowingInArguments(void)
{
	const char*	szSource =
		"struct C { int v; C(int a) : v(a) { } C(int a, int b) : v(a + b - 2) { } };\n"
		"int Take(C c) { return c.v; }\n"
		"int main() { C c{ 2.5 }; C d = { 1, 2.5 }; return c.v * 1000 + C{ 2.5 }.v * 100 + Take({ 2.5 }) * 10 + d.v; }\n";

	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource, TestCPPTarget65C64()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource, TestCPPTargetW65C816()));
}


//////////////////////////////////////////////////////////////////////////
//
// Declarators taken that C++14 refuses: a class defined in a parameter's
// type ([dcl.fct] p9), a scoped enumerator as an array's bound, and a
// pointer to an array of an abstract class ([dcl.array] p1).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDclTakenByTheCompiler(void)
{
	const char*	szSource1 =
		"int f(struct T { int a; } t) { return t.a; }\n"
		"int main() { return 0; }\n";

	const char*	szSource2 =
		"enum class E { A, B = 3 };\n"
		"int a[E::B];\n"
		"static_assert(sizeof(a) == 3 * sizeof(int), \"bound\");\n"
		"int main() { return 0; }\n";

	const char*	szSource3 =
		"struct A { virtual void F() = 0; };\n"
		"A (*q)[2];\n"
		"int main() { return 0; }\n";

	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource1, TestCPPTarget65C64()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource1, TestCPPTargetW65C816()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource2, TestCPPTarget65C64()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource2, TestCPPTargetW65C816()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource3, TestCPPTarget65C64()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource3, TestCPPTargetW65C816()));
}


//////////////////////////////////////////////////////////////////////////
//
// A pointer or a reference to an array of unknown bound is refused, where
// C++14 takes them ([dcl.array] p3).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPDclUnknownBoundPointerRefused(void)
{
	const char*	szSource1 =
		"extern int a[];\n"
		"int (*p)[] = &a;\n"
		"int a[3];\n"
		"int main() { return 0; }\n";

	const char*	szSource2 =
		"extern int a[];\n"
		"int (&r)[] = a;\n"
		"int a[3];\n"
		"int main() { return 0; }\n";

	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szSource1, TestCPPTarget65C64(), "An array needs a size or an initialiser"));
	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szSource1, TestCPPTargetW65C816(), "An array needs a size or an initialiser"));
	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szSource2, TestCPPTarget65C64(), "An array needs a size or an initialiser"));
	AssertFalse(TestCPPDeclarationsAndAccessBuilds(szSource2, TestCPPTargetW65C816(), "An array needs a size or an initialiser"));
}


//////////////////////////////////////////////////////////////////////////
//
// A class with a member whose destructor is deleted keeps its default
// constructor, which C++14 deletes ([class.ctor] p4): new S is taken, and
// S s; fails only at link, on the member's destructor's label.
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPSpecialDeletedMemberDestructor(void)
{
	const char*	szSource1 =
		"struct M { ~M() = delete; };\n"
		"struct S { M m; };\n"
		"void* operator new(decltype(sizeof(0)) n);\n"
		"S* F() { return new S; }\n"
		"int main() { return 0; }\n";

	const char*	szSource2 =
		"struct M { ~M() = delete; };\n"
		"struct S { M m; };\n"
		"int main() { S s; return 0; }\n";

	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource1, TestCPPTarget65C64()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource1, TestCPPTargetW65C816()));
	TestCPPDeclarationsAndAccessMissing("M", szSource2, TestCPPTarget65C64());
	TestCPPDeclarationsAndAccessMissing("M", szSource2, TestCPPTargetW65C816());
}


//////////////////////////////////////////////////////////////////////////
//
// A member that is an array of scalars, and that a constructor doesn't
// name, is zeroed; any other such member is left as the memory held it
// ([class.base.init] p8 leaves both indeterminate).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPSpecialArrayMemberZeroed(void)
{
	const char*	szSource =
		"typedef decltype(sizeof(0)) size_t;\n"
		"void* operator new(size_t, void* p) noexcept { return p; }\n"
		"struct S { int a[3]; int x; S() { } };\n"
		"int main()\n"
		"{\n"
		"	alignas(S) static int gai[sizeof(S) / sizeof(int)];\n"
		"	for (size_t i = 0; i < sizeof(S) / sizeof(int); i++) gai[i] = 7;\n"
		"	S* p = new (gai) S;\n"
		"	return ((p->a[0] | p->a[1] | p->a[2]) == 0 ? 1 : 0) + (p->x == 7 ? 2 : 0);\n"
		"}\n";

	AssertInt(3, TestCPP65Main(szSource));
	AssertInt(3, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// A call's arguments are worked out last first, so of Sum(T(1), T(2)) the
// 2 is made first and destroyed last ([class.temporary] p5).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPSpecialArgumentTemporaries(void)
{
	const char*	szSource =
		"int giOrder = 0;\n"
		"struct T { int i; T(int n) : i(n) { giOrder = giOrder * 10 + n; } ~T() { giOrder = giOrder * 10 + i; } };\n"
		"int Sum(const T& a, const T& b) { return a.i + b.i; }\n"
		"int main() { Sum(T(1), T(2)); return giOrder; }\n";

	AssertInt(2112, TestCPP65Main(szSource));
	AssertInt(2112, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// Conversion functions taken that C++14 refuses: one of two equally good,
// which it calls ambiguous ([class.conv] p2), and a static one
// ([class.conv.fct] p6).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPSpecialConversionsTaken(void)
{
	const char*	szSource1 =
		"struct X { operator int() { return 1; } };\n"
		"struct Y : X { operator char() { return 1; } };\n"
		"int main() { Y y; if (y) return 1; return 0; }\n";

	const char*	szSource2 =
		"struct S { static operator int() { return 3; } };\n"
		"int main() { return 0; }\n";

	AssertInt(1, TestCPP65Main(szSource1));
	AssertInt(1, TestCPP816Run(szSource1, false));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource2, TestCPPTarget65C64()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource2, TestCPPTargetW65C816()));
}


//////////////////////////////////////////////////////////////////////////
//
// A virtual operator delete is taken, which C++14 refuses as it is static
// ([class.free] p6).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPSpecialVirtualDeleteTaken(void)
{
	const char*	szSource =
		"struct S { virtual void operator delete(void*) { } };\n"
		"int main() { return 0; }\n";

	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource, TestCPPTarget65C64()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource, TestCPPTargetW65C816()));
}


//////////////////////////////////////////////////////////////////////////
//
// A mem-initialiser's name that is both a direct base and a virtual base
// of a base is taken, which C++14 refuses as ambiguous ([class.base.init]
// p4).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPSpecialBaseNamedTwoWays(void)
{
	const char*	szSource =
		"struct A { A() { } A(int) { } };\n"
		"struct B : virtual A { };\n"
		"struct C : A, B { C() : A(1) { } };\n"
		"int main() { return 0; }\n";

	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource, TestCPPTarget65C64()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource, TestCPPTargetW65C816()));
}


//////////////////////////////////////////////////////////////////////////
//
// A constructor whose only parameter is its own class is taken, which
// C++14 refuses ([class.copy] p6).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPSpecialCopyByValueTaken(void)
{
	const char*	szSource =
		"struct S { S() { } S(S s) { } };\n"
		"int main() { return 0; }\n";

	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource, TestCPPTarget65C64()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource, TestCPPTargetW65C816()));
}


//////////////////////////////////////////////////////////////////////////
//
// A volatile member leaves a class trivially copyable, where C++14 makes
// its copy non-trivial ([class.copy] p12).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPSpecialVolatileMemberTrivial(void)
{
	const char*	szSource =
		"struct S { volatile int v; };\n"
		"static_assert(__is_trivially_copyable(S), \"volatile\");\n"
		"int main() { return 0; }\n";

	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource, TestCPPTarget65C64()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource, TestCPPTargetW65C816()));
}


//////////////////////////////////////////////////////////////////////////
//
// An inherited constructor is public though it is private in the base, and
// one deleted in the base fails at link, on its label; C++14 refuses both
// ([class.inhctor] p4).
//
//////////////////////////////////////////////////////////////////////////
static void TestCPPSpecialInheritingAccess(void)
{
	const char*	szSource1 =
		"class B { B(int) { } public: B() { } };\n"
		"struct D : B { using B::B; };\n"
		"int main() { D d(3); return 0; }\n";

	const char*	szSource2 =
		"struct B { B() { } B(int) = delete; };\n"
		"struct D : B { using B::B; };\n"
		"int main() { D d(3); return 0; }\n";

	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource1, TestCPPTarget65C64()));
	AssertTrue(TestCPPDeclarationsAndAccessBuilds(szSource1, TestCPPTargetW65C816()));
	TestCPPDeclarationsAndAccessMissing("B", szSource2, TestCPPTarget65C64());
	TestCPPDeclarationsAndAccessMissing("B", szSource2, TestCPPTargetW65C816());
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestCPPDeclarationsAndAccess(void)
{
	BeginTests();

	TestCPPDerivedBaseAttribute();
	TestCPPDerivedVirtualBaseAssignedOnce();
	TestCPPDerivedPureCallStops();
	TestCPPDclEnumValueOutside();
	TestCPPDclLinkageNotInType();
	TestCPPDclReferenceMemberSize();
	TestCPPDclNarrowingByProcessor();
	TestCPPDclLargestArray();
	TestCPPSpecialDelegatesToItself();
	TestCPPSpecialCopyElision();
	TestCPPDclReferenceToListRefused();
	TestCPPDclNarrowingInArguments();
	TestCPPDclTakenByTheCompiler();
	TestCPPDclUnknownBoundPointerRefused();
	TestCPPSpecialDeletedMemberDestructor();
	TestCPPSpecialArrayMemberZeroed();
	TestCPPSpecialArgumentTemporaries();
	TestCPPSpecialConversionsTaken();
	TestCPPSpecialVirtualDeleteTaken();
	TestCPPSpecialBaseNamedTwoWays();
	TestCPPSpecialCopyByValueTaken();
	TestCPPSpecialVolatileMemberTrivial();
	TestCPPSpecialInheritingAccess();

	TestStatistics();
}
