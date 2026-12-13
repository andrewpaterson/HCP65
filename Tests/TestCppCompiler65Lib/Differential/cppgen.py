#!/usr/bin/env python3
# cppgen.py: random C++ programs for differential testing, the C++ Csmith doesn't write (CppCompilerLib/
# DifferentialTestingPlan.txt step 11).  README.md beside this says how it is run.
#
#   python3 cppgen.py -seed <n> [-features <list>] [-show-features]
#
# Writes one program to stdout, the same for the same seed.  The program prints a checksum as Csmith's do, through
# the runner's platform_generic.h, and is meant to print the same one built by g++ -m32 and by this compiler for
# either target.  The rules that keep it so (DifferentialTestingPlan.txt step 11):
# - No result depends on int's width (question 24).  Every value is a fixed width type, and every operation is done
#   on uint32_t or uint64_t, its operands cast first, so no promotion depends on int; signed values are only stored
#   and compared.  A literal is written (uint32_t)0x..u.  An argument to an overload set has exactly the type of one
#   of its parameters, as f(5) is f(int16_t) on the W65C816 and f(int32_t) under g++.
# - Nothing depends on the order a call's arguments or an operator's operands are evaluated in, which C++ leaves
#   open: of the operands of any operator or call at most one has a side effect the checksum sees (a call that Mixes),
#   and those that change the program's state are statements of their own.
# - Nothing depends on copy elision, which C++14 allows but doesn't require: a copy or move constructor adds nothing
#   to the checksum and marks its object an echo, whose destructor adds nothing either.  An object made where a copy
#   may be elided (returned by value, or a prvalue passed by value) is made quiet: its destructor adds what it was
#   made from to g_sum, an order-free sum, as the copy that outlives it, or it, is destroyed at another time.
# - No undefined behaviour: no signed arithmetic, a divisor is or'd with 1, a shift count and'ed with 31, every
#   object is used only while it lives, every variable is initialised, loops are bounded.  difftest.py also runs every
#   program built with UBSan and ASan, and drops one they stop.
# Which features a program has is chosen from its seed (swarm testing: Groce et al., ISSTA 2012), each with a chance of
# its own, so programs differ in what they mix; -features names them instead.
import argparse, random, sys

ARITH = ['uint32_t', 'int32_t', 'uint64_t', 'int64_t', 'uint16_t', 'int16_t', 'uint8_t', 'int8_t']
#The features and the chance a program has each.  11a, the object model; 11b; 11c, exceptions (question 25).
FEATURES = [('inheritance', 0.85), ('virtual', 0.8), ('multiple', 0.4), ('virtual_bases', 0.3), ('overloads', 0.8), ('conversions', 0.7),
			('references', 0.8), ('defaults', 0.7), ('enums', 0.7), ('operators', 0.7), ('globals', 0.6),
			('templates', 0.7), ('member_pointers', 0.5), ('lambdas', 0.6), ('range_for', 0.5), ('new', 0.6), ('constexpr', 0.5),
			('exceptions', 0.5)]
INTERESTING = [0x0, 0x1, 0x2, 0x7, 0x7F, 0x80, 0xFF, 0x100, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF]


class CEnum:
	def __init__(self, i, szUnder, bScoped, aiValues):
		self.szName = 'E%d' % i
		self.szUnder = szUnder
		self.bScoped = bScoped
		self.aszValues = ['%s%d' % ('V' if bScoped else 'E%d_' % i, j) for j in range(len(aiValues))]
		self.aiValues = aiValues

	def Value(self, j):
		return '%s::%s' % (self.szName, self.aszValues[j]) if self.bScoped else self.aszValues[j]


class CMethod:
	#A non-virtual member function: szKind 'log' (Mixes, changes nothing), 'mut' (changes fields, returns nothing).
	def __init__(self, szName, szKind, szParam, szQual=''):
		self.szName = szName
		self.szKind = szKind
		self.szParam = szParam
		self.szQual = szQual


class CClass:
	def __init__(self, i):
		self.i = i
		self.szName = 'K%d' % i
		self.aBases = []			#(CClass, bVirtual)
		self.aFields = []			#(name, type), arithmetic or enum
		self.aMembers = []			#(name, CClass)
		self.bLogged = True			#Its own copy and move constructors, destructor and assignment, and the echo and quiet flags.
		self.bExplicit = False		#Its constructor from uint32_t is explicit.
		self.bDefault = False		#It has a default constructor, delegating to the one from uint32_t.
		self.dVirtuals = {}			#name -> (the class whose declaration a call through this one finds, its default or None)
		self.aDeclared = []			#The virtual functions this class declares or overrides: (name, default or None).
		self.aMethods = []
		self.bConstPair = False		#cq<i>() const and cq<i>() overloaded.
		self.bRefPair = False		#rq<i>() & and rq<i>() && overloaded.
		self.bMemberOverloads = False
		self.bStatic = False		#A static data member s<i> and a static function sf<i>.
		self.setOps = set()			#Operators: '+', '==', '+=', '[]', '()', 'bool', 'u32', '-', '++'.
		self.tConv = None			#A conversion function to its member's class: (CClass, 'lref' operator M&, 'rref' operator
									#M&&, or 'val' operator M() const, the member's name).

	def Ancestors(self):
		set_ = set()
		for cBase, bVirtual in self.aBases:
			set_.add(cBase)
			set_ |= cBase.Ancestors()
		return set_

	def VirtualBases(self):
		#Every virtual base anywhere above it, which its constructors must name (the most derived class makes them).
		set_ = set()
		for cBase, bVirtual in self.aBases:
			if bVirtual:
				set_.add(cBase)
			set_ |= cBase.VirtualBases()
		return set_

	def Polymorphic(self):
		return bool(self.dVirtuals)

	def IsA(self, cOther):
		return cOther is self or cOther in self.Ancestors()

	def Converts(self):
		#An implicit conversion from uint32_t: its own constructor, not explicit.
		return not self.bExplicit

	def Conversions(self):
		#The conversion functions to a class an object of it has: its own and its ancestors'.
		return [c.tConv for c in [self] + sorted(self.Ancestors(), key=lambda c: c.i) if c.tConv]

	def Getters(self):
		#The getters a reference to this class can call: its own and its ancestors'.
		return ['g%d' % c.i for c in [self] + sorted(self.Ancestors(), key=lambda c: c.i)]

	def AllFields(self):
		a = list(self.aFields)
		for c in sorted(self.Ancestors(), key=lambda c: c.i):
			a += c.aFields
		return a

	def AllMethods(self):
		a = list(self.aMethods)
		for c in sorted(self.Ancestors(), key=lambda c: c.i):
			a += c.aMethods
		return a


class CParam:
	#An overload's first parameter: szKind 'arith' (szType), 'enum' (cEnum), or 'class' (cClass, szHow: 'val' by value,
	#'cref' const&, 'ref' &, 'rref' &&).
	def __init__(self, szKind, szType=None, cEnum=None, cClass=None, szHow=None):
		self.szKind = szKind
		self.szType = szType
		self.cEnum = cEnum
		self.cClass = cClass
		self.szHow = szHow

	def Text(self):
		if self.szKind == 'arith':
			return self.szType
		if self.szKind == 'enum':
			return self.cEnum.szName
		return {'val': '%s', 'cref': 'const %s&', 'ref': '%s&', 'rref': '%s&&'}[self.szHow] % self.cClass.szName


class CArg:
	#An argument to an overload set: szKind 'arith' (szType), 'enum' (cEnum), or 'class' (cClass, szCat: 'lval', 'clval',
	#'xval', 'prval').
	def __init__(self, szKind, szText, szType=None, cEnum=None, cClass=None, szCat=None):
		self.szKind = szKind
		self.szText = szText
		self.szType = szType
		self.cEnum = cEnum
		self.cClass = cClass
		self.szCat = szCat


def Viable(cArg, cParam):
	#Whether cArg converts to cParam, and how: 'exact', 'base' (derived to base), 'user' (a user-defined conversion),
	#or None.  Only the conversions the generator makes are modelled; Resolve() refuses whatever it can't rank.
	if cArg.szKind == 'arith':
		if cParam.szKind == 'arith':
			return 'exact' if cParam.szType == cArg.szType else 'arith'
		if cParam.szKind == 'class' and cParam.cClass.Converts() and cParam.szHow in ('cref', 'rref', 'val'):
			return 'user'
		return None
	if cArg.szKind == 'enum':
		if cParam.szKind == 'enum':
			return 'exact' if cParam.cEnum is cArg.cEnum else None
		if cParam.szKind == 'arith' and not cArg.cEnum.bScoped:
			return 'arith'
		return None
	if cParam.szKind == 'class':
		if not cArg.cClass.IsA(cParam.cClass):
			return Converted(cArg, cParam)
		bRvalue = cArg.szCat in ('xval', 'prval')
		if cParam.szHow == 'ref' and cArg.szCat != 'lval':
			return None
		if cParam.szHow == 'rref' and not bRvalue:
			return None
		return 'exact' if cArg.cClass is cParam.cClass else 'base'
	if cParam.szKind == 'arith' and any('u32' in c.setOps for c in [cArg.cClass] + list(cArg.cClass.Ancestors())):
		return 'user'
	return None


def Converted(cArg, cParam):
	#Whether an object of a class that isn't cParam's, nor derived from it, converts to it by a conversion function to a
	#class: 'user', None, or 'unsure' when it has more than one (the generator then doesn't call).  What operator M& returns
	#is an lvalue, binding to M& and const M& but not M&&; what operator M&& or operator M returns is an rvalue, binding
	#to const M& and M&& but not M&.  A const object calls only operator M() const.  [over.match.ref], [dcl.init.ref] 5
	aConv = cArg.cClass.Conversions()
	if len(aConv) > 1:
		return 'unsure'
	if not aConv:
		return None
	cTarget, szConv, szMember = aConv[0]
	if not cTarget.IsA(cParam.cClass) or (szConv != 'val' and cArg.szCat == 'clval'):
		return None
	if cParam.szHow == 'ref':
		return 'user' if szConv == 'lref' else None
	if cParam.szHow == 'rref':
		return 'user' if szConv != 'lref' else None
	return 'user'


def BetterConverted(x, y):
	#Two class parameters an object reaches through its one conversion function: by the second conversion, the class
	#nearer the function's result, or for the same class M& over const M& (an lvalue) and M&& over const M& (an rvalue;
	#Converted leaves only the pair that are both viable).  [over.ics.rank] 3.3, 3.2.3, 3.2.6, 4.4
	if x.cClass is y.cClass:
		aHows = {x.szHow, y.szHow}
		if aHows == {'ref', 'cref'}:
			return x.szHow == 'ref'
		if aHows == {'rref', 'cref'}:
			return x.szHow == 'rref'
		return None
	if 'val' in (x.szHow, y.szHow):
		return None
	if y.cClass in x.cClass.Ancestors():
		return True
	if x.cClass in y.cClass.Ancestors():
		return False
	return None


def Better(cArg, x, y):
	#Whether candidate x (cParam, how) is better than y for cArg; None if they can't be told apart.
	cX, szX = x
	cY, szY = y
	aRank = ['exact', 'base', 'arith', 'user']
	if szX in ('arith',) or szY in ('arith',):
		if szX == 'arith' and szY == 'arith':
			return None
		return aRank.index(szX) < aRank.index(szY) if 'exact' in (szX, szY) else None
	if szX == 'user' and szY == 'user':
		#The same conversion (an arithmetic value through one class's constructor, or a class through its operator
		#uint32_t to arithmetic parameters): then the second conversion decides.
		if cArg.szKind == 'class':
			if cX.szKind == 'class' and cY.szKind == 'class':
				return BetterConverted(cX, cY)
			if cX.szKind == 'class' or cY.szKind == 'class':
				#Two conversion functions, operator uint32_t and one to a class: ambiguous.
				return None
			bX = cX.szKind == 'arith' and cX.szType == 'uint32_t'
			bY = cY.szKind == 'arith' and cY.szType == 'uint32_t'
			return True if bX and not bY else (False if bY and not bX else None)
		if cX.cClass is cY.cClass:
			if {cX.szHow, cY.szHow} == {'cref', 'rref'}:
				return cX.szHow == 'rref'
		return None
	if szX != szY and 'user' in (szX, szY):
		return szY == 'user'
	if cX.szKind == 'class' and cY.szKind == 'class':
		if cX.cClass is not cY.cClass:
			if cY.cClass in cX.cClass.Ancestors():
				return True
			if cX.cClass in cY.cClass.Ancestors():
				return False
			return None
		aHows = {cX.szHow, cY.szHow}
		if 'val' in aHows:
			return None
		if aHows == {'ref', 'cref'}:
			return cX.szHow == 'ref'
		if aHows == {'rref', 'cref'}:
			return cX.szHow == 'rref'
		return None
	if szX != szY:
		return aRank.index(szX) < aRank.index(szY)
	return None


def Resolve(cArg, aParams):
	#The index of the one best candidate for cArg, or None if none is viable, it is ambiguous, or the generator can't
	#be sure (it then makes another argument).  An arithmetic argument must match a parameter exactly: a promotion's
	#target depends on int's width.
	aViable = []
	for i, cParam in enumerate(aParams):
		szHow = Viable(cArg, cParam)
		if szHow == 'unsure':
			return None
		if szHow:
			aViable.append((i, cParam, szHow))
	if not aViable:
		return None
	if cArg.szKind in ('arith', 'enum') and not any(szHow == 'exact' for i, c, szHow in aViable):
		if not (cArg.szKind == 'arith' and all(szHow == 'user' for i, c, szHow in aViable)):
			return None
	for i, cParam, szHow in aViable:
		if all(j == i or Better(cArg, (cParam, szHow), (cJ, szJ)) for j, cJ, szJ in aViable):
			return i
	return None


class CScope:
	#The variables a statement can use: (name, kind, type), kind 'arith' (a type name), 'loop' (uint32_t, not assigned),
	#'enum' (CEnum), 'obj' (CClass), 'cobj' (a const object or const reference: CClass), 'ref' (CClass).
	def __init__(self, cParent=None):
		self.cParent = cParent
		self.aVars = []

	def All(self):
		return (self.cParent.All() if self.cParent else []) + self.aVars


class CGen:
	def __init__(self, iSeed, setFeatures=None):
		self.r = random.Random('cppgen-%d' % iSeed)
		self.iSeed = iSeed
		if setFeatures is None:
			setFeatures = set(szName for szName, fChance in FEATURES if self.r.random() < fChance)
		self.setF = setFeatures
		self.aLines = []
		self.iNames = 0
		self.aEnums = []
		self.aClasses = []
		self.aSets = []				#Overload sets: (name, [(CParam, default or None)]).
		self.aPure = []				#Pure helpers: names, (uint32_t, uint32_t) -> uint32_t.
		self.aRefFns = []			#(name, CClass): void f(uint32_t&, C&), changing both.
		self.aPicks = []			#(name, CClass): C& f(C&, C&, uint32_t).
		self.aMakers = []			#(name, CClass): C f(uint32_t), returning by value.
		self.aGlobals = []			#Arithmetic globals: (name, type).
		self.aGlobalObjects = []	#(name, CClass)
		self.aTests = []
		self.iId = 0x100
		self.bInLoop = False
		self.iTestCalls = 0
		self.bPlain = False		#Writing a helper: no objects.
		self.iTry = 0
		self.aCf = []
		self.aL = []
		self.aThrowers = []
		self.aTemplates = []
		self.aTw = self.aTg = self.aTv = self.aTp = self.aFw = self.aVs = self.aAp = []

	def F(self, szName):
		return szName in self.setF

	def Name(self, szPrefix):
		self.iNames += 1
		return '%s%d' % (szPrefix, self.iNames)

	def Id(self):
		#A number for a Mix, so each place that Mixes adds its own.
		self.iId += 1
		return '0x%Xu' % self.iId

	def Lit(self):
		i = self.r.choice(INTERESTING) if self.r.random() < 0.5 else self.r.getrandbits(32 if self.r.random() < 0.5 else 8)
		return '(uint32_t)0x%Xu' % i

	def Cast(self, szType, szExpr):
		#szExpr (uint32_t) as szType: an enum through its underlying type first, so its value is one the enum has (C++14
		#leaves a value past the enum's range unspecified).
		for e in self.aEnums:
			if e.szName == szType:
				return '(%s)(%s)(%s)' % (szType, e.szUnder, szExpr)
		return '(%s)(%s)' % (szType, szExpr)

	def Emit(self, szLine, iIndent=0):
		self.aLines.append('\t' * iIndent + szLine)

	#Expressions -------------------------------------------------------------------------------------------------------

	def Pure(self, cScope, iDepth=2):
		szText, bEffect = self.Expr(cScope, iDepth, False)
		return szText

	def Expr(self, cScope, iDepth, bEffects):
		#A uint32_t expression: (text, whether it has the one side effect it may).  With bEffects one call that Mixes
		#may be in it, but no more: its operands' order is open.
		r = self.r
		if iDepth <= 0 or r.random() < 0.25:
			return self.Leaf(cScope, bEffects)
		iWhich = r.randrange(10)
		if iWhich < 5:
			szA, bA = self.Expr(cScope, iDepth - 1, bEffects)
			szB, bB = self.Expr(cScope, iDepth - 1, bEffects and not bA)
			szOp = r.choice(['+', '-', '*', '^', '&', '|', '/', '%', '<<', '>>', '<', '==', '!=', '>='])
			if szOp in ('/', '%'):
				return '(%s %s (%s | 1u))' % (szA, szOp, szB), bA or bB
			if szOp in ('<<', '>>'):
				return '(%s %s (%s & 31u))' % (szA, szOp, szB), bA or bB
			if szOp in ('<', '==', '!=', '>='):
				return '(uint32_t)(%s %s %s)' % (szA, szOp, szB), bA or bB
			return '(%s %s %s)' % (szA, szOp, szB), bA or bB
		if iWhich == 5:
			#Signed comparison: a uint32_t converted to int32_t keeps its bits (the compiler as g++, conversions.md).
			szA, bA = self.Expr(cScope, iDepth - 1, bEffects)
			szB, bB = self.Expr(cScope, iDepth - 1, bEffects and not bA)
			return '(uint32_t)((int32_t)%s %s (int32_t)%s)' % (szA, r.choice(['<', '>', '<=']), szB), bA or bB
		if iWhich == 6:
			#64 bit arithmetic, back to 32.
			szA, bA = self.Expr(cScope, iDepth - 1, bEffects)
			szB, bB = self.Expr(cScope, iDepth - 1, bEffects and not bA)
			return '(uint32_t)(((uint64_t)%s * (uint64_t)%s) >> %du)' % (szA, szB, r.randrange(1, 40)), bA or bB
		if iWhich == 7:
			szC = self.Pure(cScope, iDepth - 1)
			szA, bA = self.Expr(cScope, iDepth - 1, bEffects)
			szB, bB = self.Expr(cScope, iDepth - 1, bEffects)		#Only one of the two runs.
			return '(%s != 0u ? %s : %s)' % (szC, szA, szB), bA or bB
		if iWhich == 8 and self.aPure:
			szA = self.Pure(cScope, iDepth - 1)
			szB = self.Pure(cScope, iDepth - 1)
			return '%s(%s, %s)' % (r.choice(self.aPure), szA, szB), False
		szA, bA = self.Expr(cScope, iDepth - 1, bEffects)
		return ('(%s(%s))' % (r.choice(['~', '-']), szA) if r.random() < 0.7 else '(uint32_t)!%s' % szA), bA

	def Leaf(self, cScope, bEffects):
		r = self.r
		if bEffects and r.random() < 0.5:
			szText = self.EffectCall(cScope)
			if szText:
				return szText, True
		aVars = [v for v in cScope.All() if v[1] in ('arith', 'loop', 'enum')]
		iWhich = r.randrange(6)
		if iWhich == 0 or (iWhich == 1 and not aVars):
			return self.Lit(), False
		if iWhich == 1:
			szName, szKind, x = r.choice(aVars)
			return '(uint32_t)%s' % szName, False
		if iWhich == 2 and self.aGlobals:
			return '(uint32_t)%s' % r.choice(self.aGlobals)[0], False
		if not self.bPlain and r.random() < 0.3:
			szText = self.Pure11b(cScope)
			if szText:
				return szText, False
		cObj = None if self.bPlain else self.ObjectExpr(cScope)
		if cObj is None:
			return self.Lit(), False
		szObj, cClass, bConst, szCat = cObj
		iWhich = r.randrange(8)
		aFields = cClass.AllFields()
		if iWhich < 2 and aFields:
			return '(uint32_t)%s.%s' % (szObj, r.choice(aFields)[0]), False
		if iWhich == 2 and 'u32' in cClass.setOps:
			return '(uint32_t)%s' % szObj, False
		if iWhich == 3 and '[]' in cClass.setOps:
			return '%s[%s]' % (szObj, self.Lit()), False
		if iWhich == 4 and '-' in cClass.setOps:
			return '(-%s)' % szObj, False
		aStatic = [x for x in [cClass] + sorted(cClass.Ancestors(), key=lambda x: x.i) if x.bStatic]
		if iWhich == 6 and aStatic:
			x = r.choice(aStatic)
			return '%s::sf%d(%s)' % (x.szName, x.i, self.Lit()), False
		if iWhich == 5 and self.F('member_pointers'):
			szText = self.MemberPointerRead(szObj, cClass)
			if szText:
				return szText, False
		return '%s.%s()' % (szObj, r.choice(cClass.Getters())), False

	def ObjectExpr(self, cScope, bMutable=False, cWant=None):
		#An object to use: (text, its static class, const, category), from the variables, a global object or a pick
		#function; pure.  cWant: a class it must be or be derived from.
		r = self.r
		aObjs = [(v[0], v[2], v[1] == 'cobj') for v in cScope.All() if v[1] in ('obj', 'cobj', 'ref')]
		aObjs += [(szName, cClass, False) for szName, cClass in self.aGlobalObjects]
		if bMutable:
			aObjs = [o for o in aObjs if not o[2]]
		if cWant:
			aObjs = [o for o in aObjs if o[1].IsA(cWant)]
		if not aObjs:
			return None
		szName, cClass, bConst = r.choice(aObjs)
		if not bConst and self.aPicks and r.random() < 0.15:
			aPicks = [(szF, c) for szF, c in self.aPicks if cClass.IsA(c) and (cWant is None or c.IsA(cWant))]
			aOthers = [o for o in aObjs if not o[2]]
			if aPicks:
				szF, c = r.choice(aPicks)
				aOthers = [o for o in aOthers if o[1].IsA(c)]
				szOther = r.choice(aOthers)[0]
				return '%s(%s, %s, %s)' % (szF, szName, szOther, self.Pure(cScope, 1)), c, False, 'lval'
		return szName, cClass, bConst, 'clval' if bConst else 'lval'

	def EffectCall(self, cScope):
		#A call that Mixes, as an expression: a method that logs, a virtual call, an overload set's call, an operator
		#making a temporary, or a temporary's method.  Its own arguments are pure.
		r = self.r
		for iTry in range(4):
			iWhich = r.randrange(8)
			if iWhich == 0 and self.aSets:
				szText = self.SetCall(cScope)
				if szText:
					return szText
			cObj = self.ObjectExpr(cScope)
			if iWhich == 1 and cObj:
				szObj, cClass, bConst, szCat = cObj
				aLog = [m for m in cClass.AllMethods() if m.szKind == 'log']
				if aLog:
					m = r.choice(aLog)
					return '%s.%s(%s)' % (szObj, m.szName, self.ArgFor(cScope, m.szParam))
			if iWhich == 2 and cObj and cObj[1].Polymorphic():
				szObj, cClass, bConst, szCat = cObj
				szV = r.choice(sorted(cClass.dVirtuals))
				cDecl, szDefault = cClass.dVirtuals[szV]
				szArg = '' if szDefault and r.random() < 0.4 else self.Pure(cScope, 1)
				if r.random() < 0.15:
					#A qualified call: no virtual dispatch.
					return '%s.%s::%s(%s)' % (szObj, cDecl.szName, szV, szArg if szArg or szDefault else self.Pure(cScope, 1))
				return '%s.%s(%s)' % (szObj, szV, szArg)
			if iWhich == 3 and cObj:
				szObj, cClass, bConst, szCat = cObj
				aLine = [cClass] + sorted(cClass.Ancestors(), key=lambda x: x.i)
				aMO = [x for x in aLine if x.bMemberOverloads]
				aCQ = [x for x in aLine if x.bConstPair]
				aRQ = [x for x in aLine if x.bRefPair]
				iKind = r.randrange(3)
				if iKind == 0 and aMO:
					szType = r.choice(['uint32_t', 'int64_t', 'uint8_t'])
					return '%s.mo%d((%s)%s)' % (szObj, r.choice(aMO).i, szType, self.Pure(cScope, 1))
				if iKind == 1 and aCQ:
					return '%s.cq%d()' % (szObj, r.choice(aCQ).i)
				if iKind == 2 and aRQ and not bConst:
					return ('%s.rq%d()' if r.random() < 0.5 else 'std::move(%s).rq%d()') % (szObj, r.choice(aRQ).i)
			if iWhich == 4 and self.aClasses:
				#A temporary's method: made, used and destroyed in the expression, in that order.
				c = r.choice(self.aClasses)
				szTemp = '%s(%s)' % (c.szName, self.Pure(cScope, 1))
				if c.bRefPair and r.random() < 0.5:
					return '%s.rq%d()' % (szTemp, c.i)
				aLog = [m for m in c.AllMethods() if m.szKind == 'log']
				if aLog:
					m = r.choice(aLog)
					return '%s.%s(%s)' % (szTemp, m.szName, self.ArgFor(cScope, m.szParam))
				return '%s.g%d()' % (szTemp, c.i)
			if iWhich == 5 and cObj and '+' in cObj[1].setOps:
				return '(%s + %s).g%d()' % (cObj[0], self.Pure(cScope, 1), cObj[1].i)
			if iWhich == 6 and cObj and '()' in cObj[1].setOps:
				return '%s(%s, %s)' % (cObj[0], self.Pure(cScope, 1), self.Pure(cScope, 1))
			if iWhich == 7 and self.aMakers:
				szF, c = r.choice(self.aMakers)
				return '%s(%s).g%d()' % (szF, self.Pure(cScope, 1), c.i)
			if self.iTry > 0 and r.random() < 0.3:
				szText = self.ThrowCall(cScope)
				if szText:
					return szText
			if self.F('member_pointers') and r.random() < 0.3:
				tUse = self.MemberPointerUse(cScope, True)
				if tUse and tUse[1]:
					return tUse[0]
			if self.F('templates') and r.random() < 0.3:
				szText = self.TemplateCall(cScope)
				if szText:
					return szText
			if self.F('lambdas') and r.random() < 0.3:
				szText = self.LambdaCall(cScope)
				if szText:
					return szText
		return None

	def ArgFor(self, cScope, szParam):
		if szParam == 'uint32_t':
			return self.Pure(cScope, 1)
		return '(%s)(%s)' % (szParam, self.Pure(cScope, 1))

	#Overload sets ------------------------------------------------------------------------------------------------------

	def MakeSets(self):
		r = self.r
		for iSet in range(r.randint(2, 6)):
			aParams = []
			setTypes = set()
			for szType in r.sample(ARITH, r.randint(0, 3)):
				aParams.append(CParam('arith', szType=szType))
			if self.aEnums and r.random() < 0.4:
				aParams.append(CParam('enum', cEnum=r.choice(self.aEnums)))
			if self.aClasses and r.random() < 0.8:
				#Classes from one line of descent, each with one way of passing it, or a pair the rules rank; half the
				#time, where a class converts to another, that one's line.
				aTargets = [x.tConv[0] for x in self.aClasses if x.tConv]
				c = r.choice(aTargets) if aTargets and r.random() < 0.5 else r.choice(self.aClasses)
				aLine = [c] + sorted([a for a in c.Ancestors() if not a.VirtualBases() and len(a.aBases) <= 1], key=lambda a: -a.i)
				aLine = [x for x in aLine if len(x.aBases) <= 1]
				szStyle = r.choice(['cref', 'cref', 'val', 'pair'] if self.F('references') else ['cref', 'val'])
				for cP in r.sample(aLine, min(len(aLine), r.randint(1, 3))):
					if szStyle == 'pair' and r.random() < 0.5:
						for szHow in r.choice([('ref', 'cref'), ('cref', 'rref')]):
							aParams.append(CParam('class', cClass=cP, szHow=szHow))
					else:
						aParams.append(CParam('class', cClass=cP, szHow='val' if szStyle == 'val' else 'cref'))
			if self.F('conversions') and r.random() < 0.3:
				aConv = [c for c in self.aClasses if c.Converts() and not any(p.szKind == 'class' and p.cClass is c for p in aParams)]
				if aConv and not any(p.szKind == 'arith' for p in aParams):
					aParams.append(CParam('class', cClass=r.choice(aConv), szHow='cref'))
			if len(aParams) < 2:
				aParams.append(CParam('arith', szType=r.choice([t for t in ARITH if not any(p.szType == t for p in aParams)])))
			aCands = [(p, self.Lit() if self.F('defaults') and r.random() < 0.3 else None) for p in aParams]
			self.aSets.append(('ov%d' % iSet, aCands))

	def EmitSets(self):
		for szName, aCands in self.aSets:
			for cParam, szDefault in aCands:
				if cParam.szKind == 'class':
					szUse = 'x.g%d()' % cParam.cClass.i
				else:
					szUse = '(uint32_t)x'
				szSecond = ', uint32_t y = %s' % szDefault if szDefault else ''
				self.Emit('static uint32_t %s(%s x%s)' % (szName, cParam.Text(), szSecond))
				self.Emit('{')
				self.Emit('Mix(%s);' % self.Id(), 1)
				self.Emit('return (uint32_t)(%s * %s%s);' % (szUse, self.Lit(), ' + y' if szDefault else ''), 1)
				self.Emit('}')
				self.Emit('')

	def SetCall(self, cScope):
		#A call of an overload set, aimed at one candidate; None if no argument the generator makes resolves for sure.
		r = self.r
		szName, aCands = r.choice(self.aSets)
		aParams = [p for p, d in aCands]
		for iTry in range(6):
			cArg = self.ArgAt(cScope, r.choice(aParams))
			if cArg is None:
				continue
			i = Resolve(cArg, aParams)
			if i is None or (cArg.szKind == 'arith' and aParams[i].szKind == 'class' and aParams[i].szHow == 'val'):
				continue
			szDefault = aCands[i][1]
			szSecond = ', ' + self.Pure(cScope, 1) if szDefault and r.random() < 0.5 else ''
			return '%s(%s%s)' % (szName, cArg.szText, szSecond)
		return None

	def ArgAt(self, cScope, cParam):
		#An argument meant for cParam (Resolve says what it calls).
		r = self.r
		if cParam.szKind == 'arith':
			aVars = [v for v in cScope.All() if v[1] == 'arith' and v[2] == cParam.szType]
			if aVars and r.random() < 0.5:
				return CArg('arith', r.choice(aVars)[0], szType=cParam.szType)
			return CArg('arith', '(%s)%s' % (cParam.szType, self.Pure(cScope, 1)), szType=cParam.szType)
		if cParam.szKind == 'enum':
			cEnum = cParam.cEnum
			aVars = [v for v in cScope.All() if v[1] == 'enum' and v[2] is cEnum]
			szText = r.choice(aVars)[0] if aVars and r.random() < 0.5 else cEnum.Value(r.randrange(len(cEnum.aiValues)))
			return CArg('enum', szText, cEnum=cEnum)
		c = cParam.cClass
		if self.F('conversions') and r.random() < 0.5:
			#An object of another class whose conversion function gives a c (Resolve says whether it binds).
			aConv = [(v[0], v[2], v[1] == 'cobj') for v in cScope.All() if v[1] in ('obj', 'cobj', 'ref')]
			aConv += [(szName, cClass, False) for szName, cClass in self.aGlobalObjects]
			aConv = [o for o in aConv if not o[1].IsA(c) and len(o[1].Conversions()) == 1 and o[1].Conversions()[0][0].IsA(c)]
			if aConv:
				szName, cClass, bConst = r.choice(aConv)
				return CArg('class', szName, cClass=cClass, szCat='clval' if bConst else 'lval')
		if cParam.szHow in ('cref', 'rref') and c.Converts() and self.F('conversions') and r.random() < 0.3:
			szType = r.choice(['uint32_t', 'uint16_t', 'int16_t', 'uint8_t'])
			return CArg('arith', '(%s)%s' % (szType, self.Pure(cScope, 1)), szType=szType)
		cObj = self.ObjectExpr(cScope, cParam.szHow in ('ref', 'rref'), c)
		if cParam.szHow == 'rref' or (cParam.szHow != 'ref' and (cObj is None or r.random() < 0.3)):
			if cObj and cParam.szHow == 'rref' and r.random() < 0.5:
				return CArg('class', 'std::move(%s)' % cObj[0], cClass=cObj[1], szCat='xval')
			#A prvalue: by value it may be elided into the parameter, so it is quiet.
			aMade = [x for x in self.aClasses if x.IsA(c)]
			cMade = r.choice(aMade)
			szQuiet = ', true' if cParam.szHow == 'val' else ''
			return CArg('class', '%s(%s%s)' % (cMade.szName, self.Pure(cScope, 1), szQuiet), cClass=cMade, szCat='prval')
		if cObj is None:
			return None
		return CArg('class', cObj[0], cClass=cObj[1], szCat=cObj[3])

	#Classes ------------------------------------------------------------------------------------------------------------

	def MakeEnums(self):
		r = self.r
		if not self.F('enums'):
			return
		for i in range(r.randint(1, 3)):
			szUnder = r.choice(['uint8_t', 'int8_t', 'uint16_t', 'int16_t', 'uint32_t', 'int32_t'])
			bSigned = szUnder.startswith('int')
			iBits = {'uint8_t': 8, 'int8_t': 8, 'uint16_t': 16, 'int16_t': 16, 'uint32_t': 32, 'int32_t': 32}[szUnder]
			iLow, iHigh = (-(1 << (iBits - 1)), (1 << (iBits - 1)) - 1) if bSigned else (0, (1 << iBits) - 1)
			aiValues = sorted(set(r.randint(iLow, iHigh) if r.random() < 0.5 else r.choice([iLow, iHigh, 0, 1]) for j in range(r.randint(2, 5))))
			self.aEnums.append(CEnum(i, szUnder, r.random() < 0.6, aiValues))

	def EmitEnums(self):
		for e in self.aEnums:
			self.Emit('enum %s%s : %s' % ('class ' if e.bScoped else '', e.szName, e.szUnder))
			self.Emit('{')
			for j, iValue in enumerate(e.aiValues):
				szValue = '%d' % iValue if iValue >= 0 else '(%d - 1)' % (iValue + 1)		#No literal past int's range.
				if abs(iValue) > 0x7FFF:
					szValue = '(%s)%s' % (e.szUnder, ('0x%Xu' % (iValue & 0xFFFFFFFF)))
				self.Emit('%s = %s,' % (e.aszValues[j], szValue), 1)
			self.Emit('};')
			self.Emit('')

	def MakeClasses(self):
		r = self.r
		for i in range(r.randint(3, 8)):
			c = CClass(i)
			aRoots = [x for x in self.aClasses if not x.aBases]
			if self.aClasses and self.F('inheritance') and r.random() < 0.7:
				if self.F('virtual_bases') and r.random() < 0.3 and len(aRoots) >= 1:
					#A diamond on a virtual base: two classes each : virtual R, joined below by one with both.
					cR = r.choice(aRoots)
					aSides = [x for x in self.aClasses if x.aBases == [(cR, True)]]
					if len(aSides) >= 2 and self.F('multiple') and r.random() < 0.5:
						c.aBases = [(s, False) for s in r.sample(aSides, 2)]
					else:
						c.aBases = [(cR, True)]
				elif self.F('multiple') and len(aRoots) >= 2 and r.random() < 0.25:
					#Two bases from different roots, sharing nothing.
					aLines = [x for x in self.aClasses if len(x.aBases) <= 1 and not x.VirtualBases()]
					cA = r.choice(aLines)
					aOthers = [x for x in aLines if not (x.Ancestors() | {x}) & (cA.Ancestors() | {cA})]
					c.aBases = [(cA, False), (r.choice(aOthers), False)] if aOthers else [(cA, False)]
				else:
					aSingle = [x for x in self.aClasses if len(x.aBases) <= 1 and not x.VirtualBases()]
					if aSingle:
						c.aBases = [(r.choice(aSingle), False)]
			for j in range(r.randint(1, 3)):
				szType = r.choice(ARITH + ([e.szName for e in self.aEnums] if self.aEnums else []))
				c.aFields.append(('f%d_%d' % (i, j), szType))
			aMemberable = [x for x in self.aClasses if x.bLogged and x not in c.Ancestors()]
			if aMemberable and r.random() < 0.3:
				c.aMembers.append(('m%d' % i, r.choice(aMemberable)))
				if self.F('conversions') and r.random() < 0.5 and not any(a.tConv for a in c.Ancestors()):
					c.tConv = (c.aMembers[0][1], r.choice(['lref', 'rref', 'val']), c.aMembers[0][0])
			c.bLogged = r.random() < 0.7 or not c.aBases
			c.bExplicit = r.random() < 0.3 or not self.F('conversions')
			c.bDefault = r.random() < 0.5
			#Virtual functions: a root may declare them; a class below overrides some; one with two bases overrides all
			#its bases' (a function overridden on both sides of a diamond needs one final overrider).
			for cBase, bVirtual in c.aBases:
				for szV, tDecl in cBase.dVirtuals.items():
					c.dVirtuals[szV] = tDecl
			if self.F('virtual') and not c.aBases and r.random() < 0.6:
				for j in range(r.randint(1, 3)):
					szDefault = self.Lit() if self.F('defaults') and r.random() < 0.5 else None
					c.aDeclared.append(('vf%d_%d' % (i, j), szDefault))
			elif c.dVirtuals:
				for szV in sorted(c.dVirtuals):
					if len(c.aBases) > 1 or c.VirtualBases() or r.random() < 0.5:
						cDecl, szOld = c.dVirtuals[szV]
						szDefault = (self.Lit() if r.random() < 0.5 else szOld) if szOld else None
						c.aDeclared.append((szV, szDefault))
			for szV, szDefault in c.aDeclared:
				c.dVirtuals[szV] = (c, szDefault)
			c.aMethods.append(CMethod('lk%d' % i, 'log', r.choice(['uint32_t', 'int64_t', 'uint16_t'])))
			c.aMethods.append(CMethod('mt%d' % i, 'mut', 'uint32_t'))
			c.bConstPair = self.F('overloads') and r.random() < 0.4
			c.bRefPair = self.F('references') and r.random() < 0.3
			c.bMemberOverloads = self.F('overloads') and r.random() < 0.4
			c.bStatic = r.random() < 0.3
			if self.F('operators'):
				for szOp in ['+', '==', '+=', '[]', '()', 'bool', 'u32', '-', '++']:
					if r.random() < 0.3:
						c.setOps.add(szOp)
				if 'bool' in c.setOps and 'u32' in c.setOps:
					c.setOps.discard('bool')
			if not self.F('conversions'):
				c.setOps.discard('u32')
			self.aClasses.append(c)

	def EmitClass(self, c):
		r = self.r
		szN = c.szName
		szBases = ', '.join(('virtual ' if bVirtual else '') + b.szName for b, bVirtual in c.aBases)
		self.Emit('struct %s%s' % (szN, (' : ' + szBases) if szBases else ''))
		self.Emit('{')
		for szF, szType in c.aFields:
			self.Emit('%s %s;' % (szType, szF), 1)
		for szM, cM in c.aMembers:
			self.Emit('%s %s;' % (cM.szName, szM), 1)
		szK = 'k%d_' % c.i
		if c.bLogged:
			self.Emit('uint32_t %sborn;' % szK, 1)
			self.Emit('bool %secho;' % szK, 1)
			self.Emit('bool %squiet;' % szK, 1)
		if c.bStatic:
			self.Emit('static uint32_t s%d;' % c.i, 1)
		#Constructor from uint32_t; q makes it quiet (destroyed where a copy might have been elided).
		aInit = []
		aDirect = [b for b, bVirtual in c.aBases]
		for cV in sorted(c.VirtualBases(), key=lambda x: x.i):
			if cV not in aDirect:
				aInit.append('%s((uint32_t)(v ^ %s), q)' % (cV.szName, self.Lit()))
		for cB in aDirect:
			aInit.append('%s((uint32_t)(v + %s), q)' % (cB.szName, self.Lit()))
		for szF, szType in c.aFields:
			aInit.append('%s(%s)' % (szF, self.Cast(szType, 'v * %s' % self.Lit())))
		for szM, cM in c.aMembers:
			aInit.append('%s((uint32_t)(v ^ %s), q)' % (szM, self.Lit()))
		if c.bLogged:
			aInit += ['%sborn(v)' % szK, '%secho(false)' % szK, '%squiet(q)' % szK]
		szQ = 'bool q = false' if True else ''
		self.Emit('%s%s(uint32_t v, %s)%s' % ('explicit ' if c.bExplicit else '', szN, szQ, (' : ' + ', '.join(aInit)) if aInit else ''), 1)
		self.Emit('{', 1)
		self.Emit('(void)q;', 2)
		self.Emit('Mix(%s ^ v);' % self.Id(), 2)
		if c.Polymorphic() and r.random() < 0.5:
			#A virtual call while it is made: this class's own, or its base's, never one further down.
			szV = r.choice(sorted(c.dVirtuals))
			self.Emit('Mix(this->%s(%s));' % (szV, self.Lit()), 2)
		self.Emit('}', 1)
		if c.bDefault:
			#A default constructor that delegates.
			self.Emit('%s() : %s(%s)' % (szN, szN, self.Lit()), 1)
			self.Emit('{', 1)
			self.Emit('}', 1)
		if c.bLogged:
			for szFrom, szMove in (('const %s& o' % szN, False), ('%s&& o' % szN, True)):
				aInit = []
				for cV in sorted(c.VirtualBases(), key=lambda x: x.i):
					if cV not in aDirect:
						aInit.append('%s(%s)' % (cV.szName, 'std::move(o)' if szMove else 'o'))
				for cB in aDirect:
					aInit.append('%s(%s)' % (cB.szName, 'std::move(o)' if szMove else 'o'))
				aInit += ['%s(o.%s)' % (szF, szF) for szF, szType in c.aFields]
				aInit += ['%s(%s)' % (szM, ('std::move(o.%s)' if szMove else 'o.%s') % szM) for szM, cM in c.aMembers]
				aInit += ['%sborn(o.%sborn)' % (szK, szK), '%secho(true)' % szK, '%squiet(o.%squiet)' % (szK, szK)]
				self.Emit('%s(%s) : %s' % (szN, szFrom, ', '.join(aInit)), 1)
				self.Emit('{', 1)
				self.Emit('}', 1)
			self.Emit('%s& operator=(const %s& o)' % (szN, szN), 1)
			self.Emit('{', 1)
			for cB in aDirect:
				self.Emit('%s::operator=(o);' % cB.szName, 2)
			for szF, szType in c.aFields:
				self.Emit('%s = o.%s;' % (szF, szF), 2)
			for szM, cM in c.aMembers:
				self.Emit('%s = o.%s;' % (szM, szM), 2)
			self.Emit('return *this;', 1 + 1)
			self.Emit('}', 1)
			self.Emit('%s~%s()' % ('virtual ' if c.Polymorphic() and not c.aBases else '', szN), 1)
			self.Emit('{', 1)
			self.Emit('if (!%secho)' % szK, 2)
			self.Emit('{', 2)
			self.Emit('if (%squiet)' % szK, 3)
			self.Emit('{', 3)
			self.Emit('Sum(%s ^ %sborn);' % (self.Id(), szK), 4)
			self.Emit('}', 3)
			self.Emit('else', 3)
			self.Emit('{', 3)
			self.Emit('Mix(%s ^ g%d());' % (self.Id(), c.i), 4)
			if c.Polymorphic() and r.random() < 0.5:
				self.Emit('Mix(this->%s(%s));' % (r.choice(sorted(c.dVirtuals)), self.Lit()), 4)
			self.Emit('}', 3)
			self.Emit('}', 2)
			self.Emit('}', 1)
		elif c.Polymorphic() and not c.aBases:
			self.Emit('virtual ~%s()' % szN, 1)
			self.Emit('{', 1)
			self.Emit('}', 1)
		#Its getter, pure: its fields and its bases' getters.
		aParts = ['(uint32_t)%s' % szF for szF, szType in c.aFields] + ['%s::g%d()' % (b.szName, b.i) for b, bVirtual in c.aBases]
		aParts += ['%s.g%d()' % (szM, cM.i) for szM, cM in c.aMembers]
		self.Emit('uint32_t get() const', 1)
		self.Emit('{', 1)
		self.Emit('return g%d();' % c.i, 2)
		self.Emit('}', 1)
		self.Emit('uint32_t g%d() const' % c.i, 1)
		self.Emit('{', 1)
		self.Emit('return (uint32_t)(%s);' % ' + '.join('(%s * %s)' % (p, self.Lit()) for p in aParts), 2)
		self.Emit('}', 1)
		for szV, szDefault in c.aDeclared:
			szParam = 'uint32_t x' + (' = %s' % szDefault if szDefault else '')
			self.Emit('%s%s(%s) const%s' % ('virtual uint32_t ' if not c.aBases else 'uint32_t ', szV, szParam, ' override' if c.aBases else ''), 1)
			self.Emit('{', 1)
			self.Emit('Mix(%s ^ x);' % self.Id(), 2)
			self.Emit('return (uint32_t)(x * %s + g%d());' % (self.Lit(), c.i), 2)
			self.Emit('}', 1)
		for m in c.aMethods:
			if m.szKind == 'log':
				self.Emit('uint32_t %s(%s x) const' % (m.szName, m.szParam), 1)
				self.Emit('{', 1)
				self.Emit('Mix(%s ^ (uint32_t)x);' % self.Id(), 2)
				self.Emit('return (uint32_t)((uint32_t)x + g%d());' % c.i, 2)
				self.Emit('}', 1)
			else:
				self.Emit('void %s(%s x)' % (m.szName, m.szParam), 1)
				self.Emit('{', 1)
				for szF, szType in c.aFields:
					if r.random() < 0.7:
						self.Emit('%s = %s;' % (szF, self.Cast(szType, '(uint32_t)%s ^ (x * %s)' % (szF, self.Lit()))), 2)
				if c.bStatic:
					self.Emit('s%d = (uint32_t)(s%d ^ x);' % (c.i, c.i), 2)
				self.Emit('}', 1)
		if c.bMemberOverloads:
			for szType in ('uint32_t', 'int64_t', 'uint8_t'):
				self.Emit('uint32_t mo%d(%s x) const' % (c.i, szType), 1)
				self.Emit('{', 1)
				self.Emit('Mix(%s);' % self.Id(), 2)
				self.Emit('return (uint32_t)((uint32_t)x ^ g%d());' % c.i, 2)
				self.Emit('}', 1)
		if c.bConstPair:
			for szConst in (' const', ''):
				self.Emit('uint32_t cq%d()%s' % (c.i, szConst), 1)
				self.Emit('{', 1)
				self.Emit('Mix(%s);' % self.Id(), 2)
				self.Emit('return g%d();' % c.i, 2)
				self.Emit('}', 1)
		if c.bRefPair:
			for szRef in (' &', ' &&'):
				self.Emit('uint32_t rq%d()%s' % (c.i, szRef), 1)
				self.Emit('{', 1)
				self.Emit('Mix(%s);' % self.Id(), 2)
				self.Emit('return g%d();' % c.i, 2)
				self.Emit('}', 1)
		if c.bStatic:
			self.Emit('static uint32_t sf%d(uint32_t x)' % c.i, 1)
			self.Emit('{', 1)
			self.Emit('return (uint32_t)(x * %s + s%d);' % (self.Lit(), c.i), 2)
			self.Emit('}', 1)
		self.EmitMemberOps(c)
		self.Emit('};')
		if c.bStatic:
			self.Emit('uint32_t %s::s%d = %s;' % (szN, c.i, self.Lit()))
		self.EmitFreeOps(c)
		self.Emit('')

	def EmitMemberOps(self, c):
		i = c.i
		if '+=' in c.setOps and c.aFields:
			szF, szType = c.aFields[0]
			self.Emit('%s& operator+=(uint32_t x)' % c.szName, 1)
			self.Emit('{', 1)
			self.Emit('%s = %s;' % (szF, self.Cast(szType, '(uint32_t)%s + x' % szF)), 2)
			self.Emit('return *this;', 2)
			self.Emit('}', 1)
		if '[]' in c.setOps:
			self.Emit('uint32_t operator[](uint32_t x) const', 1)
			self.Emit('{', 1)
			self.Emit('return (uint32_t)(g%d() >> (x & 31u));' % i, 2)
			self.Emit('}', 1)
		if '()' in c.setOps:
			self.Emit('uint32_t operator()(uint32_t x, uint32_t y) const', 1)
			self.Emit('{', 1)
			self.Emit('Mix(%s ^ x);' % self.Id(), 2)
			self.Emit('return (uint32_t)(x * y + g%d());' % i, 2)
			self.Emit('}', 1)
		if 'bool' in c.setOps:
			self.Emit('explicit operator bool() const', 1)
			self.Emit('{', 1)
			self.Emit('return (g%d() & 1u) != 0u;' % i, 2)
			self.Emit('}', 1)
		if 'u32' in c.setOps:
			self.Emit('operator uint32_t() const', 1)
			self.Emit('{', 1)
			self.Emit('return (uint32_t)(g%d() ^ %s);' % (i, self.Lit()), 2)
			self.Emit('}', 1)
		if c.tConv:
			cM, szConv, szMember = c.tConv
			self.Emit({'lref': 'operator %s&()', 'rref': 'operator %s&&()', 'val': 'operator %s() const'}[szConv] % cM.szName, 1)
			self.Emit('{', 1)
			self.Emit('Mix(%s);' % self.Id(), 2)
			self.Emit('return %s;' % ('std::move(%s)' % szMember if szConv == 'rref' else szMember), 2)
			self.Emit('}', 1)
		if '-' in c.setOps:
			self.Emit('uint32_t operator-() const', 1)
			self.Emit('{', 1)
			self.Emit('return (uint32_t)(0u - g%d());' % i, 2)
			self.Emit('}', 1)
		if '++' in c.setOps and c.aFields:
			szF, szType = c.aFields[-1]
			self.Emit('%s& operator++()' % c.szName, 1)
			self.Emit('{', 1)
			self.Emit('%s = %s;' % (szF, self.Cast(szType, '(uint32_t)%s + 1u' % szF)), 2)
			self.Emit('return *this;', 2)
			self.Emit('}', 1)
			self.Emit('%s operator++(int)' % c.szName, 1)
			self.Emit('{', 1)
			self.Emit('%s old(*this);' % c.szName, 2)
			self.Emit('++*this;', 2)
			self.Emit('return old;', 2)
			self.Emit('}', 1)

	def EmitFreeOps(self, c):
		if '+' in c.setOps:
			#Returns a quiet prvalue: it may be elided into what it initialises.
			self.Emit('static %s operator+(const %s& a, uint32_t x)' % (c.szName, c.szName))
			self.Emit('{')
			self.Emit('return %s((uint32_t)(a.g%d() + x), true);' % (c.szName, c.i), 1)
			self.Emit('}')
		if '==' in c.setOps:
			self.Emit('static bool operator==(const %s& a, const %s& b)' % (c.szName, c.szName))
			self.Emit('{')
			self.Emit('return a.g%d() == b.g%d();' % (c.i, c.i), 1)
			self.Emit('}')

	def MakeFunctions(self):
		r = self.r
		for i in range(r.randint(1, 3)):
			self.aPure.append('pf%d' % i)
		for c in self.aClasses:
			if self.F('references') and r.random() < 0.3:
				self.aRefFns.append(('rf%d' % c.i, c))
			if self.F('references') and r.random() < 0.3:
				self.aPicks.append(('pick%d' % c.i, c))
			if r.random() < 0.4:
				self.aMakers.append(('make%d' % c.i, c))

	def EmitFunctions(self):
		cScope = CScope()
		cScope.aVars = [('a', 'arith', 'uint32_t'), ('b', 'arith', 'uint32_t')]
		#Each helper uses only those above it, and no object: arithmetic on its parameters and the globals.
		aAll = self.aPure
		self.bPlain = True
		for i, szName in enumerate(aAll):
			self.aPure = aAll[:i]
			self.Emit('static uint32_t %s(uint32_t a, uint32_t b)' % szName)
			self.Emit('{')
			self.Emit('return %s;' % self.Pure(cScope, 2), 1)
			self.Emit('}')
			self.Emit('')
		self.aPure = aAll
		self.bPlain = False
		for szName, c in self.aRefFns:
			self.Emit('static void %s(uint32_t& x, %s& k)' % (szName, c.szName))
			self.Emit('{')
			self.Emit('x = (uint32_t)(x * %s + k.g%d());' % (self.Lit(), c.i), 1)
			self.Emit('k.mt%d(x);' % c.i, 1)
			self.Emit('}')
			self.Emit('')
		for szName, c in self.aPicks:
			self.Emit('static %s& %s(%s& a, %s& b, uint32_t x)' % (c.szName, szName, c.szName, c.szName))
			self.Emit('{')
			self.Emit('return (x & 1u) != 0u ? a : b;', 1)
			self.Emit('}')
			self.Emit('')
		for szName, c in self.aMakers:
			#Returned by value: the object is quiet, as its copy may be elided (RVO, or NRVO for a named one).  Its mt<i>
			#only for a class without a static member, which mt<i> changes: a maker is called in expressions beside
			#sf<i>, which reads it, in either order (set g seed 2229 under UBSan).
			self.Emit('static %s %s(uint32_t x)' % (c.szName, szName))
			self.Emit('{')
			if self.r.random() < 0.5 and not c.bStatic:
				self.Emit('%s k(x, true);' % c.szName, 1)
				self.Emit('k.mt%d(%s);' % (c.i, self.Lit()), 1)
				self.Emit('return k;', 1)
			else:
				self.Emit('return %s((uint32_t)(x ^ %s), true);' % (c.szName, self.Lit()), 1)
			self.Emit('}')
			self.Emit('')

	#Statements ---------------------------------------------------------------------------------------------------------

	def Block(self, cScope, iIndent, iBudget, iDepth):
		self.Emit('{', iIndent)
		cInner = CScope(cScope)
		for i in range(iBudget):
			self.Statement(cInner, iIndent + 1, iDepth)
		self.Emit('}', iIndent)

	def Statement(self, cScope, iIndent, iDepth):
		r = self.r
		iWhich = r.randrange(20)
		def E(szLine):
			self.Emit(szLine, iIndent)
		if iWhich < 2:
			szType = r.choice(ARITH)
			szName = self.Name('l')
			szE, b = self.Expr(cScope, 2, True)
			E('%s %s = (%s)(%s);' % (szType, szName, szType, szE))
			cScope.aVars.append((szName, 'arith', szType))
			return
		if iWhich < 5 and self.aClasses:
			self.ObjectDecl(cScope, iIndent)
			return
		if iWhich < 7:
			aVars = [v for v in cScope.All() if v[1] == 'arith'] + [(g[0], 'arith', g[1]) for g in self.aGlobals]
			if aVars:
				szName, szKind, szType = r.choice(aVars)
				szE, b = self.Expr(cScope, 2, True)
				if szType in ('uint32_t', 'uint64_t') and r.random() < 0.4:
					E('%s %s= %s;' % (szName, r.choice(['+', '^', '*', '-', '|']), szE))
				else:
					E('%s = (%s)(%s);' % (szName, szType, szE))
				return
		if iWhich < 10:
			szE, b = self.Expr(cScope, 2, True)
			E('Mix(%s);' % szE)
			return
		if iWhich < 12:
			cObj = self.ObjectExpr(cScope, True)
			if cObj:
				szObj, c, bConst, szCat = cObj
				iKind = r.randrange(6)
				aFields = c.AllFields()
				if iKind == 0 and aFields:
					szF, szType = r.choice(aFields)
					if szType in ARITH:
						E('%s.%s = (%s)(%s);' % (szObj, szF, szType, self.Pure(cScope, 2)))
						return
				if iKind == 1 and '+=' in c.setOps:
					E('%s += %s;' % (szObj, self.Pure(cScope, 1)))
					return
				if iKind == 2 and '++' in c.setOps:
					E(('++%s;' if r.random() < 0.5 else '%s++;') % szObj)
					return
				aMut = [m for m in c.AllMethods() if m.szKind == 'mut']
				if aMut:
					E('%s.%s(%s);' % (szObj, r.choice(aMut).szName, self.Pure(cScope, 1)))
					return
		if iWhich < 13 and self.aRefFns:
			szF, c = r.choice(self.aRefFns)
			aX = [v for v in cScope.All() if v[1] == 'arith' and v[2] == 'uint32_t']
			cObj = self.ObjectExpr(cScope, True, c)
			if aX and cObj:
				E('%s(%s, %s);' % (szF, r.choice(aX)[0], cObj[0]))
				return
		if iWhich < 14 and iDepth > 0:
			E('if (%s)' % self.Condition(cScope))
			self.Block(cScope, iIndent, r.randint(1, 3), iDepth - 1)
			if r.random() < 0.5:
				E('else')
				self.Block(cScope, iIndent, r.randint(1, 3), iDepth - 1)
			return
		if iWhich < 15 and iDepth > 0:
			szI = self.Name('i')
			E('for (uint32_t %s = 0u; %s < %du; %s++)' % (szI, szI, r.randint(1, 3), szI))
			cLoop = CScope(cScope)
			cLoop.aVars.append((szI, 'loop', 'uint32_t'))
			bWas = self.bInLoop
			self.bInLoop = True
			self.Block(cLoop, iIndent, r.randint(1, 3), iDepth - 1)
			self.bInLoop = bWas
			return
		if iWhich < 16 and iDepth > 0 and self.aEnums:
			self.Switch(cScope, iIndent, iDepth)
			return
		if iWhich < 17 and iDepth > 0:
			#A block of its own: what it makes is destroyed at its end, last made first.
			self.Block(cScope, iIndent, r.randint(1, 4), iDepth - 1)
			return
		if iWhich < 18 and self.aTests and not self.bInLoop and self.iTestCalls < 1:
			#One call of an earlier test, not in a loop, so the calls don't multiply.
			self.iTestCalls += 1
			E('%s(%s);' % (r.choice(self.aTests), self.Pure(cScope, 1)))
			return
		if iWhich < 19:
			szText = self.Feature11b(cScope, iIndent, iDepth)
			if szText is not False:
				return
		szE, b = self.Expr(cScope, 2, True)
		E('Mix(%s);' % szE)

	def Condition(self, cScope):
		r = self.r
		cObj = self.ObjectExpr(cScope)
		if cObj and 'bool' in cObj[1].setOps and r.random() < 0.5:
			return '%s%s' % ('!' if r.random() < 0.5 else '', cObj[0])
		if cObj and '==' in cObj[1].setOps and r.random() < 0.3:
			cOther = self.ObjectExpr(cScope, False, cObj[1])
			if cOther and cOther[1] is cObj[1]:
				return '%s == %s' % (cObj[0], cOther[0])
		return '(%s & %s) != 0u' % (self.Pure(cScope, 2), self.Lit())

	def Switch(self, cScope, iIndent, iDepth):
		r = self.r
		e = r.choice(self.aEnums)
		aVars = [v for v in cScope.All() if v[1] == 'enum' and v[2] is e]
		if aVars:
			szOn = r.choice(aVars)[0]
		else:
			szOn = 'static_cast<%s>((%s)%s)' % (e.szName, e.szUnder, self.Pure(cScope, 1))
		self.Emit('switch (%s)' % szOn, iIndent)
		self.Emit('{', iIndent)
		for j in r.sample(range(len(e.aiValues)), r.randint(1, len(e.aiValues))):
			self.Emit('case %s:' % e.Value(j), iIndent)
			self.Block(cScope, iIndent + 1, r.randint(1, 2), iDepth - 1)
			self.Emit('break;', iIndent + 1)
		self.Emit('default:', iIndent)
		self.Emit('break;', iIndent + 1)
		self.Emit('}', iIndent)

	def ObjectDecl(self, cScope, iIndent):
		r = self.r
		#A class with a conversion function to a class more often, for the calls that use it (ArgAt).
		aConverting = [x for x in self.aClasses if x.tConv]
		c = r.choice(aConverting) if aConverting and r.random() < 0.3 else r.choice(self.aClasses)
		szName = self.Name('o')
		iWhich = r.randrange(10)
		def E(szLine):
			self.Emit(szLine, iIndent)
		aSame = [v for v in cScope.All() if v[1] in ('obj', 'cobj', 'ref') and v[2].IsA(c)]
		if iWhich == 0 and c.bDefault:
			E('%s %s;' % (c.szName, szName))
		elif iWhich == 1 and aSame:
			#A copy, by direct or copy initialisation, from a variable: a copy is made for sure.  From a derived one it
			#is sliced.
			szFrom = r.choice(aSame)[0]
			E(('%s %s(%s);' if r.random() < 0.5 else '%s %s = %s;') % (c.szName, szName, szFrom))
		elif iWhich == 2 and aSame and self.F('references'):
			szFrom = r.choice([v for v in aSame if v[1] != 'cobj'] or aSame)
			if szFrom[1] != 'cobj':
				E('%s %s(std::move(%s));' % (c.szName, szName, szFrom[0]))
			else:
				E('%s %s(%s);' % (c.szName, szName, szFrom[0]))
		elif iWhich == 3 and self.F('references'):
			#A reference: to a variable (a base's, if it is of a derived class), or a temporary whose life it extends.
			aAny = [v for v in cScope.All() if v[1] in ('obj', 'ref') and v[2].IsA(c)]
			if aAny and r.random() < 0.6:
				E('%s& %s = %s;' % (c.szName, szName, r.choice(aAny)[0]))
				cScope.aVars.append((szName, 'ref', c))
				return
			E('const %s& %s = %s(%s);' % (c.szName, szName, c.szName, self.Pure(cScope, 1)))
			cScope.aVars.append((szName, 'cobj', c))
			return
		elif iWhich == 4:
			aMakers = [(f, m) for f, m in self.aMakers if m is c]
			if aMakers:
				E('%s %s = %s(%s);' % (c.szName, szName, aMakers[0][0], self.Pure(cScope, 1)))
			else:
				E('const %s %s(%s);' % (c.szName, szName, self.Pure(cScope, 1)))
				cScope.aVars.append((szName, 'cobj', c))
				return
		elif iWhich == 5 and self.F('enums') and self.aEnums:
			e = r.choice(self.aEnums)
			szE = self.Name('e')
			E('%s %s = %s;' % (e.szName, szE, e.Value(r.randrange(len(e.aiValues)))))
			cScope.aVars.append((szE, 'enum', e))
			return
		elif iWhich in (7, 8) and self.ConvertedDecl(cScope, szName, E):
			return
		elif iWhich == 6 and aSame:
			#Assigned: copy assignment from a variable, or from a quiet prvalue.
			aTarget = [v for v in cScope.All() if v[1] == 'obj' and v[2] is c]
			if aTarget:
				szTo = r.choice(aTarget)[0]
				aMakers = [(f, m) for f, m in self.aMakers if m is c]
				if aMakers and r.random() < 0.5:
					E('%s = %s(%s);' % (szTo, aMakers[0][0], self.Pure(cScope, 1)))
				else:
					E('%s = %s;' % (szTo, r.choice(aSame)[0]))
				return
			E('%s %s(%s);' % (c.szName, szName, self.Pure(cScope, 1)))
		else:
			E('%s %s(%s);' % (c.szName, szName, self.Pure(cScope, 1)))
		cScope.aVars.append((szName, 'obj', c))

	def ConvertedDecl(self, cScope, szName, E):
		#A variable initialised from an object of another class through its conversion function to M, of M or a base
		#of it that the object isn't: a copy (copy initialisation, so the class's own constructors don't compete), a
		#const reference, a reference to what operator M& returns, or an rvalue reference to what operator M&& or
		#operator M returns.  False if no object converts.
		r = self.r
		aObjs = [(v[0], v[2], v[1] == 'cobj') for v in cScope.All() if v[1] in ('obj', 'cobj', 'ref')]
		aObjs += [(szN, cClass, False) for szN, cClass in self.aGlobalObjects]
		aObjs = [o for o in aObjs if len(o[1].Conversions()) == 1 and (not o[2] or o[1].Conversions()[0][1] == 'val')]
		if not aObjs:
			return False
		szFrom, cFrom, bConst = r.choice(aObjs)
		cTarget, szConv, szMember = cFrom.Conversions()[0]
		aClasses = [x for x in [cTarget] + sorted(cTarget.Ancestors(), key=lambda x: x.i) if not cFrom.IsA(x)]
		if not aClasses:
			return False
		c = r.choice(aClasses)
		aWays = ['copy', 'cref']
		if self.F('references'):
			aWays.append('ref' if szConv == 'lref' else 'rref')
		szWay = r.choice(aWays)
		if szWay == 'copy':
			E('%s %s = %s;' % (c.szName, szName, szFrom))
			cScope.aVars.append((szName, 'obj', c))
		elif szWay == 'cref':
			E('const %s& %s = %s;' % (c.szName, szName, szFrom))
			cScope.aVars.append((szName, 'cobj', c))
		else:
			E('%s%s %s = %s;' % (c.szName, '&' if szWay == 'ref' else '&&', szName, szFrom))
			cScope.aVars.append((szName, 'ref', c))
		return True

	def Feature11b(self, cScope, iIndent, iDepth):
		#A statement of step 11b's and 11c's features; False if none was written.
		r = self.r
		aWays = []
		if self.F('templates') and self.aTemplates:
			aWays.append(self.TemplateObject)
		if self.F('member_pointers') and self.aClasses:
			aWays.append(self.MemberPointerDecl)
		if self.F('lambdas'):
			aWays.append(self.LambdaDecl)
		if self.F('range_for'):
			aWays.append(self.RangeFor)
		if self.F('new') and self.aClasses and iDepth > 0:
			aWays.append(self.NewDelete)
		if self.F('constexpr'):
			aWays.append(self.ConstexprDecl)
		if self.F('exceptions') and iDepth > 0:
			aWays += [self.TryBlock] * 2
		if not aWays:
			return False
		return r.choice(aWays)(cScope, iIndent, iDepth)

	def UseVars(self, cScope, szKind):
		return [v for v in cScope.All() if v[1] == szKind]

	#Templates (11b) ----------------------------------------------------------------------------------------------------

	def MakeTemplates(self):
		r = self.r
		self.aTemplates = []		#Class templates: (name, [(T, N) instances the program may use]).
		self.aTw = []				#template <typename T> uint32_t tw(T)
		self.aTg = []				#template <typename T> uint32_t tg(const T&)
		self.aTv = []				#tv(uint32_t) and template tv(T)
		self.aTp = []				#tp(T) and tp(T*)
		self.aFw = []				#(name, sink, CClass): forwarding to sink(const C&) and sink(C&&)
		self.aVs = []				#variadic, pure
		self.aAp = []				#template <typename F> uint32_t ap(F, uint32_t): calls a callable twice
		if not self.F('templates'):
			return
		for i in range(r.randint(1, 2)):
			self.aTw.append('tw%d' % i)
		if self.aClasses:
			self.aTg.append('tg0')
		self.aTv.append('tv0')
		self.aTp.append('tp0')
		if self.aClasses and self.F('references'):
			self.aFw.append(('fw0', 'sink0', r.choice(self.aClasses)))
		self.aVs.append('vs0')
		if self.F('lambdas'):
			self.aAp.append('ap0')
		self.aTemplates.append('B0')

	def EmitTemplates(self):
		if not self.F('templates'):
			return
		for szName in self.aTw:
			self.Emit('template <typename T>')
			self.Emit('static uint32_t %s(T x)' % szName)
			self.Emit('{')
			self.Emit('Mix(%s);' % self.Id(), 1)
			self.Emit('return (uint32_t)((uint32_t)x * %s);' % self.Lit(), 1)
			self.Emit('}')
			self.Emit('')
		for szName in self.aTg:
			self.Emit('template <typename T>')
			self.Emit('static uint32_t %s(const T& k)' % szName)
			self.Emit('{')
			self.Emit('Mix(%s);' % self.Id(), 1)
			self.Emit('return (uint32_t)(k.get() ^ %s);' % self.Lit(), 1)
			self.Emit('}')
			self.Emit('')
		for szName in self.aTv:
			#A template and a function that isn't, the same for uint32_t: the one that isn't is chosen.
			self.Emit('static uint32_t %s(uint32_t x)' % szName)
			self.Emit('{')
			self.Emit('Mix(%s);' % self.Id(), 1)
			self.Emit('return (uint32_t)(x + %s);' % self.Lit(), 1)
			self.Emit('}')
			self.Emit('template <typename T>')
			self.Emit('static uint32_t %s(T x)' % szName)
			self.Emit('{')
			self.Emit('Mix(%s);' % self.Id(), 1)
			self.Emit('return (uint32_t)((uint32_t)x * %s);' % self.Lit(), 1)
			self.Emit('}')
			self.Emit('')
		for szName in self.aTp:
			#Partial ordering: T* is more specialised than T.
			self.Emit('template <typename T>')
			self.Emit('static uint32_t %s(T x)' % szName)
			self.Emit('{')
			self.Emit('(void)x;', 1)
			self.Emit('Mix(%s);' % self.Id(), 1)
			self.Emit('return %s;' % self.Lit(), 1)
			self.Emit('}')
			self.Emit('template <typename T>')
			self.Emit('static uint32_t %s(T* x)' % szName)
			self.Emit('{')
			self.Emit('Mix(%s);' % self.Id(), 1)
			self.Emit('return (uint32_t)((uint32_t)*x * %s);' % self.Lit(), 1)
			self.Emit('}')
			self.Emit('')
		for szName, szSink, c in self.aFw:
			self.Emit('static uint32_t %s(const %s& k)' % (szSink, c.szName))
			self.Emit('{')
			self.Emit('Mix(%s);' % self.Id(), 1)
			self.Emit('return k.get();', 1)
			self.Emit('}')
			self.Emit('static uint32_t %s(%s&& k)' % (szSink, c.szName))
			self.Emit('{')
			self.Emit('Mix(%s);' % self.Id(), 1)
			self.Emit('return (uint32_t)(k.get() + 1u);', 1)
			self.Emit('}')
			self.Emit('template <typename T>')
			self.Emit('static uint32_t %s(T&& x)' % szName)
			self.Emit('{')
			self.Emit('return %s(std::forward<T>(x));' % szSink, 1)
			self.Emit('}')
			self.Emit('')
		for szName in self.aVs:
			self.Emit('static uint32_t %s()' % szName)
			self.Emit('{')
			self.Emit('return %s;' % self.Lit(), 1)
			self.Emit('}')
			self.Emit('template <typename T, typename... R>')
			self.Emit('static uint32_t %s(T t, R... r)' % szName)
			self.Emit('{')
			self.Emit('return (uint32_t)((uint32_t)t * %s + %s(r...) + (uint32_t)sizeof...(R));' % (self.Lit(), szName), 1)
			self.Emit('}')
			self.Emit('')
		for szName in self.aAp:
			#Calls what it is given twice, in two statements: their order is then fixed.
			self.Emit('template <typename F>')
			self.Emit('static uint32_t %s(F f, uint32_t x)' % szName)
			self.Emit('{')
			self.Emit('uint32_t a = f(x);', 1)
			self.Emit('uint32_t b = f((uint32_t)(x ^ %s));' % self.Lit(), 1)
			self.Emit('return (uint32_t)(a ^ (b * %s));' % self.Lit(), 1)
			self.Emit('}')
			self.Emit('')
		for szName in self.aTemplates:
			#A class template, a partial specialisation for N 1 and a full one for <uint8_t, 2>, with one interface.
			for szHead, szT, szN in (('template <typename T, uint32_t N>', 'T', 'N'), ('template <typename T>', 'T', '1u'), ('template <>', 'uint8_t', '2u')):
				self.Emit(szHead)
				self.Emit('struct %s%s' % (szName, '' if szN == 'N' else '<%s, %s>' % (szT, szN)))
				self.Emit('{')
				self.Emit('%s v[%s];' % (szT, szN), 1)
				self.Emit('explicit %s(uint32_t s)' % szName, 1)
				self.Emit('{', 1)
				self.Emit('for (uint32_t i = 0u; i < %s; i++)' % szN, 2)
				self.Emit('{', 2)
				self.Emit('v[i] = (%s)(s * (i + %s));' % (szT, self.Lit()), 3)
				self.Emit('}', 2)
				self.Emit('}', 1)
				self.Emit('uint32_t get() const', 1)
				self.Emit('{', 1)
				self.Emit('uint32_t r = %s;' % self.Lit(), 2)
				self.Emit('for (uint32_t i = 0u; i < %s; i++)' % szN, 2)
				self.Emit('{', 2)
				self.Emit('r = (uint32_t)(r * %s + (uint32_t)v[i]);' % self.Lit(), 3)
				self.Emit('}', 2)
				self.Emit('return r;', 2)
				self.Emit('}', 1)
				self.Emit('void set(uint32_t i, uint32_t x)', 1)
				self.Emit('{', 1)
				self.Emit('v[i %% %s] = (%s)(x ^ %s);' % (szN, szT, self.Lit()), 2)
				self.Emit('}', 1)
				self.Emit('%s* begin()' % szT, 1)
				self.Emit('{', 1)
				self.Emit('return v;', 2)
				self.Emit('}', 1)
				self.Emit('%s* end()' % szT, 1)
				self.Emit('{', 1)
				self.Emit('return v + %s;' % szN, 2)
				self.Emit('}', 1)
				self.Emit('template <typename U>', 1)
				self.Emit('uint32_t with(U u) const', 1)
				self.Emit('{', 1)
				self.Emit('return (uint32_t)(get() * %s + (uint32_t)u);' % self.Lit(), 2)
				self.Emit('}', 1)
				self.Emit('};')
			self.Emit('')

	def TemplateArgs(self):
		r = self.r
		if r.random() < 0.2:
			return 'uint8_t', '2u'
		szN = '%du' % r.randint(1, 4)
		if self.F('constexpr') and self.aCf and r.random() < 0.3:
			szN = '%s(%s) %% 3u + 1u' % (r.choice(self.aCf)[0], self.Lit())
		return r.choice(ARITH), szN

	def TemplateObject(self, cScope, iIndent, iDepth):
		r = self.r
		aHave = self.UseVars(cScope, 'tobj')
		if aHave and r.random() < 0.5:
			szName, k, x = r.choice(aHave)
			if r.random() < 0.5:
				self.Emit('%s.set(%s, %s);' % (szName, self.Pure(cScope, 1), self.Pure(cScope, 1)), iIndent)
			else:
				szE = self.Name('x')
				self.Emit('for (auto& %s : %s)' % (szE, szName), iIndent)
				self.Emit('{', iIndent)
				self.Emit('%s = (%s)(%s);' % (szE, x[1], self.Pure(cScope, 1)), iIndent + 1)
				self.Emit('}', iIndent)
			return True
		szT, szN = self.TemplateArgs()
		szName = self.Name('b')
		self.Emit('%s<%s, %s> %s(%s);' % (r.choice(self.aTemplates), szT, szN, szName, self.Pure(cScope, 1)), iIndent)
		cScope.aVars.append((szName, 'tobj', (None, szT, szN)))
		return True

	def TemplateCall(self, cScope):
		#A call of a function template that Mixes.
		r = self.r
		aWays = []
		if self.aTw:
			szType = r.choice(ARITH)
			if r.random() < 0.3:
				aWays.append('%s<%s>(%s)' % (r.choice(self.aTw), szType, self.Pure(cScope, 1)))
			else:
				aWays.append('%s((%s)%s)' % (r.choice(self.aTw), szType, self.Pure(cScope, 1)))
		if self.aTg:
			cObj = self.ObjectExpr(cScope)
			if cObj:
				aWays.append('%s(%s)' % (self.aTg[0], cObj[0]))
			aT = self.UseVars(cScope, 'tobj')
			if aT:
				aWays.append('%s(%s)' % (self.aTg[0], r.choice(aT)[0]))
		if self.aTv:
			szType = r.choice(ARITH)
			aWays.append('%s((%s)%s)' % (self.aTv[0], szType, self.Pure(cScope, 1)))
			if r.random() < 0.3:
				aWays.append('%s<uint32_t>(%s)' % (self.aTv[0], self.Pure(cScope, 1)))
		if self.aTp:
			aVars = [v for v in cScope.All() if v[1] == 'arith']
			if aVars:
				aWays.append('%s(&%s)' % (self.aTp[0], r.choice(aVars)[0]))
				aWays.append('%s(%s)' % (self.aTp[0], r.choice(aVars)[0]))
		for szName, szSink, c in self.aFw:
			cObj = self.ObjectExpr(cScope, False, c)
			iKind = r.randrange(3)
			if iKind == 0 and cObj:
				aWays.append('%s(%s)' % (szName, cObj[0]))
			elif iKind == 1 and cObj and not cObj[2]:
				aWays.append('%s(std::move(%s))' % (szName, cObj[0]))
			else:
				aWays.append('%s(%s(%s))' % (szName, c.szName, self.Pure(cScope, 1)))
		if self.aAp:
			aL = self.UseVars(cScope, 'lam')
			if aL:
				szL, k, x = r.choice(aL)
				if not x[1]:
					aWays.append('%s(%s, %s)' % (self.aAp[0], szL, self.Pure(cScope, 1)))
		return r.choice(aWays) if aWays else None

	#Member pointers (11b) ----------------------------------------------------------------------------------------------

	def MemberPointerDecl(self, cScope, iIndent, iDepth):
		r = self.r
		c = r.choice(self.aClasses)
		szName = self.Name('mp')
		if r.random() < 0.5 and c.aFields:
			szF, szType = r.choice(c.aFields)
			#A pointer to a member of c, maybe as one of a class derived from it (not through a virtual base).
			aDerived = [d for d in self.aClasses if c in d.Ancestors() and not self.ThroughVirtual(d, c)]
			cAs = r.choice(aDerived) if aDerived and r.random() < 0.4 else c
			if cAs is c:
				self.Emit('%s %s::*%s = &%s::%s;' % (szType, c.szName, szName, c.szName, szF), iIndent)
			else:
				szFirst = self.Name('mp')
				self.Emit('%s %s::*%s = &%s::%s;' % (szType, c.szName, szFirst, c.szName, szF), iIndent)
				self.Emit('%s %s::*%s = %s;' % (szType, cAs.szName, szName, szFirst), iIndent)
				cScope.aVars.append((szFirst, 'mdp', (c, szType)))
			cScope.aVars.append((szName, 'mdp', (cAs, szType)))
			return True
		#A pointer to a member function: a virtual one calls the object's own, through a pointer of any base.
		aChoices = [(szV, cDecl) for szV, (cDecl, szDefault) in c.dVirtuals.items() if cDecl is c]
		aChoices += [(m.szName, c) for m in c.aMethods if m.szKind == 'log' and m.szParam == 'uint32_t']
		if not aChoices:
			return False
		szF, cDecl = r.choice(aChoices)
		self.Emit('uint32_t (%s::*%s)(uint32_t) const = &%s::%s;' % (cDecl.szName, szName, cDecl.szName, szF), iIndent)
		cScope.aVars.append((szName, 'mfp', cDecl))
		return True

	def ThroughVirtual(self, cDerived, cBase):
		#Whether cBase is a virtual base of cDerived or a base of one: a member pointer can't be converted then.
		setBad = set()
		for cV in cDerived.VirtualBases():
			setBad |= {cV} | cV.Ancestors()
		return cBase in setBad

	def MemberPointerRead(self, szObj, cClass):
		return None

	def MemberPointerUse(self, cScope, bEffects):
		#A read through a data member pointer (pure), or a call through a function member pointer (Mixes).
		r = self.r
		aD = [v for v in self.UseVars(cScope, 'mdp')]
		aF = [v for v in self.UseVars(cScope, 'mfp')] if bEffects else []
		if aF and (not aD or r.random() < 0.5):
			szP, k, c = r.choice(aF)
			cObj = self.ObjectExpr(cScope, False, c)
			if cObj:
				return '(%s.*%s)(%s)' % (cObj[0], szP, self.Pure(cScope, 1)), True
		if aD:
			szP, k, (c, szType) = r.choice(aD)
			cObj = self.ObjectExpr(cScope, False, c)
			if cObj:
				return '(uint32_t)(%s.*%s)' % (cObj[0], szP), False
		return None

	#Lambdas (11b) ------------------------------------------------------------------------------------------------------

	def LambdaDecl(self, cScope, iIndent, iDepth):
		r = self.r
		szName = self.Name('lm')
		iKind = r.randrange(5)
		if iKind == 0:
			#Captures by reference: reads the variables as they are when it is called.
			self.Emit('auto %s = [&](uint32_t x) { return (uint32_t)(x * %s + %s); };' % (szName, self.Lit(), self.Pure(cScope, 1)), iIndent)
			cScope.aVars.append((szName, 'lam', ('pure', False)))
		elif iKind == 1:
			#Captures by copy, as they are now: its copies are const, so its body is arithmetic on variables.
			bWas = self.bPlain
			self.bPlain = True
			szBody = self.Pure(cScope, 1)
			self.bPlain = bWas
			self.Emit('auto %s = [=](uint32_t x) { return (uint32_t)(x ^ %s); };' % (szName, szBody), iIndent)
			cScope.aVars.append((szName, 'lam', ('pure', False)))
		elif iKind == 2:
			#Its own state, kept between calls: each call is a side effect.
			self.Emit('auto %s = [c = (uint32_t)%s](uint32_t x) mutable { c = (uint32_t)(c * %s + x); return c; };' % (szName, self.Pure(cScope, 1), self.Lit()), iIndent)
			cScope.aVars.append((szName, 'lam', ('mut', False)))
		elif iKind == 3:
			self.Emit('auto %s = [&](uint32_t x) { Mix(x ^ %s); return (uint32_t)(x + %s); };' % (szName, self.Id(), self.Pure(cScope, 1)), iIndent)
			cScope.aVars.append((szName, 'lam', ('log', False)))
		else:
			#Generic (C++14): a template call operator.
			self.Emit('auto %s = [](auto x) { return (uint32_t)((uint32_t)x * %s); };' % (szName, self.Lit()), iIndent)
			cScope.aVars.append((szName, 'lam', ('pure', True)))
		return True

	def LambdaArg(self, cScope, bGeneric):
		if bGeneric:
			return '(%s)%s' % (self.r.choice(ARITH), self.Pure(cScope, 1))
		return self.Pure(cScope, 1)

	def LambdaCall(self, cScope):
		#A lambda's call that is a side effect, or one called where it is made.
		r = self.r
		aL = [v for v in self.UseVars(cScope, 'lam') if v[2][0] != 'pure']
		if aL and r.random() < 0.7:
			szL, k, (szKind, bGeneric) = r.choice(aL)
			return '%s(%s)' % (szL, self.LambdaArg(cScope, bGeneric))
		return '[&]() { Mix(%s); return %s; }()' % (self.Id(), self.Pure(cScope, 1))

	def Pure11b(self, cScope):
		#A pure leaf of 11b's: a variadic template's call, a class template's member, a pure lambda's call, a constexpr
		#function's, a read through a member pointer, or an array's element.
		r = self.r
		aWays = []
		if self.F('templates') and self.aVs:
			aWays.append(lambda: '%s(%s)' % (self.aVs[0], ', '.join('(%s)%s' % (r.choice(ARITH), self.Pure(cScope, 0)) for i in range(r.randint(0, 3)))))
		aT = self.UseVars(cScope, 'tobj')
		if aT:
			def Member():
				szName = r.choice(aT)[0]
				if r.random() < 0.5:
					return '%s.get()' % szName
				return '%s.with((%s)%s)' % (szName, r.choice(ARITH), self.Pure(cScope, 0))
			aWays.append(Member)
		if self.F('lambdas'):
			aWays.append(lambda: self.LambdaPure(cScope) or ('[&]() { return %s; }()' % self.Pure(cScope, 0)))
		if self.F('constexpr'):
			aWays.append(lambda: self.ConstexprPure(cScope))
		if self.UseVars(cScope, 'mdp'):
			aWays.append(lambda: (self.MemberPointerUse(cScope, False) or (None,))[0])
		aA = self.UseVars(cScope, 'arr')
		if aA:
			def Element():
				szName, k, (szType, iN) = r.choice(aA)
				return '(uint32_t)%s[(%s) %% %du]' % (szName, self.Pure(cScope, 0), iN)
			aWays.append(Element)
		if not aWays:
			return None
		return r.choice(aWays)()

	def LambdaPure(self, cScope):
		aL = [v for v in self.UseVars(cScope, 'lam') if v[2][0] == 'pure']
		if not aL:
			return None
		szL, k, (szKind, bGeneric) = self.r.choice(aL)
		return '%s(%s)' % (szL, self.LambdaArg(cScope, bGeneric))

	#Range-based for (11b) ----------------------------------------------------------------------------------------------

	def RangeFor(self, cScope, iIndent, iDepth):
		r = self.r
		iKind = r.randrange(4)
		szX = self.Name('x')
		if iKind == 0:
			szType = r.choice(ARITH)
			szName = self.Name('a')
			iN = r.randint(1, 4)
			self.Emit('%s %s[%du] = {%s};' % (szType, szName, iN, ', '.join(self.Cast(szType, self.Pure(cScope, 1)) for i in range(iN))), iIndent)
			cScope.aVars.append((szName, 'arr', (szType, iN)))
			if r.random() < 0.5:
				self.Emit('for (%s& %s : %s)' % (szType, szX, szName), iIndent)
				self.Emit('{', iIndent)
				self.Emit('%s = %s;' % (szX, self.Cast(szType, '(uint32_t)%s * %s' % (szX, self.Lit()))), iIndent + 1)
				self.Emit('}', iIndent)
			else:
				self.Emit('for (const %s %s : %s)' % (szType, szX, szName), iIndent)
				self.Emit('{', iIndent)
				self.Emit('Mix((uint32_t)%s);' % szX, iIndent + 1)
				self.Emit('}', iIndent)
			return True
		if iKind == 1:
			aDefault = [c for c in self.aClasses if c.bDefault]
			if not aDefault:
				return False
			c = r.choice(aDefault)
			szName = self.Name('a')
			#Made first to last, destroyed last to first.
			self.Emit('%s %s[%du];' % (c.szName, szName, r.randint(1, 3)), iIndent)
			aBases = [c] + sorted(c.Ancestors(), key=lambda x: x.i)
			cAs = r.choice(aBases)
			if r.random() < 0.5:
				self.Emit('for (%s& %s : %s)' % (cAs.szName, szX, szName), iIndent)
				self.Emit('{', iIndent)
				aMut = [m for m in cAs.AllMethods() if m.szKind == 'mut']
				self.Emit('%s.%s(%s);' % (szX, aMut[0].szName, self.Pure(cScope, 1)) if aMut else 'Mix(%s.get());' % szX, iIndent + 1)
				self.Emit('}', iIndent)
			else:
				self.Emit('for (const %s& %s : %s)' % (cAs.szName, szX, szName), iIndent)
				self.Emit('{', iIndent)
				self.Emit('Mix(%s.get());' % szX, iIndent + 1)
				self.Emit('}', iIndent)
			return True
		if iKind == 2:
			aT = self.UseVars(cScope, 'tobj')
			if not aT:
				return False
			szName, k, x = r.choice(aT)
			self.Emit('for (const auto %s : %s)' % (szX, szName), iIndent)
			self.Emit('{', iIndent)
			self.Emit('Mix((uint32_t)%s);' % szX, iIndent + 1)
			self.Emit('}', iIndent)
			return True
		#A braced list, std::initializer_list<uint32_t>.
		self.bInitList = True
		self.Emit('for (uint32_t %s : {%s})' % (szX, ', '.join(self.Pure(cScope, 1) for i in range(r.randint(1, 4)))), iIndent)
		self.Emit('{', iIndent)
		self.Emit('Mix(%s ^ %s);' % (szX, self.Id()), iIndent + 1)
		self.Emit('}', iIndent)
		return True

	#new and delete (11b) -----------------------------------------------------------------------------------------------

	def NewDelete(self, cScope, iIndent, iDepth):
		#Made, used and deleted in a block of its own.
		r = self.r
		iKind = r.randrange(4)
		cInner = CScope(cScope)
		szP = self.Name('p')
		self.Emit('{', iIndent)
		if iKind == 0:
			szType = r.choice(ARITH)
			iN = r.randint(1, 4)
			self.Emit('%s* %s = new %s[%du]();' % (szType, szP, szType, iN), iIndent + 1)
			cInner.aVars.append((szP, 'arr', (szType, iN)))
			self.Emit('%s[(%s) %% %du] = %s;' % (szP, self.Pure(cScope, 1), iN, self.Cast(szType, self.Pure(cScope, 1))), iIndent + 1)
			for i in range(r.randint(1, 3)):
				self.Statement(cInner, iIndent + 1, 0)
			self.Emit('delete[] %s;' % szP, iIndent + 1)
		elif iKind == 1:
			aDefault = [c for c in self.aClasses if c.bDefault]
			if not aDefault:
				self.Emit('Mix(%s);' % self.Id(), iIndent + 1)
				self.Emit('}', iIndent)
				return True
			c = r.choice(aDefault)
			iN = r.randint(1, 3)
			self.Emit('%s* %s = new %s[%du];' % (c.szName, szP, c.szName, iN), iIndent + 1)
			cInner.aVars.append(('%s[%du]' % (szP, iN - 1), 'ref', c))
			for i in range(r.randint(1, 3)):
				self.Statement(cInner, iIndent + 1, 0)
			self.Emit('delete[] %s;' % szP, iIndent + 1)
		else:
			c = r.choice(self.aClasses)
			#Through a base pointer, deleted through it only where the destructor is virtual.
			aBases = [b for b in c.Ancestors() if b.Polymorphic() and not self.TwiceBase(c, b)]
			cAs = r.choice(aBases) if aBases and r.random() < 0.6 else c
			self.Emit('%s* %s = new %s(%s);' % (cAs.szName, szP, c.szName, self.Pure(cScope, 1)), iIndent + 1)
			cInner.aVars.append(('(*%s)' % szP, 'ref', cAs))
			for i in range(r.randint(1, 3)):
				self.Statement(cInner, iIndent + 1, 0)
			self.Emit('delete %s;' % szP, iIndent + 1)
		self.Emit('}', iIndent)
		return True

	def TwiceBase(self, c, b):
		#Whether b is in c more than once (it can't then be converted to): never, as the generator makes classes.
		return False

	#constexpr (11b) ----------------------------------------------------------------------------------------------------

	def MakeConstexpr(self):
		r = self.r
		self.aCf = []			#(name, multiplier, rounds): constexpr uint32_t f(uint32_t), its value worked out here too.
		self.aL = []			#(name, multiplier, xor): a literal class
		if not self.F('constexpr'):
			return
		for i in range(r.randint(1, 2)):
			self.aCf.append(('cf%d' % i, r.getrandbits(32) | 1, r.randint(1, 4)))
		self.aL.append(('L0', r.getrandbits(32), r.getrandbits(32)))
		self.aCf = [x for x in self.aCf]

	def CfValue(self, tCf, iX):
		szName, iMul, iRounds = tCf
		iR = iX
		for i in range(iRounds):
			iR = (iR * iMul + i) & 0xFFFFFFFF
		return iR

	def EmitConstexpr(self):
		for szName, iMul, iRounds in self.aCf:
			self.Emit('static constexpr uint32_t %s(uint32_t x)' % szName)
			self.Emit('{')
			self.Emit('uint32_t r = x;', 1)
			self.Emit('for (uint32_t i = 0u; i < %du; i++)' % iRounds, 1)
			self.Emit('{', 1)
			self.Emit('r = (uint32_t)(r * (uint32_t)0x%Xu + i);' % iMul, 2)
			self.Emit('}', 1)
			self.Emit('return r;', 1)
			self.Emit('}')
			self.Emit('')
		for szName, iMul, iXor in self.aL:
			self.Emit('struct %s' % szName)
			self.Emit('{')
			self.Emit('uint32_t a;', 1)
			self.Emit('constexpr explicit %s(uint32_t x) : a((uint32_t)(x * (uint32_t)0x%Xu))' % (szName, iMul), 1)
			self.Emit('{', 1)
			self.Emit('}', 1)
			self.Emit('constexpr uint32_t get() const', 1)
			self.Emit('{', 1)
			self.Emit('return (uint32_t)(a ^ (uint32_t)0x%Xu);' % iXor, 2)
			self.Emit('}', 1)
			self.Emit('};')
			self.Emit('')

	def ConstexprDecl(self, cScope, iIndent, iDepth):
		#Worked out by the compiler, checked against the value worked out here: a static_assert, a constant, a case.
		r = self.r
		if not self.aCf:
			return False
		tCf = r.choice(self.aCf)
		iX = r.getrandbits(32)
		iV = self.CfValue(tCf, iX)
		iKind = r.randrange(4)
		if iKind == 0:
			self.Emit('static_assert(%s((uint32_t)0x%Xu) == (uint32_t)0x%Xu, "%s");' % (tCf[0], iX, iV, tCf[0]), iIndent)
		elif iKind == 1:
			szName = self.Name('c')
			self.Emit('constexpr uint32_t %s = %s((uint32_t)0x%Xu);' % (szName, tCf[0], iX), iIndent)
			cScope.aVars.append((szName, 'loop', 'uint32_t'))
		elif iKind == 2:
			szL, iMul, iXor = self.aL[0]
			iY = ((iX * iMul) & 0xFFFFFFFF) ^ iXor
			self.Emit('static_assert(%s((uint32_t)0x%Xu).get() == (uint32_t)0x%Xu, "%s");' % (szL, iX, iY, szL), iIndent)
			szName = self.Name('c')
			self.Emit('constexpr %s %s((uint32_t)0x%Xu);' % (szL, szName, iX), iIndent)
			cScope.aVars.append((szName, 'lobj', szL))
		else:
			#Case labels the compiler works out: the generator keeps them apart.
			aiX = [r.getrandbits(32) for i in range(3)]
			aiV = [self.CfValue(tCf, x) & 0xFF for x in aiX]
			self.Emit('switch (%s & 0xFFu)' % self.Pure(cScope, 1), iIndent)
			self.Emit('{', iIndent)
			setSeen = set()
			for x, v in zip(aiX, aiV):
				if v in setSeen:
					continue
				setSeen.add(v)
				self.Emit('case %s((uint32_t)0x%Xu) & 0xFFu:' % (tCf[0], x), iIndent)
				self.Emit('Mix(%s);' % self.Id(), iIndent + 1)
				self.Emit('break;', iIndent + 1)
			self.Emit('default:', iIndent)
			self.Emit('break;', iIndent + 1)
			self.Emit('}', iIndent)
		return True

	def ConstexprPure(self, cScope):
		r = self.r
		aL = self.UseVars(cScope, 'lobj')
		if aL and r.random() < 0.4:
			return '%s.get()' % r.choice(aL)[0]
		if self.aL and r.random() < 0.3:
			return '%s(%s).get()' % (self.aL[0][0], self.Pure(cScope, 1))
		if self.aCf:
			return '%s(%s)' % (r.choice(self.aCf)[0], self.Pure(cScope, 1))
		return None

	#Exceptions (11c) ---------------------------------------------------------------------------------------------------

	def MakeExceptions(self):
		r = self.r
		self.aThrowers = []		#(name, what it throws: 'class' CClass or an arithmetic type)
		self.iTry = 0
		if not self.F('exceptions'):
			return
		for i in range(r.randint(1, 3)):
			if self.aClasses and r.random() < 0.6:
				self.aThrowers.append(('th%d' % i, r.choice(self.aClasses)))
			else:
				self.aThrowers.append(('th%d' % i, r.choice(['uint32_t', 'int16_t', 'uint8_t', 'int64_t'])))

	def EmitExceptions(self):
		r = self.r
		for i, (szName, what) in enumerate(self.aThrowers):
			#Throws when x has a bit set; what it made is destroyed as the exception leaves, last made first.  It may
			#call the throwers before it, so an exception leaves through more than one frame.
			self.Emit('static uint32_t %s(uint32_t x)' % szName)
			self.Emit('{')
			if self.aClasses and r.random() < 0.7:
				c = r.choice(self.aClasses)
				self.Emit('%s k((uint32_t)(x ^ %s));' % (c.szName, self.Lit()), 1)
				self.Emit('Mix(k.get());', 1)
			if i > 0 and r.random() < 0.6:
				self.Emit('x = (uint32_t)(x + %s(x * %s));' % (self.aThrowers[r.randrange(i)][0], self.Lit()), 1)
			self.Emit('if ((x & %s) != 0u)' % self.Lit(), 1)
			self.Emit('{', 1)
			if isinstance(what, CClass):
				#Quiet: the exception object may be a copy, or not (C++14 lets the copy be elided).
				self.Emit('throw %s((uint32_t)(x * %s), true);' % (what.szName, self.Lit()), 2)
			else:
				self.Emit('throw (%s)(x ^ %s);' % (what, self.Lit()), 2)
			self.Emit('}', 1)
			self.Emit('return (uint32_t)(x * %s);' % self.Lit(), 1)
			self.Emit('}')
			self.Emit('')
		if self.aThrowers and r.random() < 0.5:
			self.Emit('static uint32_t nx0(uint32_t x) noexcept')
			self.Emit('{')
			self.Emit('Mix(%s);' % self.Id(), 1)
			self.Emit('return (uint32_t)(x ^ %s);' % self.Lit(), 1)
			self.Emit('}')
			self.Emit('')
			self.bNoexcept = True

	def ThrowCall(self, cScope):
		#A call that may throw: only inside a try block whose last handler is catch (...).
		if not self.aThrowers or self.iTry <= 0:
			return None
		return '%s(%s)' % (self.r.choice(self.aThrowers)[0], self.Pure(cScope, 1))

	def TryBlock(self, cScope, iIndent, iDepth):
		r = self.r
		if not self.aThrowers:
			return False
		self.Emit('try', iIndent)
		self.iTry += 1
		self.Emit('{', iIndent)
		cInner = CScope(cScope)
		for i in range(r.randint(1, 3)):
			self.Statement(cInner, iIndent + 1, max(iDepth - 1, 0))
		self.Emit('Mix(%s);' % self.ThrowCall(cInner), iIndent + 1)
		for i in range(r.randint(0, 2)):
			self.Statement(cInner, iIndent + 1, max(iDepth - 1, 0))
		self.Emit('}', iIndent)
		self.iTry -= 1
		#Handlers: a class's (by reference, maybe a base's, or by value), an arithmetic type's, then catch (...).
		aThrown = [w for n, w in self.aThrowers]
		for what in r.sample(aThrown, len(aThrown)):
			szE = self.Name('ex')
			if isinstance(what, CClass):
				cAs = r.choice([what] + sorted(what.Ancestors(), key=lambda x: x.i))
				szHow = r.choice(['const %s& %s', '%s& %s', '%s %s'])
				self.Emit('catch (%s)' % (szHow % (cAs.szName, szE)), iIndent)
				self.Emit('{', iIndent)
				self.Emit('Mix(%s.get() ^ %s);' % (szE, self.Id()), iIndent + 1)
				self.Emit('}', iIndent)
			else:
				self.Emit('catch (%s %s)' % (what, szE), iIndent)
				self.Emit('{', iIndent)
				self.Emit('Mix((uint32_t)%s ^ %s);' % (szE, self.Id()), iIndent + 1)
				self.Emit('}', iIndent)
			if r.random() < 0.3:
				break
		self.Emit('catch (...)', iIndent)
		self.Emit('{', iIndent)
		self.Emit('Mix(%s);' % self.Id(), iIndent + 1)
		if self.iTry > 0 and r.random() < 0.4:
			#Rethrown to the try block around this one.
			self.Emit('throw;', iIndent + 1)
		self.Emit('}', iIndent)
		return True

	#The program --------------------------------------------------------------------------------------------------------

	def MakeGlobals(self):
		r = self.r
		if not self.F('globals'):
			return
		for i in range(r.randint(1, 4)):
			self.aGlobals.append(('g_v%d' % i, r.choice(ARITH)))

	def EmitGlobals(self):
		for szName, szType in self.aGlobals:
			self.Emit('static %s %s = (%s)%s;' % (szType, szName, szType, self.Lit()))
		if self.F('globals') and self.aClasses:
			for i in range(self.r.randint(0, 2)):
				c = self.r.choice(self.aClasses)
				#Made before main, in order; destroyed after the checksum is printed.
				self.Emit('static %s g_o%d(%s);' % (c.szName, i, self.Lit()))
				self.aGlobalObjects.append(('g_o%d' % i, c))
		self.Emit('')

	def Program(self):
		r = self.r
		self.MakeEnums()
		self.MakeClasses()
		self.MakeGlobals()
		self.MakeFunctions()
		if self.F('overloads'):
			self.MakeSets()
		self.Make11b()
		self.Emit('/* Made by cppgen.py, seed %d (DifferentialTestingPlan.txt step 11).  Features: %s. */' % (self.iSeed, ', '.join(sorted(self.setF)) or 'none'))
		self.Emit('#include "platform_generic.h"')
		self.Emit('#include <utility>')
		if self.F('range_for'):
			self.Emit('#include <initializer_list>')
		self.Emit('')
		self.Emit('static uint32_t g_crc = 0xFFFFFFFFu;')
		self.Emit('static uint32_t g_sum = 0u;')
		self.Emit('')
		self.Emit('static void Mix(uint32_t v)')
		self.Emit('{')
		self.Emit('g_crc = (uint32_t)((g_crc ^ v) * 0x01000193u);', 1)
		self.Emit('g_crc = (uint32_t)(g_crc ^ (g_crc >> 13u));', 1)
		self.Emit('}')
		self.Emit('')
		self.Emit('static void Sum(uint32_t v)')
		self.Emit('{')
		self.Emit('g_sum = (uint32_t)(g_sum + (v ^ (v >> 16u)) * 0x045D9F3Bu);', 1)
		self.Emit('}')
		self.Emit('')
		self.EmitEnums()
		for c in self.aClasses:
			self.EmitClass(c)
		self.EmitGlobals()
		self.EmitFunctions()
		if self.F('overloads'):
			self.EmitSets()
		self.Emit11b()
		for i in range(r.randint(3, 7)):
			szName = 't%d' % i
			self.Emit('static void %s(uint32_t p)' % szName)
			cScope = CScope()
			cScope.aVars.append(('p', 'arith', 'uint32_t'))
			self.iTestCalls = 0
			self.Block(cScope, 0, r.randint(4, 10), 2)
			self.Emit('')
			self.aTests.append(szName)
		self.Emit('int main(void)')
		self.Emit('{')
		self.Emit('platform_main_begin();', 1)
		for szName in self.aTests:
			if r.random() < 0.3:
				self.Emit('for (uint32_t i = 0u; i < %du; i++)' % r.randint(2, 3), 1)
				self.Emit('{', 1)
				self.Emit('%s(i ^ %s);' % (szName, self.Lit()), 2)
				self.Emit('}', 1)
			else:
				self.Emit('%s(%s);' % (szName, self.Lit()), 1)
		aEnd = ['g_crc', 'g_sum'] + ['(uint32_t)%s' % g[0] for g in self.aGlobals]
		aEnd += ['(uint32_t)%s::s%d' % (c.szName, c.i) for c in self.aClasses if c.bStatic]
		self.Emit('platform_main_end(%s, 0);' % ' ^ '.join(aEnd), 1)
		self.Emit('return 0;', 1)
		self.Emit('}')
		return '\n'.join(self.aLines) + '\n'

	def Make11b(self):
		self.MakeConstexpr()
		self.MakeTemplates()
		self.MakeExceptions()

	def Emit11b(self):
		self.EmitConstexpr()
		self.EmitTemplates()
		self.EmitExceptions()


def main():
	p = argparse.ArgumentParser(description='A random C++ program for differential testing (README.md).')
	p.add_argument('-seed', type=int, required=True)
	p.add_argument('-features', help='a comma separated list of FEATURES to have, in place of the seed\'s choice; "all" or "none"')
	p.add_argument('-show-features', dest='show', action='store_true', help='print the features the seed chooses, not the program')
	a = p.parse_args()
	setFeatures = None
	if a.features is not None:
		setFeatures = set(n for n, f in FEATURES) if a.features == 'all' else set() if a.features == 'none' else set(a.features.split(','))
		for szName in setFeatures:
			if szName not in dict(FEATURES):
				p.error('no feature %s' % szName)
	cGen = CGen(a.seed, setFeatures)
	if a.show:
		print(' '.join(sorted(cGen.setF)))
		return 0
	sys.stdout.write(cGen.Program())
	return 0


if __name__ == '__main__':
	sys.exit(main())
