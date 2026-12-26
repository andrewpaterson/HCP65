#include "BaseLib/PrimitiveTypes.h"
#include "BaseLib/Chars.h"
#include "BaseLib/FileUtil.h"
#include "Assembler65Lib/Asm65Memory.h"
#include "CppCompiler65Lib/CPP65Builder.h"
#include "CppCompilerLib/CPPTarget.h"
#include "CppCompilerLib/CPPCompileOptions.h"
#include "TestLib/Assert.h"
#include "TestCPP65Context.h"
#include "TestCPPW65C816.h"


//Overloading, exceptions, templates and the support library on each processor, as the compiler's reference
//states them (overloading.md, exceptions.md, templates.md, library.md): rules no other test showed.


//The most instructions a program here runs for: they are small.
#define TEST_CPP_OVERLOADS_STEPS	2000000


//////////////////////////////////////////////////////////////////////////
//
// Builds szSource for pcTarget as the conformance cases are built: the
// start up, the program and Libc65's string routines, and, each unit
// linked only if the program uses it, Libc65's exceptions' runtime, its
// operator new and malloc.  bExceptions is the Exceptions option.
// pszErrors gets the builder's errors and the names no unit defines.
//
//////////////////////////////////////////////////////////////////////////
static bool TestCPPOverloadsBuild(CCPP65Builder* pcBuilder, const char* szSource, CCPPTarget* pcTarget, bool bExceptions, CChars* pszErrors)
{
	static const char*	aszString65C64[] = { "Libc65/string65C64.asm", NULL };
	static const char*	aszStringW65C816[] = { "Libc65/stringW65C816.asm", "Libc65/stringW65C816_16.asm", NULL };
	static const char*	aszLibrary[] = { "Libc65", "exception.cpp", "Libc65", "stdlib.cpp", "Libc65", "string.cpp", "Libc65", "ctype.cpp", "Libc65", "new.cpp", "BaseLib", "TrueMallocator.cpp", NULL };
	static const char*	aszLibraryW65C816[] = { "BaseLib", "BankMallocator.cpp", "Libc65", "stdlibW65C816.asm", NULL };	//malloc's heap by banks.
	CFileUtil			cFileUtil;
	CChars				szDirectory;
	bool				bBuilt;
	size				i;

	pcBuilder->SetTarget(pcTarget);
	pcBuilder->GetOptions()->mbExceptions = bExceptions;
	TestCPP65AddIncludeDirectories(pcBuilder);
	bBuilt = pcBuilder->AddStartUp();
	if (pcTarget == TestCPPTargetW65C816())
	{
		TestCPP65LibrariesDirectory(&szDirectory, "Libc65");
		szDirectory.Append("Libc65");
		cFileUtil.FullPath(&szDirectory);
		pcBuilder->AddMathTables(szDirectory.Text());
		szDirectory.Kill();
	}
	bBuilt &= pcBuilder->AddSource("Test.cpp", szSource);
	TestCPP65AddUnits(pcBuilder, (pcTarget == TestCPPTargetW65C816()) ? aszStringW65C816 : aszString65C64, pcTarget != TestCPPTargetW65C816());
	for (i = 0; aszLibrary[i]; i += 2)
	{
		TestCPP65LibrariesDirectory(&szDirectory, aszLibrary[i]);
		szDirectory.Append(aszLibrary[i]);
		cFileUtil.FullPath(&szDirectory);
		pcBuilder->AddUnit(aszLibrary[i], szDirectory.Text(), aszLibrary[i + 1], true);
		szDirectory.Kill();
	}
	for (i = 0; (pcTarget == TestCPPTargetW65C816()) && aszLibraryW65C816[i]; i += 2)
	{
		TestCPP65LibrariesDirectory(&szDirectory, aszLibraryW65C816[i]);
		szDirectory.Append(aszLibraryW65C816[i]);
		cFileUtil.FullPath(&szDirectory);
		pcBuilder->AddUnit(aszLibraryW65C816[i], szDirectory.Text(), aszLibraryW65C816[i + 1], true);
		szDirectory.Kill();
	}
	bBuilt &= pcBuilder->Link();

	pszErrors->Append(pcBuilder->GetErrors());
	pcBuilder->GetMissingNames(pszErrors);
	return bBuilt && pszErrors->Empty();
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a program that stopped at uiProgramCounter stopped in the start
// up's _Exit: it ended itself, as a terminate handler does, with its
// status where main's result would be.
//
//////////////////////////////////////////////////////////////////////////
static bool TestCPPOverloadsExited(CCPP65Builder* pcBuilder, uint32 uiProgramCounter)
{
	int64	lliStack;
	int64	lliRegister;
	int64	lliEnd;

	if (!pcBuilder->GetSymbol("__Exit", &lliStack) || !pcBuilder->GetSymbol("__Exit.a", &lliRegister) || !pcBuilder->GetSymbol("__ExitEnd", &lliEnd))
	{
		return false;
	}
	return ((int64)uiProgramCounter >= ((lliStack < lliRegister) ? lliStack : lliRegister)) && ((int64)uiProgramCounter <= lliEnd);
}


//////////////////////////////////////////////////////////////////////////
//
// Runs a built program from reset.  False if it doesn't stop with its
// stack where it started (or in _Exit); else *piResult is what main
// returned, or what _Exit was given.
//
//////////////////////////////////////////////////////////////////////////
static bool TestCPPOverloadsRun65C64(CCPP65Builder* pcBuilder, int32* piResult)
{
	STestCPP65Run	sRun;
	bool			bStopped;

	TestCPP65BeginBuilt(&sRun, pcBuilder);
	bStopped = (TestCPP65Run(&sRun, TEST_CPP_OVERLOADS_STEPS) < TEST_CPP_OVERLOADS_STEPS) && ((TestCPP65MPU(&sRun)->GetS() == CPP65_STACK_TOP) || (TestCPP65MPU(&sRun)->IsStopped() && TestCPPOverloadsExited(pcBuilder, TestCPP65MPU(&sRun)->GetProgramCounter())));
	*piResult = (int32)TestCPP65MPU(&sRun)->GetA();
	TestCPP65End(&sRun);
	return bStopped;
}


static bool TestCPPOverloadsRunW65C816(CCPP65Builder* pcBuilder, int32* piResult)
{
	CAsm65Memory	cMemory;
	CFastW65C816	cFast;
	bool			bStopped;

	cMemory.Init(ASM65_MEMORY_LOW_SIZE);
	cMemory.Load(pcBuilder->GetOutput());
	cMemory.InitFast65816(&cFast);
	cFast.Reset();
	bStopped = (cFast.Run(TEST_CPP_OVERLOADS_STEPS) < TEST_CPP_OVERLOADS_STEPS) && cFast.IsStopped() && (cMemory.NumBadAccesses() == 0);
	bStopped = bStopped && (((uint32)cFast.GetS() == TestCPPTargetW65C816()->GetStackTop()) || TestCPPOverloadsExited(pcBuilder, ((uint32)cFast.GetProgramBank() << 16) | cFast.GetProgramCounter()));
	*piResult = (int16)cFast.GetC();
	cFast.Kill();
	cMemory.Kill();
	return bStopped;
}


//////////////////////////////////////////////////////////////////////////
//
// Builds and runs szSource on pcTarget (TestCPPOverloadsBuild), which must
// build and stop.  Returns what main returned or _Exit was given.
//
//////////////////////////////////////////////////////////////////////////
static int32 TestCPPOverloadsRun(const char* szSource, CCPPTarget* pcTarget, bool bExceptions)
{
	CCPP65Builder	cBuilder;
	CChars			szErrors;
	int32			iResult;
	bool			bBuilt;

	cBuilder.Init();
	szErrors.Init();
	bBuilt = TestCPPOverloadsBuild(&cBuilder, szSource, pcTarget, bExceptions, &szErrors);
	AssertString("", szErrors.Text());
	iResult = -1000000;
	if (bBuilt)
	{
		AssertTrue((pcTarget == TestCPPTargetW65C816()) ? TestCPPOverloadsRunW65C816(&cBuilder, &iResult) : TestCPPOverloadsRun65C64(&cBuilder, &iResult));
	}
	szErrors.Kill();
	cBuilder.Kill();
	return iResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Compiles szSource alone for pcTarget (nothing is linked), with the
// Exceptions option if bExceptions.  Returns whether it compiled; pszErrors
// gets what was said.
//
//////////////////////////////////////////////////////////////////////////
static bool TestCPPOverloadsCompiles(const char* szSource, CCPPTarget* pcTarget, bool bExceptions, CChars* pszErrors)
{
	CCPP65Builder		cBuilder;
	CCPPCompileOptions	cOptions;
	CChars				szAssembly;
	bool				bCompiled;

	cBuilder.Init();
	TestCPP65AddIncludeDirectories(&cBuilder);
	cOptions.Init();
	cOptions.mbExceptions = bExceptions;
	szAssembly.Init();
	cBuilder.GetBuild()->SetTarget(pcTarget);
	*cBuilder.GetBuild()->GetOptions() = cOptions;
	bCompiled = cBuilder.GetBuild()->Generate("Test.cpp", szSource, false, &szAssembly, pszErrors) && pszErrors->Empty();
	TestCPP65CheckLabels(szAssembly.Text());
	szAssembly.Kill();
	cBuilder.Kill();
	return bCompiled;
}


//////////////////////////////////////////////////////////////////////////
//
// szSource is refused on both processors, and what is said has szSaid in
// it.
//
//////////////////////////////////////////////////////////////////////////
static void AssertCPPOverloadsRefused(const char* szSaid, const char* szSource, bool bExceptions)
{
	CChars	szErrors;

	szErrors.Init();
	AssertFalse(TestCPPOverloadsCompiles(szSource, TestCPPTarget65C64(), bExceptions, &szErrors));
	AssertTrue(szErrors.Contains(szSaid));
	szErrors.Kill();

	szErrors.Init();
	AssertFalse(TestCPPOverloadsCompiles(szSource, TestCPPTargetW65C816(), bExceptions, &szErrors));
	AssertTrue(szErrors.Contains(szSaid));
	szErrors.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A promotion's result depends on the size of int ([conv.prom] p1, p2), so
// with f(int), f(unsigned int), f(long) and f(unsigned long) the same call
// chooses differently on each processor ([over.ics.rank] p3): an unsigned
// short, a wchar_t and a char16_t call f(unsigned int) on the W65C816 and
// f(int) on the 65C64; a char32_t calls f(unsigned long) on the W65C816 and
// f(unsigned int) on the 65C64.  Each digit is the overload one argument
// called.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPOverloadsPromotionsByProcessor(void)
{
	static const char*	szSource =
		"int f(int) { return 1; }\n"
		"int f(unsigned int) { return 2; }\n"
		"int f(long) { return 3; }\n"
		"int f(unsigned long) { return 4; }\n"
		"int main()\n"
		"{\n"
		"\tunsigned short us = 1;\n"
		"\treturn f(us) + 10 * f(L'a') + 100 * f(u'a') + 1000 * f(U'a');\n"
		"}\n";

	AssertInt(2111, TestCPP65Main(szSource));
	AssertInt(4222, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// An operator function that isn't a member is called as a function is
// ([over.match.oper] p2), and the compiler works a call's arguments out the
// right first, as C++14 leaves it free to ([expr.call] p8): Make(2) is made
// before Make(1) for +, and Make(4) before Make(3) for an overloaded comma,
// which so doesn't keep the built-in comma's order.  Each operator is still
// given its operands in order (12 and 34).
//
//////////////////////////////////////////////////////////////////////////
void TestCPPOverloadsOperandsRightFirst(void)
{
	static const char*	szSource =
		"struct S { int v; };\n"
		"int giOrder = 0;\n"
		"S Make(int i) { giOrder = giOrder * 10 + i; S s; s.v = i; return s; }\n"
		"int operator+(S a, S b) { return a.v * 10 + b.v; }\n"
		"int operator,(S a, S b) { return a.v * 10 + b.v; }\n"
		"int main()\n"
		"{\n"
		"\tint r = Make(1) + Make(2);\n"
		"\tint o = giOrder;\n"
		"\tgiOrder = 0;\n"
		"\tint c = (Make(3), Make(4));\n"
		"\treturn (r == 12) && (c == 34) ? o * 100 + giOrder : -1;\n"
		"}\n";

	AssertInt(2143, TestCPP65Main(szSource));
	AssertInt(2143, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// A function-try-block's handler that reaches its end ([except.handle]
// p15): a destructor's handler that returns ends the exception, nothing
// catches it after, and the member destroyed before the handler ran isn't
// destroyed again (1 + 70); an int function's handler falling off returns
// 0, which C++14 leaves undefined (F(7) + 5); main's returns 0.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPExceptionsFunctionTryHandlerEnds(void)
{
	static const char*	szDestructor =
		"int g;\n"
		"struct M { ~M() { g++; } };\n"
		"struct S { M m; ~S() try { throw 7; } catch (int e) { g += e * 10; return; } };\n"
		"int main()\n"
		"{\n"
		"\ttry { { S s; } } catch (...) { return 1; }\n"
		"\treturn g;\n"
		"}\n";
	static const char*	szFunction =
		"int F(int i) try { throw i; } catch (int e) { }\n"
		"int main() { return F(7) + 5; }\n";
	static const char*	szMain =
		"int main() try { throw 7; } catch (int e) { }\n";

	AssertInt(71, TestCPPOverloadsRun(szDestructor, TestCPPTarget65C64(), true));
	AssertInt(71, TestCPPOverloadsRun(szDestructor, TestCPPTargetW65C816(), true));
	AssertInt(5, TestCPPOverloadsRun(szFunction, TestCPPTarget65C64(), true));
	AssertInt(5, TestCPPOverloadsRun(szFunction, TestCPPTargetW65C816(), true));
	AssertInt(0, TestCPPOverloadsRun(szMain, TestCPPTarget65C64(), true));
	AssertInt(0, TestCPPOverloadsRun(szMain, TestCPPTargetW65C816(), true));
}


//////////////////////////////////////////////////////////////////////////
//
// Declarations of a function must agree on its exception specification
// ([except.spec] p3, p4), and an override may allow no more than what it
// overrides (p5).  Refused: throw(int) then throw(int, double); an override
// with throw(int, double) of a throw(int) function; a destructor declared
// in its class without one (its implicit one is noexcept) and defined
// noexcept(false).  Taken: throw() and noexcept, either way round;
// noexcept(false) and none, either way round; throw(int, double) and
// throw(double, int); a throw(int) override of a throw(int, double) one.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPExceptionsSpecificationsAgree(void)
{
	static const char*	szAgree =
		"void f() throw();\n"
		"void f() noexcept {}\n"
		"void g() noexcept;\n"
		"void g() throw() {}\n"
		"void h() noexcept(false);\n"
		"void h() {}\n"
		"void k();\n"
		"void k() noexcept(false) {}\n"
		"void m() throw(int, double);\n"
		"void m() throw(double, int) {}\n"
		"struct B { virtual int F() throw(int, double) { return 1; } };\n"
		"struct D : B { int F() throw(int) { return 2; } };\n"
		"int main() { f(); g(); h(); k(); m(); D d; B* p = &d; return p->F() + 40; }\n";

	AssertCPPOverloadsRefused("different exception specification",
		"void f() throw(int);\n"
		"void f() throw(int, double) {}\n"
		"int main() { return 1; }\n", true);
	AssertCPPOverloadsRefused("allows exceptions that the virtual function it overrides doesn't",
		"struct B { virtual void f() throw(int) {} };\n"
		"struct D : B { void f() throw(int, double) {} };\n"
		"int main() { D d; return 1; }\n", true);
	AssertCPPOverloadsRefused("different exception specification",
		"struct S { ~S(); };\n"
		"S::~S() noexcept(false) {}\n"
		"int main() { return 1; }\n", true);

	AssertInt(42, TestCPPOverloadsRun(szAgree, TestCPPTarget65C64(), true));
	AssertInt(42, TestCPPOverloadsRun(szAgree, TestCPPTargetW65C816(), true));
}


//////////////////////////////////////////////////////////////////////////
//
// A handler of a pointer to a member takes a thrown nullptr, as a null
// pointer to the member ([except.handle] p3: 1).  throw 0 throws an int,
// which no handler of a pointer, of void* or of a pointer to a member takes:
// the int handler does (2).
//
//////////////////////////////////////////////////////////////////////////
void TestCPPExceptionsNullAndZeroHandlers(void)
{
	static const char*	szSource =
		"struct S { int a; };\n"
		"int main()\n"
		"{\n"
		"\tint r = 0;\n"
		"\ttry { throw nullptr; } catch (int S::* p) { r += (p == 0) ? 1 : 100; } catch (...) { r += 200; }\n"
		"\ttry { throw 0; } catch (int* p) { r += 100; } catch (void* p) { r += 100; } catch (int S::* p) { r += 100; } catch (int i) { r += 2 + i; }\n"
		"\treturn r;\n"
		"}\n";

	AssertInt(3, TestCPPOverloadsRun(szSource, TestCPPTarget65C64(), true));
	AssertInt(3, TestCPPOverloadsRun(szSource, TestCPPTargetW65C816(), true));
}


//////////////////////////////////////////////////////////////////////////
//
// An exception no handler takes calls std::terminate ([except.handle] p9),
// and whether the stack is unwound first is left to the implementation
// ([except.terminate] p2): here it is, wholly.  Inner's, Outer's and main's
// locals are destroyed, in that order, before the terminate handler ends
// the program with what they wrote (321).  g++ unwinds nothing here.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPExceptionsUnwoundBeforeTerminate(void)
{
	static const char*	szSource =
		"#include <exception>\n"
		"#include <stdlib.h>\n"
		"int g;\n"
		"struct L { int k; L(int i) : k(i) {} ~L() { g = g * 10 + k; } };\n"
		"void bye() { _Exit(g); }\n"
		"void Inner() { L c(3); throw 1; }\n"
		"void Outer() { L b(2); Inner(); }\n"
		"int main() { std::set_terminate(bye); L a(1); Outer(); return 99; }\n";

	AssertInt(321, TestCPPOverloadsRun(szSource, TestCPPTarget65C64(), true));
	AssertInt(321, TestCPPOverloadsRun(szSource, TestCPPTargetW65C816(), true));
}


//////////////////////////////////////////////////////////////////////////
//
// A function template's instance is made at the end of the unit, which is
// one of its points of instantiation ([temp.point] p1, p8): the dependent
// call Value(t) in Get<N::X>, used by Early, finds N::Value by argument
// dependent lookup though N::Value is declared after Early.  C++14 makes
// such a program ill-formed, no diagnostic required, since the point just
// after Early would find nothing; g++ gives 51 too.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPTemplatesInstanceSeesEndOfUnit(void)
{
	static const char*	szSource =
		"namespace N { struct X { int v; }; }\n"
		"template<class T> int Get(T t) { return Value(t) + 1; }\n"
		"int Early() { N::X x; x.v = 5; return Get(x); }\n"
		"namespace N { int Value(X x) { return x.v * 10; } }\n"
		"int main() { return Early(); }\n";

	AssertInt(51, TestCPP65Main(szSource));
	AssertInt(51, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// export is a reserved word that C++14's grammar doesn't use ([lex.key] p1,
// [temp] p1): an exported template is refused.  g++ only warns.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPTemplatesExportRefused(void)
{
	AssertCPPOverloadsRefused("[export]",
		"export template<class T> T F(T t) { return t; }\n"
		"int main() { return F(1); }\n", false);
}


//////////////////////////////////////////////////////////////////////////
//
// An explicit instantiation of a variable gives its type, which must be the
// instance's ([temp.explicit] p3): template long gtValue<int>; is refused.
// g++ takes it, so this isn't a clause case.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPTemplatesExplicitVariableTypeRefused(void)
{
	AssertCPPOverloadsRefused("The explicit instantiation's type isn't the variable's",
		"template<class T> T gtValue = T(3);\n"
		"template long gtValue<int>;\n"
		"int main() { return gtValue<int>; }\n", false);
}


//////////////////////////////////////////////////////////////////////////
//
// An instance declared extern template and used, with no unit making it
// ([temp.explicit] p10, p11: ill-formed, no diagnostic required), fails
// to link: SBox<int>::Get and Twice<int> are missing on both processors.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPTemplatesExternTemplateUnlinked(void)
{
	static const char*	szSource =
		"template<class T> struct SBox { T m; T Get(); };\n"
		"template<class T> T SBox<T>::Get() { return m; }\n"
		"template<class T> T Twice(T t) { return t + t; }\n"
		"extern template struct SBox<int>;\n"
		"extern template int Twice<int>(int);\n"
		"int main() { SBox<int> s; s.m = 2; return s.Get() + Twice(3); }\n";
	CCPP65Builder	cBuilder;
	CChars			szErrors;

	cBuilder.Init();
	szErrors.Init();
	AssertFalse(TestCPPOverloadsBuild(&cBuilder, szSource, TestCPPTarget65C64(), false, &szErrors));
	AssertTrue(szErrors.Contains("_SBox__T_i__Get"));
	AssertTrue(szErrors.Contains("_Twice__T_i__Fi"));
	szErrors.Kill();
	cBuilder.Kill();

	cBuilder.Init();
	szErrors.Init();
	AssertFalse(TestCPPOverloadsBuild(&cBuilder, szSource, TestCPPTargetW65C816(), false, &szErrors));
	AssertTrue(szErrors.Contains("_SBox__T_i__Get"));
	AssertTrue(szErrors.Contains("_Twice__T_i__Fi"));
	szErrors.Kill();
	cBuilder.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The new handler ([new.handler], [set.new.handler], [get.new.handler]):
// set_new_handler returns the one before, null at first (1), and
// get_new_handler gives the one set (2).  operator new calls the handler
// while malloc has nothing ([new.delete.single] p4): one that sets the
// handler to null on its third call is called three times, then, built
// without exceptions, operator new returns null (4), which C++14 doesn't
// allow (p3), and the handler is null (8).  Allocating 32KB blocks runs out
// after more than one (1000).
//
//////////////////////////////////////////////////////////////////////////
void TestCPPLibraryNewHandler(void)
{
	static const char*	szSource =
		"#include <new>\n"
		"int giCalls = 0;\n"
		"void Handler() { giCalls++; if (giCalls == 3) { std::set_new_handler(0); } }\n"
		"int main()\n"
		"{\n"
		"\tstd::new_handler pOld = std::set_new_handler(Handler);\n"
		"\tint r = (pOld == 0) ? 1 : 0;\n"
		"\tr += (std::get_new_handler() == Handler) ? 2 : 0;\n"
		"\tvoid* p = (void*)1;\n"
		"\tint i;\n"
		"\tfor (i = 0; (i < 1000) && p; i++) { p = ::operator new((size_t)0x7FF0); }\n"
		"\tr += (p == 0) ? 4 : 0;\n"
		"\tr += (std::get_new_handler() == 0) ? 8 : 0;\n"
		"\treturn r + giCalls * 100 + ((i > 1) ? 1000 : 0);\n"
		"}\n";

	AssertInt(1315, TestCPPOverloadsRun(szSource, TestCPPTarget65C64(), false));
	AssertInt(1315, TestCPPOverloadsRun(szSource, TestCPPTargetW65C816(), false));
}


//////////////////////////////////////////////////////////////////////////
//
// What each library exception's what() gives, left to the implementation
// ([exception] p7, [bad.exception] p5, [bad.alloc] p5, [new.badlength] p3,
// [bad.cast] p3, [bad.typeid] p3): "std::" and the class's name.  A bit
// for each.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPLibraryWhatStrings(void)
{
	static const char*	szSource =
		"#include <new>\n"
		"#include <typeinfo>\n"
		"#include <exception>\n"
		"#include <string.h>\n"
		"int main()\n"
		"{\n"
		"\tint r = 0;\n"
		"\tif (strcmp(std::exception().what(), \"std::exception\") == 0) r |= 1;\n"
		"\tif (strcmp(std::bad_exception().what(), \"std::bad_exception\") == 0) r |= 2;\n"
		"\tif (strcmp(std::bad_alloc().what(), \"std::bad_alloc\") == 0) r |= 4;\n"
		"\tif (strcmp(std::bad_array_new_length().what(), \"std::bad_array_new_length\") == 0) r |= 8;\n"
		"\tif (strcmp(std::bad_cast().what(), \"std::bad_cast\") == 0) r |= 16;\n"
		"\tif (strcmp(std::bad_typeid().what(), \"std::bad_typeid\") == 0) r |= 32;\n"
		"\treturn r;\n"
		"}\n";

	AssertInt(63, TestCPPOverloadsRun(szSource, TestCPPTarget65C64(), true));
	AssertInt(63, TestCPPOverloadsRun(szSource, TestCPPTargetW65C816(), true));
}


//////////////////////////////////////////////////////////////////////////
//
// A program that replaces only the unsized operator delete has replaced
// the sized one too ([new.delete.single] p16, [replacement.functions] p3):
// Libc65's sized form calls the unsized one, and isn't inlined, weak as
// it is, so delete p and ::operator delete(p, sizeof(int)) both reach the
// program's.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPLibrarySizedDeleteReplaced(void)
{
	static const char*	szSource =
		"#include <new>\n"
		"#include <stdlib.h>\n"
		"int giCalls = 0;\n"
		"void operator delete(void* p) noexcept { giCalls++; free(p); }\n"
		"int main()\n"
		"{\n"
		"\tint* p = new int(1);\n"
		"\tdelete p;\n"
		"\tint* q = new int(2);\n"
		"\t::operator delete(q, sizeof(int));\n"
		"\treturn giCalls;\n"
		"}\n";

	AssertInt(2, TestCPPOverloadsRun(szSource, TestCPPTarget65C64(), false));
	AssertInt(2, TestCPPOverloadsRun(szSource, TestCPPTargetW65C816(), false));
}


//////////////////////////////////////////////////////////////////////////
//
// The sized operator delete is declared in every file ([basic.stc.dynamic]
// p2): one that doesn't include <new> calls it too, Libc65's, which calls
// the program's unsized one: for an object, an array, an object deleted
// through a base, and ::delete of one.  delete of null calls neither.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPLibrarySizedDeleteUndeclared(void)
{
	static const char*	szSource =
		"#include <stdlib.h>\n"
		"int giCalls = 0;\n"
		"struct B { int b; virtual ~B() { } };\n"
		"struct D : B { long d[3]; };\n"
		"void operator delete(void* p) noexcept { giCalls++; free(p); }\n"
		"void operator delete[](void* p) noexcept { giCalls += 10; free(p); }\n"
		"int main()\n"
		"{\n"
		"\tint* p = new int(1);\n"
		"\tdelete p;\n"
		"\tint* q = new int[5];\n"
		"\tdelete[] q;\n"
		"\tB* b = new D;\n"
		"\tdelete b;\n"
		"\tb = new D;\n"
		"\t::delete b;\n"
		"\tp = 0;\n"
		"\tdelete p;\n"
		"\tdelete[] p;\n"
		"\treturn giCalls;\n"
		"}\n";

	AssertInt(13, TestCPPOverloadsRun(szSource, TestCPPTarget65C64(), false));
	AssertInt(13, TestCPPOverloadsRun(szSource, TestCPPTargetW65C816(), false));
	AssertInt(13, TestCPPOverloadsRun(szSource, TestCPPTarget65C64(), true));
	AssertInt(13, TestCPPOverloadsRun(szSource, TestCPPTargetW65C816(), true));
}


//////////////////////////////////////////////////////////////////////////
//
// The global operator delete that takes a size is the one called for every
// complete type, and is given the size that was allocated ([expr.delete]
// p10, p11): of an array of ints, of doubles, of a class without a
// destructor, of arrays, and of a class with an operator delete[] of its
// own that ::delete[] passes over; and of an object ::delete finds through
// a base, whichever base it is, whose size its type info says.  g++ keeps
// no count for the first arrays, and gives ::delete the pointer's class's
// size, so this isn't a clause case.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPSizedDeleteAlways(void)
{
	static const char*	szSource =
		"typedef decltype(sizeof(0)) size_t;\n"
		"char gacHeap[512];\n"
		"size_t guiNew = 0;\n"
		"void* gpFreed = 0;\n"
		"size_t guiFreed = 0;\n"
		"int giPlain = 0;\n"
		"void* operator new(size_t n) { guiNew = n; return gacHeap; }\n"
		"void* operator new[](size_t n) { guiNew = n; return gacHeap; }\n"
		"void operator delete(void* p) noexcept { giPlain++; }\n"
		"void operator delete[](void* p) noexcept { giPlain++; }\n"
		"void operator delete(void* p, size_t n) noexcept { gpFreed = p; guiFreed = n; }\n"
		"void operator delete[](void* p, size_t n) noexcept { gpFreed = p; guiFreed = n; }\n"
		"struct P { char c[3]; };\n"
		"struct O { int o; static void operator delete[](void* p) { giPlain += 100; } };\n"
		"struct A { int a; virtual ~A() { } };\n"
		"struct B { int b; virtual ~B() { } };\n"
		"struct V { int v; virtual ~V() { } };\n"
		"struct D : A, B, virtual V { long d[70]; };\n"
		"bool Freed() { bool b = gpFreed == gacHeap && guiFreed == guiNew && giPlain == 0; gpFreed = 0; guiFreed = 0; return b; }\n"
		"int main()\n"
		"{\n"
		"\tint r = 0;\n"
		"\tvolatile int n = 5;\n"
		"\tint* i = new int[n];\n"
		"\tdelete[] i;\n"
		"\tif (Freed()) r += 1;\n"
		"\tdouble* d = new double[n];\n"
		"\td[4] = 1.5;\n"
		"\tdelete[] d;\n"
		"\tif (Freed()) r += 2;\n"
		"\tP* p = new P[n];\n"
		"\tdelete[] p;\n"
		"\tif (Freed()) r += 4;\n"
		"\tint (*m)[3] = new int[n][3];\n"
		"\tdelete[] m;\n"
		"\tif (Freed()) r += 8;\n"
		"\tO* o = ::new O[n];\n"
		"\t::delete[] o;\n"
		"\tif (Freed()) r += 16;\n"
		"\tA* a = new D;\n"
		"\t::delete a;\n"
		"\tif (Freed()) r += 32;\n"
		"\tB* b = new D;\n"
		"\t::delete b;\n"
		"\tif (Freed()) r += 64;\n"
		"\tV* v = new D;\n"
		"\t::delete v;\n"
		"\tif (Freed() && guiNew == sizeof(D) && sizeof(D) > 256) r += 128;\n"
		"\treturn r;\n"
		"}\n";

	AssertInt(255, TestCPP65Main(szSource));
	AssertInt(255, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// A new whose object's constructor throws gives the memory back as delete
// would ([expr.new] p20): to the global operator delete that takes a size,
// with the size asked for, for an object and for an array; and to the
// class's own operator delete though the memory was the global operator
// new's.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPSizedDeleteWhenNewThrows(void)
{
	static const char*	szSource =
		"#include <stdlib.h>\n"
		"size_t guiNew = 0;\n"
		"size_t guiFreed = 0;\n"
		"int giOwn = 0;\n"
		"void* operator new(size_t n) { guiNew = n; return malloc(n); }\n"
		"void* operator new[](size_t n) { guiNew = n; return malloc(n); }\n"
		"void operator delete(void* p, size_t n) noexcept { guiFreed = n; free(p); }\n"
		"void operator delete[](void* p, size_t n) noexcept { guiFreed = n; free(p); }\n"
		"int giMade = 0;\n"
		"struct S { long l; S() { if (++giMade == 3) throw 1; } };\n"
		"struct O { int o; O() { throw 2; } static void operator delete(void* p) { giOwn++; free(p); } };\n"
		"int main()\n"
		"{\n"
		"\tint r = 0;\n"
		"\tgiMade = 2;\n"
		"\ttry { new S; } catch (int i) { if (guiNew == sizeof(S) && guiFreed == guiNew) r += i; }\n"
		"\tgiMade = 0;\n"
		"\ttry { new S[5]; } catch (int i) { if (guiNew > 5 * sizeof(S) && guiFreed == guiNew) r += 2 * i; }\n"
		"\tguiFreed = 0;\n"
		"\ttry { new O; } catch (int i) { if (giOwn == 1 && guiFreed == 0) r += 2 * i; }\n"
		"\treturn r;\n"
		"}\n";

	AssertInt(7, TestCPPOverloadsRun(szSource, TestCPPTarget65C64(), true));
	AssertInt(7, TestCPPOverloadsRun(szSource, TestCPPTargetW65C816(), true));
}


//////////////////////////////////////////////////////////////////////////
//
// What Libc65 lacks is refused: type_info's hash_code() ([type.info] p7),
// a member its <typeinfo> doesn't declare; <memory> and <csetjmp>, files
// that can't be found; and std::atomic of a 3 byte class, whose load is
// refused where it is used (Libc65's atomics are of 1, 2, 4 and 8 bytes).
// C++14 takes each.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPLibraryMissingRefused(void)
{
	AssertCPPOverloadsRefused("no member function of that name",
		"#include <typeinfo>\n"
		"int main() { return typeid(int).hash_code() != 0; }\n", false);
	AssertCPPOverloadsRefused("<memory>",
		"#include <memory>\n"
		"int main() { return 0; }\n", false);
	AssertCPPOverloadsRefused("<csetjmp>",
		"#include <csetjmp>\n"
		"int main() { return 0; }\n", false);
	AssertCPPOverloadsRefused("__AtomicAccess",
		"#include <atomic>\n"
		"struct T3 { char a[3]; };\n"
		"int main() { std::atomic<T3> a; T3 t = a.load(); return t.a[0]; }\n", false);
}


//////////////////////////////////////////////////////////////////////////
//
// <cstddef>'s max_align_t is 8 bytes on both processors, aligned to 1 on
// the W65C816 and to 4 on the 65C64 ([support.types] p8); <cstdarg>'s
// va_list is 4 bytes on both.  Size * 100 + alignment * 10 + va_list's size.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPLibraryAlignAndVaList(void)
{
	static const char*	szSource =
		"#include <cstddef>\n"
		"#include <cstdarg>\n"
		"int main() { return (int)sizeof(std::max_align_t) * 100 + (int)alignof(std::max_align_t) * 10 + (int)sizeof(va_list); }\n";

	AssertInt(844, TestCPP65Main(szSource));
	AssertInt(814, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// szSource compiles for pcTarget with no error.
//
//////////////////////////////////////////////////////////////////////////
static void AssertCPPOverloadsTaken(const char* szSource, CCPPTarget* pcTarget)
{
	CChars	szErrors;

	szErrors.Init();
	AssertTrue(TestCPPOverloadsCompiles(szSource, pcTarget, false, &szErrors));
	AssertString("", szErrors.Text());
	szErrors.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A call through & of an overloaded name is refused, where C++14 resolves
// it as a call of the name ([over.match.call] p2); one through parentheses
// alone is taken.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPOverloadsAddressOfCall(void)
{
	const char*	szSource1 =
		"int f(int) { return 1; }\n"
		"int f(long) { return 2; }\n"
		"int main() { return (f)(1); }\n";

	const char*	szSource2 =
		"int f(int) { return 1; }\n"
		"int f(long) { return 2; }\n"
		"int main() { return (&f)(1L); }\n";

	AssertCPPOverloadsTaken(szSource1, TestCPPTarget65C64());
	AssertCPPOverloadsTaken(szSource1, TestCPPTargetW65C816());
	AssertCPPOverloadsRefused("The address of an overloaded function needs the type of the function it is for", szSource2, false);
}


//////////////////////////////////////////////////////////////////////////
//
// const S& s{ 5, 6 } calls an explicit constructor, as a direct
// initialisation, as Clang has it; g++ refuses it.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPOverloadsExplicitListConstReference(void)
{
	const char*	szSource =
		"struct S { int v; explicit S(int a, int b) : v(a + b) { } };\n"
		"int main() { const S& s{ 5, 6 }; return s.v; }\n";

	AssertInt(11, TestCPP65Main(szSource));
	AssertInt(11, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// A reference to a function bound to what two conversion functions give,
// an lvalue reference and an rvalue one, is refused as ambiguous; C++14
// takes the one of the same kind ([over.match.best] p1).
//
//////////////////////////////////////////////////////////////////////////
void TestCPPOverloadsFunctionReferenceKinds(void)
{
	const char*	szSource =
		"typedef void F();\n"
		"void g() { }\n"
		"struct C { operator F&() { return g; } operator F&&() { return g; } };\n"
		"int main() { C c; void (&r)() = c; r(); return 0; }\n";

	AssertCPPOverloadsRefused("The conversion is ambiguous", szSource, false);
}


//////////////////////////////////////////////////////////////////////////
//
// f() of a function found by two declarations that each give its default
// argument uses the default, where C++14 makes the call ill-formed
// ([over.match.best] p3).
//
//////////////////////////////////////////////////////////////////////////
void TestCPPOverloadsRepeatedDefault(void)
{
	const char*	szSource =
		"namespace A { extern \"C\" int f(int = 5); }\n"
		"namespace B { extern \"C\" int f(int = 5); }\n"
		"using A::f;\n"
		"using B::f;\n"
		"extern \"C\" int f(int i) { return i; }\n"
		"int main() { return f(); }\n";

	AssertInt(5, TestCPP65Main(szSource));
	AssertInt(5, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// User-defined conversions by different functions are told apart by what
// each result still needs, where C++14 finds the calls ambiguous
// ([over.ics.rank] p3).
//
//////////////////////////////////////////////////////////////////////////
void TestCPPOverloadsConversionFunctionRanks(void)
{
	const char*	szSource =
		"struct S { operator int() { return 1; } operator char*() { return 0; } };\n"
		"int f(const char*) { return 1; }\n"
		"int f(long) { return 2; }\n"
		"struct R { operator int() { return 1; } };\n"
		"struct T { T(R) { } };\n"
		"int g(T) { return 2; }\n"
		"int g(double) { return 3; }\n"
		"int main() { S s; R r; return f(s) * 10 + g(r); }\n";

	AssertInt(12, TestCPP65Main(szSource));
	AssertInt(12, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// Literal operators taken that C++14 refuses ([over.literal] p2, p3, p5,
// p6): one with a default argument, a class's member, one with C linkage,
// and templates with parameters or whose parameter isn't a pack of char.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPOverloadsLiteralOperatorForms(void)
{
	const char*	szSource1 =
		"int operator\"\" _a(unsigned long long u = 3) { return (int)u; }\n"
		"int main() { return 1_a; }\n";

	const char*	szSource2 =
		"struct S { int operator\"\" _b(unsigned long long u) { return (int)u; } };\n"
		"int main() { return 0; }\n";

	const char*	szSource3 =
		"extern \"C\" int operator\"\" _c(unsigned long long u) { return (int)u; }\n"
		"int main() { return 1_c; }\n";

	const char*	szSource4 =
		"template<char... C> int operator\"\" _d(const char*) { return 1; }\n"
		"int main() { return 0; }\n";

	const char*	szSource5 =
		"template<class T> int operator\"\" _e() { return 1; }\n"
		"int main() { return 0; }\n";

	AssertCPPOverloadsTaken(szSource1, TestCPPTarget65C64());
	AssertCPPOverloadsTaken(szSource1, TestCPPTargetW65C816());
	AssertCPPOverloadsTaken(szSource2, TestCPPTarget65C64());
	AssertCPPOverloadsTaken(szSource2, TestCPPTargetW65C816());
	AssertCPPOverloadsTaken(szSource3, TestCPPTarget65C64());
	AssertCPPOverloadsTaken(szSource3, TestCPPTargetW65C816());
	AssertCPPOverloadsTaken(szSource4, TestCPPTarget65C64());
	AssertCPPOverloadsTaken(szSource4, TestCPPTargetW65C816());
	AssertCPPOverloadsTaken(szSource5, TestCPPTarget65C64());
	AssertCPPOverloadsTaken(szSource5, TestCPPTargetW65C816());
}


//////////////////////////////////////////////////////////////////////////
//
// For a call with one argument f(T) is chosen over f(T, U...), where C++14
// finds the two ambiguous ([temp.deduct.partial] p11).
//
//////////////////////////////////////////////////////////////////////////
void TestCPPTemplatesPackOrderingTaken(void)
{
	const char*	szSource =
		"template<class T> int f(T*) { return 1; }\n"
		"template<class T, class... U> int f(T*, U...) { return 2; }\n"
		"int main() { int i = 0; return f(&i); }\n";

	AssertInt(1, TestCPP65Main(szSource));
	AssertInt(1, TestCPP816Run(szSource, false));
}


//////////////////////////////////////////////////////////////////////////
//
// A member type of a partial specialisation whose name the class template
// declares as a value is taken as the value where it is named without
// typename and a value could be.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPTemplatesPartialMemberType(void)
{
	const char*	szSource1 =
		"template<class T> struct C { static const int X = 1; };\n"
		"template<class T> struct C<T*> { struct X { int v; }; };\n"
		"int main() { C<int*>::X * p; return 0; }\n";

	const char*	szSource2 =
		"template<class T> struct C { static const int X = 1; };\n"
		"template<class T> struct C<T*> { struct X { int v; }; };\n"
		"int main() { return sizeof(C<int*>::X); }\n";

	const char*	szSource3 =
		"template<class T> struct C { static const int X = 1; };\n"
		"template<class T> struct C<T*> { struct X { int v; }; };\n"
		"int main() { typename C<int*>::X * p = 0; return p != 0; }\n";

	AssertCPPOverloadsRefused("A member that isn't static is used without an object", szSource1, false);
	AssertCPPOverloadsRefused("A member that isn't static is used without an object", szSource2, false);
	AssertCPPOverloadsTaken(szSource3, TestCPPTarget65C64());
	AssertCPPOverloadsTaken(szSource3, TestCPPTargetW65C816());
}


//////////////////////////////////////////////////////////////////////////
//
// alignas(T...) of a pack of types and alignas(N...) of values are
// refused; C++14 takes both ([temp.variadic] p4).  The first is missed, and
// changes nothing, when the class is first used in a static_assert.
//
//////////////////////////////////////////////////////////////////////////
void TestCPPTemplatesAlignasPacks(void)
{
	const char*	szSource1 =
		"template<class... T> struct alignas(T...) A { char c; };\n"
		"static_assert(alignof(A<long, char>) == 1, \"types\");\n"
		"int main() { return 0; }\n";

	const char*	szUsed =
		"template<class... T> struct alignas(T...) A { char c; };\n"
		"A<long, char> ga;\n"
		"int main() { return 0; }\n";

	const char*	szSource2 =
		"template<int... N> struct alignas(N...) A { char c; };\n"
		"int main() { return sizeof(A<4, 8>); }\n";

	AssertCPPOverloadsTaken(szSource1, TestCPPTarget65C64());
	AssertCPPOverloadsTaken(szSource1, TestCPPTargetW65C816());
	AssertCPPOverloadsRefused("A template parameter used outside an instantiation", szUsed, false);
	AssertCPPOverloadsRefused("Expected ')'", szSource2, false);
}


//////////////////////////////////////////////////////////////////////////
//
// aligned_storage takes every power of two as its alignment
// ([meta.trans.other]).
//
//////////////////////////////////////////////////////////////////////////
void TestCPPLibraryAlignedStorage(void)
{
	const char*	szSource =
		"#include <type_traits>\n"
		"static_assert(alignof(std::aligned_storage<4, 32>::type) == 32, \"32\");\n"
		"static_assert(alignof(std::aligned_storage<4, 256>::type) == 256, \"256\");\n"
		"int main() { return 0; }\n";

	AssertCPPOverloadsTaken(szSource, TestCPPTarget65C64());
	AssertCPPOverloadsTaken(szSource, TestCPPTargetW65C816());
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestCPPOverloadsAndTemplates(void)
{
	BeginTests();

	TestCPPOverloadsPromotionsByProcessor();
	TestCPPOverloadsOperandsRightFirst();
	TestCPPExceptionsFunctionTryHandlerEnds();
	TestCPPExceptionsSpecificationsAgree();
	TestCPPExceptionsNullAndZeroHandlers();
	TestCPPExceptionsUnwoundBeforeTerminate();
	TestCPPTemplatesInstanceSeesEndOfUnit();
	TestCPPTemplatesExportRefused();
	TestCPPTemplatesExternTemplateUnlinked();
	TestCPPTemplatesExplicitVariableTypeRefused();
	TestCPPLibraryNewHandler();
	TestCPPLibraryWhatStrings();
	TestCPPLibrarySizedDeleteReplaced();
	TestCPPLibrarySizedDeleteUndeclared();
	TestCPPSizedDeleteAlways();
	TestCPPSizedDeleteWhenNewThrows();
	TestCPPLibraryMissingRefused();
	TestCPPLibraryAlignAndVaList();
	TestCPPOverloadsAddressOfCall();
	TestCPPOverloadsExplicitListConstReference();
	TestCPPOverloadsFunctionReferenceKinds();
	TestCPPOverloadsRepeatedDefault();
	TestCPPOverloadsConversionFunctionRanks();
	TestCPPOverloadsLiteralOperatorForms();
	TestCPPTemplatesPackOrderingTaken();
	TestCPPTemplatesPartialMemberType();
	TestCPPTemplatesAlignasPacks();
	TestCPPLibraryAlignedStorage();

	TestStatistics();
}
