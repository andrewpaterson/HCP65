#include "BaseLib/TypeNames.h"
#include "BaseLib/TypeConverter.h"
#include "CppCompilerLib/Config.h"
#include "CppCompilerLib/CPPPreprocessor.h"
#include "CppCompilerLib/TranslationUnit.h"
#include "CppCompilerLib/CPPCompileOptions.h"
#include "CppCompilerLib/IRParser.h"
#include "CppCompilerLib/IRPrinter.h"
#include "CppCompilerLib/IRVerifier.h"
#include "CppCompilerLib/IRInterpreter.h"
#include "CppCompilerLib/IROptimiser.h"
#include "CppCompiler65Lib/IRW65C816Costs.h"
#include "CppCompiler65Lib/CPPTarget65C64.h"
#include "CppCompiler65Lib/CPPTargetW65C816.h"
#include "TestLib/Assert.h"


//What the 65 targets tell the front end and the IR, and the IR optimiser with the W65C816's costs: the 65's part of
//CommonLibraries' TestIR and TestPreprocessor.  The optimiser's helper is TestIR's (AssertIROptimisedOptions).


#define IR_TEST_INDEXED_ADDRESSES	0x01	//SetIndexedAddresses (the 65C64's [R1 + R2]).
#define IR_TEST_LIBRARY				0x02	//SetLibraryInt(i16): loops made memset and memmove calls.
#define IR_TEST_NARROW_MULTIPLIES	0x04	//NarrowMultiplies is in the pipeline (the W65C816's).
#define IR_TEST_NARROW_COUNTERS		0x08	//NarrowCounters is (the W65C816's).
#define IR_TEST_BIASED_INDICES		0x10	//MergeAddressPhis and BiasSignedIndices are (the W65C816's [p],Y).
#define IR_TEST_CONSTANT_DIVISIONS	0x20	//ConstantDivisions is (the W65C816's, whose divides are calls).
#define IR_TEST_DIVIDE_REMAINDERS	0x40	//SetDivideRemainders of the 65C64's divides (unsigned, 8 to 32 bits).
#define IR_TEST_COUNTER_DIVISIONS	0x80	//ReduceDivisions is (the W65C816's).
#define IR_TEST_DIVISION_COSTS		0x100	//SetDivisionCosts of the W65C816's: a reciprocal only where it costs less than the divide.


//////////////////////////////////////////////////////////////////////////
//
// szText, optimised with the IR_TEST_ options in uiOptions, must verify and
// print as szExpected.
//
//////////////////////////////////////////////////////////////////////////
static void AssertIROptimisedOptions(const char* szExpected, const char* szText, uint32 uiOptions)
{
	CIRModule		cModule;
	CCPPErrors		cErrors;
	CIRParser		cParser;
	CIRVerifier		cVerifier;
	CIROptimiser	cOptimiser;
	CIRPrinter		cPrinter;
	CChars			szPrinted;
	size			ui;
	size			uj;
	size			uk;
	CIRBlock*		pcBlock;
	bool			bSources;
	CIRW65C816DivisionCosts	cDivisionCosts;

	//Every instruction parsed is from line 7: the ones optimising makes must have a line too (7, or 0 for none).
	cModule.Init();
	cErrors.Init();
	cParser.Init(&cModule, &cErrors);
	cModule.muiSource = 7;
	AssertTrue(cParser.Parse(szText));
	cModule.muiSource = 0;
	cParser.Kill();
	cOptimiser.Init(&cModule);
	cOptimiser.SetIndexedAddresses((uiOptions & IR_TEST_INDEXED_ADDRESSES) != 0);

	//The standard pipeline, without the passes a target chooses that the test doesn't ask for.
	if (!(uiOptions & IR_TEST_NARROW_MULTIPLIES))
	{
		cOptimiser.GetPipeline()->Remove(IRP_NarrowMultiplies);
	}
	if (!(uiOptions & IR_TEST_NARROW_COUNTERS))
	{
		cOptimiser.GetPipeline()->Remove(IRP_NarrowCounters);
	}
	if (!(uiOptions & IR_TEST_COUNTER_DIVISIONS))
	{
		cOptimiser.GetPipeline()->Remove(IRP_ReduceDivisions);
	}
	if (!(uiOptions & IR_TEST_CONSTANT_DIVISIONS))
	{
		cOptimiser.GetPipeline()->Remove(IRP_ConstantDivisions);
	}
	if (!(uiOptions & IR_TEST_BIASED_INDICES))
	{
		cOptimiser.GetPipeline()->Remove(IRP_MergeAddressPhis);
		cOptimiser.GetPipeline()->Remove(IRP_BiasSignedIndices);
	}
	if (!(uiOptions & IR_TEST_CONSTANT_DIVISIONS))
	{
		cOptimiser.GetPipeline()->Remove(IRP_DivisibilityTests);
		cOptimiser.GetPipeline()->Remove(IRP_ConstantDivisions);
		if (!(uiOptions & IR_TEST_DIVIDE_REMAINDERS))
		{
			cOptimiser.GetPipeline()->Remove(IRP_ShareDivisions);
		}
	}
	if (uiOptions & IR_TEST_DIVIDE_REMAINDERS)
	{
		cOptimiser.SetDivideRemainders(IR_DIVIDE_REMAINDERS_8 | IR_DIVIDE_REMAINDERS_16 | IR_DIVIDE_REMAINDERS_32);
	}
	if (uiOptions & IR_TEST_LIBRARY)
	{
		cOptimiser.SetLibraryInt(IRType(IRTK_I16));
	}
	if (uiOptions & IR_TEST_DIVISION_COSTS)
	{
		cOptimiser.SetDivisionCosts(&cDivisionCosts);
	}
	for (ui = 0; ui < cModule.NumFunctions(); ui++)
	{
		cOptimiser.Optimise(cModule.GetFunction(ui));
	}
	cOptimiser.Kill();
	bSources = true;
	for (ui = 0; ui < cModule.NumFunctions(); ui++)
	{
		for (uj = 0; uj < cModule.GetFunction(ui)->NumBlocks(); uj++)
		{
			pcBlock = cModule.GetFunction(ui)->GetBlock(uj);
			for (uk = 0; uk < pcBlock->masInstructions.NumElements(); uk++)
			{
				bSources &= (pcBlock->masInstructions.Get(uk)->uiSource == 0) || (pcBlock->masInstructions.Get(uk)->uiSource == 7);
			}
		}
	}
	AssertTrue(bSources);
	cVerifier.Init(&cModule, &cErrors);
	AssertTrue(cVerifier.Verify());
	cVerifier.Kill();
	AssertString("", cErrors.Text());
	szPrinted.Init();
	cPrinter.Init(&cModule, &szPrinted);
	cPrinter.PrintModule();
	cPrinter.Kill();
	AssertString(szExpected, szPrinted.Text());
	szPrinted.Kill();
	cErrors.Kill();
	cModule.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// Runs @Test of szText (one function of one or two integer arguments) with
// every a from 0 to lliMostA and b from 0 to lliMostB, and asserts that it
// returns what plliExpected says for them.  The interpreter's pointers are
// of 4 bytes (its arguments are stored).
//
//////////////////////////////////////////////////////////////////////////
static void AssertIRForEvery(const char* szText, int64 lliMostA, int64 lliMostB, int64 (*plliExpected)(int64 a, int64 b))
{
	CIRModule		cModule;
	CCPPErrors		cErrors;
	CIRParser		cParser;
	CIRVerifier		cVerifier;
	CIRInterpreter	cInterpreter;
	CIRFunction*	pcFunction;
	SIRValue		asArguments[2];
	SIRValue		sResult;
	CChars			szModule;
	int64			a;
	int64			b;
	int64			lliWrong;
	int				iSymbol;
	size			uiArguments;

	cModule.Init();
	cErrors.Init();
	cParser.Init(&cModule, &cErrors);
	szModule.Init("space default 4\n\n");
	szModule.Append(szText);
	AssertTrue(cParser.Parse(szModule.Text()));
	szModule.Kill();
	cParser.Kill();
	cVerifier.Init(&cModule, &cErrors);
	AssertTrue(cVerifier.Verify());
	cVerifier.Kill();
	AssertString("", cErrors.Text());
	cErrors.Kill();
	iSymbol = cModule.FindSymbol("Test");
	pcFunction = (iSymbol >= 0) ? cModule.FindFunction((uint32)iSymbol) : NULL;
	AssertNotNull(pcFunction);
	if (pcFunction)
	{
		uiArguments = pcFunction->masParameters.NumElements();
		lliWrong = -1;
		cInterpreter.Init();
		cInterpreter.SetLimits(IR_INTERPRETER_STEPS, IR_INTERPRETER_DEPTH);
		for (a = 0; (lliWrong < 0) && (a <= lliMostA); a++)
		{
			for (b = 0; (lliWrong < 0) && (b <= lliMostB); b++)
			{
				asArguments[0].Set(IRTruncate(pcFunction->TypeOf(*pcFunction->masParameters.Get(0)), (uint64)a));
				if (uiArguments > 1)
				{
					asArguments[1].Set(IRTruncate(pcFunction->TypeOf(*pcFunction->masParameters.Get(1)), (uint64)b));
				}
				if (!cInterpreter.Call(&cModule, pcFunction, asArguments, uiArguments, &sResult) ||
					(IRTruncate(pcFunction->msReturnType, sResult.ulliBits) != IRTruncate(pcFunction->msReturnType, (uint64)plliExpected(a, b))))
				{
					lliWrong = a * 0x10000 + b;
				}
			}
		}
		cInterpreter.Kill();
		AssertLong(-1, lliWrong);
	}
	cModule.Kill();
}


static int64 TestIRByteProductOver255(int64 a, int64 b)
{
	return (a * b + 127) / 255;
}


static int64 TestIRWordRemainder255(int64 a, int64)
{
	return a % 255;
}


static int64 TestIRWordQuotientAndRemainder255Masked(int64 a, int64)
{
	a &= 65279;
	return a / 255 + a % 255;
}


//////////////////////////////////////////////////////////////////////////
//
// ConstantDivisions with the W65C816's costs: x / 255 of an x of at most
// 65279 is (x + (x >> 8) + 1) >> 8 in 16 bits, cheaper than the reciprocal
// (a 32 bit multiply by 32897) or the divide.  A byte times a byte, and
// 127, over 255 (a 32 bit x, truncated and extended back, then all of it
// narrowed); x % 255 of a 16 bit x as x less q * 255 (an i16 x has a
// signed range, so at most 32767); x / 255 and x % 255 of one x share q.
// Each is run for every x of its range.  An x that may be 65280 is not
// one: the sum would need a seventeenth bit.  Without the costs (the
// 65C64) it is never written.
//
//////////////////////////////////////////////////////////////////////////
void TestIROptimiserAddShiftDivisions(void)
{
	const char*	szProduct;
	const char*	szRemainder;
	const char*	szBoth;

	szProduct =
		"function i32 @Test(i32 %a, i32 %b)\n"
		"{\n"
		"entry:\n"
		"\t%0 = trunc i32 %a to i16\n"
		"\t%1 = and i16 %0, 255\n"
		"\t%2 = trunc i32 %b to i16\n"
		"\t%3 = and i16 %2, 255\n"
		"\t%4 = mul i16 %1, %3\n"
		"\t%5 = add i16 %4, 127\n"
		"\t%6 = lshr i16 %5, 8\n"
		"\t%7 = add i16 %5, %6\n"
		"\t%8 = add i16 %7, 1\n"
		"\t%9 = lshr i16 %8, 8\n"
		"\t%d = zext i16 %9 to i32\n"
		"\tret i32 %d\n"
		"}\n";
	AssertIROptimisedOptions(szProduct,
		"function i32 @Test(i32 %a, i32 %b)\n"
		"{\n"
		"entry:\n"
		"\t%x = and i32 %a, 255\n"
		"\t%y = and i32 %b, 255\n"
		"\t%p = mul i32 %x, %y\n"
		"\t%s = add i32 %p, 127\n"
		"\t%d = udiv i32 %s, 255\n"
		"\tret i32 %d\n"
		"}\n", IR_TEST_INDEXED_ADDRESSES | IR_TEST_CONSTANT_DIVISIONS | IR_TEST_DIVISION_COSTS);
	AssertIRForEvery(szProduct, 255, 255, TestIRByteProductOver255);

	szRemainder =
		"function i16 @Test(i16 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i16 %x, 32767\n"
		"\t%0 = lshr i16 %a, 8\n"
		"\t%1 = add i16 %a, %0\n"
		"\t%2 = add i16 %1, 1\n"
		"\t%3 = lshr i16 %2, 8\n"
		"\t%4 = mul i16 %3, 255\n"
		"\t%5 = sub i16 %a, %4\n"
		"\tret i16 %5\n"
		"}\n";
	AssertIROptimisedOptions(szRemainder,
		"function i16 @Test(i16 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i16 %x, 32767\n"
		"\t%r = urem i16 %a, 255\n"
		"\tret i16 %r\n"
		"}\n", IR_TEST_INDEXED_ADDRESSES | IR_TEST_CONSTANT_DIVISIONS | IR_TEST_DIVISION_COSTS);
	AssertIRForEvery(szRemainder, 32767, 0, TestIRWordRemainder255);

	szBoth =
		"function i32 @Test(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%0 = trunc i32 %x to i16\n"
		"\t%1 = and i16 %0, -257\n"
		"\t%2 = lshr i16 %1, 8\n"
		"\t%3 = add i16 %1, %2\n"
		"\t%4 = add i16 %3, 1\n"
		"\t%5 = lshr i16 %4, 8\n"
		"\t%q = zext i16 %5 to i32\n"
		"\t%6 = mul i16 %5, 255\n"
		"\t%7 = sub i16 %1, %6\n"
		"\t%r = zext i16 %7 to i32\n"
		"\t%s = add i32 %q, %r\n"
		"\tret i32 %s\n"
		"}\n";
	AssertIROptimisedOptions(szBoth,
		"function i32 @Test(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 65279\n"
		"\t%q = udiv i32 %a, 255\n"
		"\t%r = urem i32 %a, 255\n"
		"\t%s = add i32 %q, %r\n"
		"\tret i32 %s\n"
		"}\n", IR_TEST_INDEXED_ADDRESSES | IR_TEST_CONSTANT_DIVISIONS | IR_TEST_DIVISION_COSTS);
	AssertIRForEvery(szBoth, 65535, 0, TestIRWordQuotientAndRemainder255Masked);

	//65280 may be x: the 16 bit sum would wrap, so it stays the reciprocal.
	AssertIROptimisedOptions(
		"function i32 @Test(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 65280\n"
		"\t%0 = mul i32 %a, 32897\n"
		"\t%1 = lshr i32 %0, 23\n"
		"\tret i32 %1\n"
		"}\n",
		"function i32 @Test(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 65280\n"
		"\t%q = udiv i32 %a, 255\n"
		"\tret i32 %q\n"
		"}\n", IR_TEST_INDEXED_ADDRESSES | IR_TEST_CONSTANT_DIVISIONS | IR_TEST_DIVISION_COSTS);

	//Without the costs: the reciprocal.
	AssertIROptimisedOptions(
		"function i16 @Test(i16 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i16 %x, 32767\n"
		"\t%0 = zext i16 %a to i32\n"
		"\t%1 = mul i32 %0, 32897\n"
		"\t%2 = lshr i32 %1, 23\n"
		"\t%3 = trunc i32 %2 to i16\n"
		"\tret i16 %3\n"
		"}\n",
		"function i16 @Test(i16 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i16 %x, 32767\n"
		"\t%q = udiv i16 %a, 255\n"
		"\tret i16 %q\n"
		"}\n", IR_TEST_INDEXED_ADDRESSES | IR_TEST_CONSTANT_DIVISIONS);
}


//////////////////////////////////////////////////////////////////////////
//
// ConstantDivisions with the W65C816's costs (SetDivisionCosts): a
// reciprocal is written only where its multiply and shifts cost fewer
// cycles than the divide's routine.  A byte times a byte, and 127, over 255
// would be a multiply by 32897 (three digits: shifts and adds) and a shift,
// but is cheaper still as an add and a shift (narrowed to 16 bits after:
// TestIROptimiserAddShiftDivisions).  x %
// 30000 of an x under 131072 has a reciprocal, written without the costs,
// that needs two 32 bit multiplies by many digits (calls themselves): it
// stays the divide.  x / 10 of an x under 1024 alone is a multiply; with x
// % 10 beside it, where the routine leaves the remainder, the two are one
// call and stay it, and where it leaves none (two calls) both are the
// multiply.
//
//////////////////////////////////////////////////////////////////////////
void TestIROptimiserDivisionCosts(void)
{
	CIRW65C816DivisionCosts	cCosts;
	SIRConstantDivision		sDivision;
	SIRReciprocal			sReciprocal;

	AssertIROptimisedOptions(
		"function i32 @_D__Fii(i32 %a, i32 %b)\n"
		"{\n"
		"entry:\n"
		"\t%0 = trunc i32 %a to i16\n"
		"\t%1 = and i16 %0, 255\n"
		"\t%2 = trunc i32 %b to i16\n"
		"\t%3 = and i16 %2, 255\n"
		"\t%4 = mul i16 %1, %3\n"
		"\t%5 = add i16 %4, 127\n"
		"\t%6 = lshr i16 %5, 8\n"
		"\t%7 = add i16 %5, %6\n"
		"\t%8 = add i16 %7, 1\n"
		"\t%9 = lshr i16 %8, 8\n"
		"\t%d = zext i16 %9 to i32\n"
		"\tret i32 %d\n"
		"}\n",
		"function i32 @_D__Fii(i32 %a, i32 %b)\n"
		"{\n"
		"entry:\n"
		"\t%x = and i32 %a, 255\n"
		"\t%y = and i32 %b, 255\n"
		"\t%p = mul i32 %x, %y\n"
		"\t%s = add i32 %p, 127\n"
		"\t%d = udiv i32 %s, 255\n"
		"\tret i32 %d\n"
		"}\n", IR_TEST_INDEXED_ADDRESSES | IR_TEST_CONSTANT_DIVISIONS | IR_TEST_DIVISION_COSTS);

	AssertIROptimisedOptions(
		"function i32 @_D__Fi(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 131071\n"
		"\t%0 = lshr i32 %a, 4\n"
		"\t%1 = mul i32 %0, 2237\n"
		"\t%2 = lshr i32 %1, 22\n"
		"\t%3 = mul i32 %2, 30000\n"
		"\t%r = sub i32 %a, %3\n"
		"\tret i32 %r\n"
		"}\n",
		"function i32 @_D__Fi(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 131071\n"
		"\t%r = urem i32 %a, 30000\n"
		"\tret i32 %r\n"
		"}\n", IR_TEST_INDEXED_ADDRESSES | IR_TEST_CONSTANT_DIVISIONS);
	AssertIROptimisedOptions(
		"function i32 @_D__Fi(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 131071\n"
		"\t%r = urem i32 %a, 30000\n"
		"\tret i32 %r\n"
		"}\n",
		"function i32 @_D__Fi(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 131071\n"
		"\t%r = urem i32 %a, 30000\n"
		"\tret i32 %r\n"
		"}\n", IR_TEST_INDEXED_ADDRESSES | IR_TEST_CONSTANT_DIVISIONS | IR_TEST_DIVISION_COSTS);

	AssertIROptimisedOptions(
		"function i32 @_D__Fi(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 1023\n"
		"\t%0 = mul i32 %a, 205\n"
		"\t%1 = lshr i32 %0, 11\n"
		"\tret i32 %1\n"
		"}\n",
		"function i32 @_D__Fi(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 1023\n"
		"\t%q = udiv i32 %a, 10\n"
		"\tret i32 %q\n"
		"}\n", IR_TEST_INDEXED_ADDRESSES | IR_TEST_CONSTANT_DIVISIONS | IR_TEST_DIVISION_COSTS);
	AssertIROptimisedOptions(
		"function i32 @_D__Fi(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 1023\n"
		"\t%q = udiv i32 %a, 10\n"
		"\t%r = urem i32 %a, 10\n"
		"\t%s = add i32 %q, %r\n"
		"\tret i32 %s\n"
		"}\n",
		"function i32 @_D__Fi(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 1023\n"
		"\t%q = udiv i32 %a, 10\n"
		"\t%r = urem i32 %a, 10\n"
		"\t%s = add i32 %q, %r\n"
		"\tret i32 %s\n"
		"}\n", IR_TEST_INDEXED_ADDRESSES | IR_TEST_CONSTANT_DIVISIONS | IR_TEST_DIVISION_COSTS | IR_TEST_DIVIDE_REMAINDERS);
	AssertIROptimisedOptions(
		"function i32 @_D__Fi(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 1023\n"
		"\t%0 = mul i32 %a, 205\n"
		"\t%1 = lshr i32 %0, 11\n"
		"\t%2 = mul i32 %1, 10\n"
		"\t%r = sub i32 %a, %2\n"
		"\t%s = add i32 %1, %r\n"
		"\tret i32 %s\n"
		"}\n",
		"function i32 @_D__Fi(i32 %x)\n"
		"{\n"
		"entry:\n"
		"\t%a = and i32 %x, 1023\n"
		"\t%q = udiv i32 %a, 10\n"
		"\t%r = urem i32 %a, 10\n"
		"\t%s = add i32 %q, %r\n"
		"\tret i32 %s\n"
		"}\n", IR_TEST_INDEXED_ADDRESSES | IR_TEST_CONSTANT_DIVISIONS | IR_TEST_DIVISION_COSTS);

	//The cycles themselves.  (x * 32897) >> 23 for x up to 65152: 200 for the shifts and adds of two words, 22 for the
	//shift, 6 for x made two words; its divide is the 16 bit routine through R816_UDiv32, a byte of quotient: 140
	//and 8 steps of 18.
	sDivision.bSigned = false;
	sDivision.bRemainder = false;
	sDivision.lliDivisor = 255;
	sReciprocal.ulliMultiplier = 32897;
	sReciprocal.iShift = 23;
	sReciprocal.iBits = 32;
	sReciprocal.iPreShift = 0;
	AssertInt(228, cCosts.ReciprocalCost(IRType(IRTK_I32), &sDivision, 127, 65152, &sReciprocal));
	AssertInt(284, cCosts.DivideCost(IRType(IRTK_I32), &sDivision, 127, 65152));

	//An x past 65535 is the 32 bit routine: 16 steps for the low word, and for a high word not below the divisor 8
	//more (its high byte is below it) or 16.  A divisor under 128 steps a byte wide (14), one of 65536 or more two
	//words wide (46).
	AssertInt(140 + 16 * 18, cCosts.DivideCost(IRType(IRTK_I32), &sDivision, 0, 65536));
	AssertInt(140 + 24 * 18, cCosts.DivideCost(IRType(IRTK_I32), &sDivision, 0, 0x00FFFFFF));
	AssertInt(140 + 24 * 18, cCosts.DivideCost(IRType(IRTK_I32), &sDivision, 0, 0x7FFFFFFF));
	sDivision.lliDivisor = 10;
	AssertInt(110 + 8 * 14, cCosts.DivideCost(IRType(IRTK_I16), &sDivision, 0, 1023));
	AssertInt(110 + 16 * 14, cCosts.DivideCost(IRType(IRTK_I16), &sDivision, 0, 32767));
	AssertInt(140 + 32 * 14, cCosts.DivideCost(IRType(IRTK_I32), &sDivision, 0, 0x7FFFFFFF));
	sDivision.lliDivisor = 100000;
	AssertInt(140 + 8 * 46, cCosts.DivideCost(IRType(IRTK_I32), &sDivision, 0, 0x00FFFFFF));
	AssertInt(140 + 16 * 46, cCosts.DivideCost(IRType(IRTK_I32), &sDivision, 0, 0x7FFFFFFF));

	//A signed one takes the signs off and puts them back (80 or 100 more), and its reciprocal adds 1 to the quotient
	//of a negative x.  x % 3 of an i16 from -32767: x made two words (16), a 32 bit multiply by 10923 that is a call
	//(230), the shift by 15 (83), the 1 (40), and the quotient times 3 taken from x in 16 bits (36 and 12).
	sDivision.bSigned = true;
	sDivision.bRemainder = true;
	sDivision.lliDivisor = 3;
	sReciprocal.ulliMultiplier = 10923;
	sReciprocal.iShift = 15;
	AssertInt(417, cCosts.ReciprocalCost(IRType(IRTK_I16), &sDivision, -32767, 3, &sReciprocal));
	AssertInt(110 + 80 + 16 * 14, cCosts.DivideCost(IRType(IRTK_I16), &sDivision, -32767, 3));
}


//////////////////////////////////////////////////////////////////////////
//
// Both targets' pointers are the IR's default space's size (TestIRDefaultSpace).
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65TargetsPointerBytes(void)
{
	CCPPTarget65C64		c65C64;
	CCPPTargetW65C816	cW65C816;

	AssertInt(IR_DEFAULT_POINTER_BYTES, c65C64.GetPointerBytes());
	AssertInt(IR_DEFAULT_POINTER_BYTES, cW65C816.GetPointerBytes());
}


//////////////////////////////////////////////////////////////////////////
//
// __STDCPP_DEFAULT_NEW_ALIGNMENT__ of each target is what its Libc65 heap
// aligns to (CTrueMallocator, with 32 bit pointers): 8, an unsigned int as
// size_t is on both.  [cpp.predefined]
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65TargetsDefaultNewAlignment(void)
{
	CConfig				cConfig;
	CChars				szDest;
	int					i;
	CTranslationUnit	cFile;
	CCPPPreprocessor	cPreprocessor;
	CCPPTarget65C64		c65C64;
	CCPPTargetW65C816	cW65C816;
	CCPPTarget*			apcTargets[] = { &c65C64, &cW65C816 };

	for (i = 0; i < 2; i++)
	{
		cConfig.Init("Release");
		apcTargets[i]->AddDefines(&cConfig, GetDefaultCPPCompileOptions());
		szDest.Init();
		cFile.Init("Alignment.cpp", NULL, false);
		cFile.SetContents("size_t a = __STDCPP_DEFAULT_NEW_ALIGNMENT__;\n");
		cPreprocessor.Init(&cConfig);
		AssertTrue(cPreprocessor.PreprocessTranslationUnit(&cFile));
		cFile.Print(&szDest);
		cPreprocessor.Kill();
		cFile.Kill();
		AssertString("size_t a = 8U;\n", szDest.Text());
		szDest.Kill();
		cConfig.Kill();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// __STDC__ is 1 on both targets, as g++ and clang define it in C++ too, so
// C code that tests it takes the branch it does with them.  Whether it is
// defined in C++ is the implementation's.  [cpp.predefined] p2
// (TestPreprocessor's, moved here with the targets.)
//
//////////////////////////////////////////////////////////////////////////
void TestCPP65TargetsStdc(void)
{
	CConfig				cConfig;
	CChars				szDest;
	int					i;
	CTranslationUnit	cFile;
	CCPPPreprocessor	cPreprocessor;
	CCPPTarget65C64		c65C64;
	CCPPTargetW65C816	cW65C816;
	CCPPTarget*			apcTargets[] = { &c65C64, &cW65C816 };

	for (i = 0; i < 2; i++)
	{
		cConfig.Init("Release");
		apcTargets[i]->AddDefines(&cConfig, GetDefaultCPPCompileOptions());
		szDest.Init();
		cFile.Init("Stdc.cpp", NULL, false);
		cFile.SetContents("\
#if defined(__STDC__) && __STDC__ == 1\n\
int s = __STDC__;\n\
#endif\n");
		cPreprocessor.Init(&cConfig);
		AssertTrue(cPreprocessor.PreprocessTranslationUnit(&cFile));
		cFile.Print(&szDest);
		cPreprocessor.Kill();
		cFile.Kill();
		AssertString("int s = 1;\n", szDest.Text());
		szDest.Kill();
		cConfig.Kill();
	}
}


//////////////////////////////////////////////////////////////////////////
void TestCPP65Targets(void)
{
	BeginTests();

	TypesInit();
	TypeConverterInit();

	TestCPP65TargetsPointerBytes();
	TestCPP65TargetsDefaultNewAlignment();
	TestCPP65TargetsStdc();
	TestIROptimiserDivisionCosts();
	TestIROptimiserAddShiftDivisions();

	TypeConverterKill();
	TypesKill();

	TestStatistics();
}
