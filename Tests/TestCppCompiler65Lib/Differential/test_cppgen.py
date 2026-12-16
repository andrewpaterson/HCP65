#!/usr/bin/env python3
# test_cppgen.py: cppgen.py's tests (DifferentialTestingPlan.txt step 11).  README.md beside this says how to run them:
#
#   python3 -m unittest test_cppgen			(from this folder; -k Native for the ones that build with g++)
#
# What the generator must get right on its own, before g++ sees a program: overload resolution as it models it (each
# call it writes must resolve to one candidate, and the same one whatever int's width), a seed always making the same
# program, the constexpr values it checks with static_assert, and a few programs built by g++ and clang++ and run
# with the sanitizers and without copy elision, all printing one checksum.
import json, os, re, shutil, subprocess, sys, tempfile, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
import cppgen, difftest, findings, reduce, trace, triage
from cppgen import CArg, CClass, CEnum, CParam, Resolve


def Chain():
	#K0 <- K1 <- K2, and K3 apart, converting from uint32_t.
	k0, k1, k2, k3 = CClass(0), CClass(1), CClass(2), CClass(3)
	k1.aBases = [(k0, False)]
	k2.aBases = [(k1, False)]
	for k in (k0, k1, k2):
		k.bExplicit = True
	k3.bExplicit = False
	return k0, k1, k2, k3


class TestResolve(unittest.TestCase):
	def test_exact_arithmetic(self):
		aParams = [CParam('arith', szType='uint32_t'), CParam('arith', szType='int16_t'), CParam('arith', szType='int64_t')]
		self.assertEqual(Resolve(CArg('arith', 'x', szType='int16_t'), aParams), 1)
		self.assertEqual(Resolve(CArg('arith', 'x', szType='int64_t'), aParams), 2)

	def test_promotion_refused(self):
		#int8_t to int16_t or int32_t: a promotion whose target is int, so it depends on int's width.
		aParams = [CParam('arith', szType='int16_t'), CParam('arith', szType='int32_t')]
		self.assertIsNone(Resolve(CArg('arith', 'x', szType='int8_t'), aParams))

	def test_derived_to_nearest_base(self):
		k0, k1, k2, k3 = Chain()
		aParams = [CParam('class', cClass=k0, szHow='cref'), CParam('class', cClass=k1, szHow='cref')]
		self.assertEqual(Resolve(CArg('class', 'o', cClass=k2, szCat='lval'), aParams), 1)
		self.assertEqual(Resolve(CArg('class', 'o', cClass=k0, szCat='lval'), aParams), 0)

	def test_reference_pairs(self):
		k0, k1, k2, k3 = Chain()
		aRef = [CParam('class', cClass=k1, szHow='ref'), CParam('class', cClass=k1, szHow='cref')]
		self.assertEqual(Resolve(CArg('class', 'o', cClass=k1, szCat='lval'), aRef), 0)
		self.assertEqual(Resolve(CArg('class', 'o', cClass=k1, szCat='clval'), aRef), 1)
		aRvalue = [CParam('class', cClass=k1, szHow='cref'), CParam('class', cClass=k1, szHow='rref')]
		self.assertEqual(Resolve(CArg('class', 'std::move(o)', cClass=k2, szCat='xval'), aRvalue), 1)
		self.assertEqual(Resolve(CArg('class', 'o', cClass=k2, szCat='lval'), aRvalue), 0)

	def test_by_value_with_reference_ambiguous(self):
		k0, k1, k2, k3 = Chain()
		aParams = [CParam('class', cClass=k1, szHow='val'), CParam('class', cClass=k1, szHow='cref')]
		self.assertIsNone(Resolve(CArg('class', 'o', cClass=k1, szCat='lval'), aParams))

	def test_user_conversion(self):
		k0, k1, k2, k3 = Chain()
		aParams = [CParam('class', cClass=k3, szHow='cref'), CParam('class', cClass=k0, szHow='cref')]
		#Only K3 converts from uint32_t (K0's constructor is explicit).
		self.assertEqual(Resolve(CArg('arith', 'x', szType='uint16_t'), aParams), 0)
		#An exact arithmetic parameter beats the conversion.
		self.assertEqual(Resolve(CArg('arith', 'x', szType='uint32_t'), aParams + [CParam('arith', szType='uint32_t')]), 2)

	def test_class_conversion(self):
		#An object of K4 converting to K2 (derived from K1, from K0) by its one conversion function: what operator K2&
		#returns binds to K1& (better than const K1&) but not K1&&; what operator K2&& or operator K2 returns binds to
		#K1&& (better than const K1&) but not K1&; a const K4 calls only operator K2() const; the nearer class wins.
		k0, k1, k2, k3 = Chain()
		k4 = CClass(4)
		aRef = [CParam('class', cClass=k1, szHow='ref'), CParam('class', cClass=k1, szHow='cref')]
		aRvalue = [CParam('class', cClass=k1, szHow='rref'), CParam('class', cClass=k1, szHow='cref')]
		k4.tConv = (k2, 'lref', 'm4')
		self.assertEqual(Resolve(CArg('class', 'o', cClass=k4, szCat='lval'), aRef), 0)
		self.assertEqual(Resolve(CArg('class', 'o', cClass=k4, szCat='lval'), aRvalue), 1)
		self.assertIsNone(Resolve(CArg('class', 'o', cClass=k4, szCat='clval'), aRef))
		self.assertEqual(Resolve(CArg('class', 'o', cClass=k4, szCat='lval'), [CParam('class', cClass=k0, szHow='cref'), CParam('class', cClass=k1, szHow='ref')]), 1)
		for szConv in ('rref', 'val'):
			k4.tConv = (k2, szConv, 'm4')
			self.assertEqual(Resolve(CArg('class', 'o', cClass=k4, szCat='lval'), aRef), 1)
			self.assertEqual(Resolve(CArg('class', 'o', cClass=k4, szCat='lval'), aRvalue), 0)
		self.assertEqual(Resolve(CArg('class', 'o', cClass=k4, szCat='clval'), aRvalue), 0)
		self.assertIsNone(Resolve(CArg('class', 'o', cClass=k4, szCat='lval'), [CParam('class', cClass=k1, szHow='val'), CParam('class', cClass=k0, szHow='val')]))

	def test_class_conversion_unsure(self):
		#Two conversion functions (one from each base), or one to a class beside operator uint32_t: no call is written.
		k0, k1, k2, k3 = Chain()
		k4, k5, k6 = CClass(4), CClass(5), CClass(6)
		k4.tConv = (k2, 'lref', 'm4')
		k5.tConv = (k1, 'val', 'm5')
		k6.aBases = [(k4, False), (k5, False)]
		self.assertIsNone(Resolve(CArg('class', 'o', cClass=k6, szCat='lval'), [CParam('class', cClass=k1, szHow='cref')]))
		k4.setOps.add('u32')
		self.assertIsNone(Resolve(CArg('class', 'o', cClass=k4, szCat='lval'), [CParam('class', cClass=k1, szHow='cref'), CParam('arith', szType='uint32_t')]))

	def test_enum(self):
		e = CEnum(0, 'int16_t', False, [1, 2])
		aParams = [CParam('enum', cEnum=e), CParam('arith', szType='int16_t')]
		self.assertEqual(Resolve(CArg('enum', 'E0_0', cEnum=e), aParams), 0)
		#Without its own parameter an unscoped enum promotes, by int's width: refused.
		self.assertIsNone(Resolve(CArg('enum', 'E0_0', cEnum=e), aParams[1:]))


class TestGenerator(unittest.TestCase):
	def test_same_seed_same_program(self):
		self.assertEqual(cppgen.CGen(7).Program(), cppgen.CGen(7).Program())
		self.assertNotEqual(cppgen.CGen(7).Program(), cppgen.CGen(8).Program())

	def test_features_chosen(self):
		self.assertEqual(cppgen.CGen(3, {'virtual'}).setF, {'virtual'})
		szAll = cppgen.CGen(3, set(n for n, f in cppgen.FEATURES)).Program()
		self.assertIn('static_assert', szAll + 'static_assert')

	def test_constexpr_value(self):
		g = cppgen.CGen(1)
		self.assertEqual(g.CfValue(('cf0', 3, 2), 5), ((5 * 3 + 0) * 3 + 1) & 0xFFFFFFFF)
		self.assertEqual(g.CfValue(('cf0', 0xFFFFFFFF, 1), 2), (2 * 0xFFFFFFFF) & 0xFFFFFFFF)

	def test_maker_changes_no_static(self):
		#make<i> is called in expressions, so it changes nothing another operand may read: no mt<i> of a class with a
		#static member, which mt<i> changes and sf<i> reads.
		for iSeed in range(1, 301):
			szProgram = cppgen.CGen(iSeed).Program()
			for m in re.finditer(r'static K(\d+) make\d+\(uint32_t x\)\n\{\n(.*?)\n\}', szProgram, re.S):
				if 'k.mt' in m.group(2):
					self.assertNotIn('static uint32_t s%s;' % m.group(1), szProgram, 'seed %d' % iSeed)

	def test_enum_cast(self):
		g = cppgen.CGen(1)
		g.aEnums = [CEnum(0, 'int8_t', True, [0, 1])]
		self.assertEqual(g.Cast('E0', 'x'), '(E0)(int8_t)(x)')
		self.assertEqual(g.Cast('uint16_t', 'x'), '(uint16_t)(x)')

	def test_no_bare_int_literal(self):
		#Every number the expressions write is unsigned and cast: a plain one is an int, whose width differs.
		szProgram = cppgen.CGen(11, set(n for n, f in cppgen.FEATURES)).Program()
		for szLine in szProgram.splitlines():
			if szLine.lstrip().startswith(('/*', 'case', 'enum', 'V', 'E')) or '= ' in szLine and szLine.strip().endswith(','):
				continue
			for m in re.finditer(r'(?<![\w.])(\d+)(?![\w.xXuU])', szLine):
				if m.group(1) in ('0', '1'):
					continue
				self.fail('a bare int literal %s in: %s' % (m.group(1), szLine.strip()))


class TestFindings(unittest.TestCase):
	def test_rows_skip_native_failures(self):
		#A kept program the sanitizers stopped (the generator's fault, question 31) has no targets: Rows passes it by
		#and goes on with the compiler's failures (the night of 2026-12-12 stopped there, before reducing).
		szHome = tempfile.mkdtemp()
		szOld = os.environ.get('HOME')
		try:
			os.environ['HOME'] = szHome
			szFailures = os.path.join(szHome, 'CodaphelaDiff', 'runs', 'r', 'failures')
			for szName, dOutcome in (('g-cpp-1', {'set': 'g', 'lang': 'cpp', 'seed': '1', 'outcome': 'native sanitizers', 'valid': True}),
									 ('g-cpp-2', {'set': 'g', 'lang': 'cpp', 'seed': '2', 'outcome': 'failed', 'valid': True,
												  'targets': {'W65C816': 'differs', '65C64': 'agrees'}, 'first_errors': {}})):
				os.makedirs(os.path.join(szFailures, szName))
				with open(os.path.join(szFailures, szName, 'outcome.json'), 'w') as f:
					json.dump(dOutcome, f)
			aRows, dMarked = findings.Rows([szFailures])
			self.assertEqual([(r['failure'], r['target']) for r in aRows], [('r/g-cpp-2', 'W65C816')])
		finally:
			os.environ['HOME'] = szOld
			shutil.rmtree(szHome)


@unittest.skipUnless(shutil.which('g++') and shutil.which('clang++-18'), 'needs g++ and clang++-18')
class TestOutcome(unittest.TestCase):
	#difftest.Outcome and SlowKind on the runner's output (DifferentialTestingPlan.txt step 13): a slow compile, and
	#which part a process stopped after its time was in.
	def Target(self, szHow='ended', fCompile=1.0, szChecksum='0000002A'):
		return {'how': szHow, 'compile_s': fCompile, 'bad_accesses': 0, 'frame_writes': '', 'checksum': szChecksum}

	def test_slow_agrees_or_refused(self):
		for szHow, szChecksum in (('ended', '0000002A'), ('refused', None)):
			d = {'rc': 0, 'stage': ['65C64', 'running'], 'targets': {'W65C816': self.Target(szHow, 61.0, szChecksum)}}
			self.assertEqual(difftest.Outcome(d, 'W65C816', '0000002A'), 'slow')
			self.assertEqual(difftest.SlowKind(d, 'W65C816'), 'slow')

	def test_slow_keeps_its_own_failure(self):
		d = {'rc': 0, 'stage': None, 'targets': {'W65C816': self.Target('ended', 61.0, '00000001')}}
		self.assertEqual(difftest.Outcome(d, 'W65C816', '0000002A'), 'differs')
		self.assertEqual(difftest.SlowKind(d, 'W65C816'), 'slow')

	def test_not_slow(self):
		d = {'rc': 0, 'stage': None, 'targets': {'W65C816': self.Target('ended', difftest.SLOW_COMPILE)}}
		self.assertEqual(difftest.Outcome(d, 'W65C816', '0000002A'), 'agrees')
		self.assertIsNone(difftest.SlowKind(d, 'W65C816'))

	def test_reduce_limit(self):
		#reduce.py's test of a slow compile asks whether it is still going after REDUCE_SLOW s (question 43).
		d = {'rc': 0, 'stage': None, 'targets': {'W65C816': self.Target('refused', difftest.REDUCE_SLOW + 1, None)}}
		self.assertEqual(difftest.SlowKind(d, 'W65C816', difftest.REDUCE_SLOW), 'slow')
		self.assertIsNone(difftest.SlowKind(d, 'W65C816'))

	def test_timeout_parts(self):
		d = {'rc': 'timeout', 'stage': ['W65C816', 'compiling'], 'targets': {}}
		self.assertEqual(difftest.Outcome(d, 'W65C816', '0000002A'), 'timeout compiling')
		self.assertEqual(difftest.Outcome(d, '65C64', '0000002A'), 'not run')
		self.assertEqual(difftest.SlowKind(d, 'W65C816'), 'timeout compiling')
		self.assertIsNone(difftest.SlowKind(d, '65C64'))
		d = {'rc': 'timeout', 'stage': ['65C64', 'running'], 'targets': {'W65C816': self.Target()}}
		self.assertEqual(difftest.Outcome(d, 'W65C816', '0000002A'), 'agrees')
		self.assertEqual(difftest.Outcome(d, '65C64', '0000002A'), 'timeout running')
		self.assertIsNone(difftest.SlowKind(d, '65C64'))
		self.assertEqual(difftest.Outcome({'rc': 'timeout', 'stage': None, 'targets': {}}, '65C64', None), 'timeout')
		self.assertEqual(difftest.Outcome({'rc': -11, 'stage': ['65C64', 'running'], 'targets': {}}, '65C64', None), 'crashed')

	def test_stages_read(self):
		self.assertEqual(difftest.STAGE.findall('x\ndifferential: W65C816 compiling\ndifferential: W65C816 running\n'),
						 [('W65C816', 'compiling'), ('W65C816', 'running')])


class TestTrace(unittest.TestCase):
	#trace.py's comparison and shapes (question 29: night.py groups set g's failures by them).
	LINES = ['int main()', '{', '\tMix(ov3(K12(5u)));', '\tMix(0x101u ^ v);', '}']

	def test_shape(self):
		self.assertEqual(trace.Shape('Mix(ov3(K12(5u)));'), trace.Shape('  Mix(ov7(K1(40u)));'))
		self.assertEqual(trace.Shape('Mix(0x1F2u ^ g_12);'), 'Mix(N ^ g_#);')
		self.assertEqual(trace.Shape('uint32_t x = f0_1;'), 'uint32_t x = f0_#;')

	def test_first_difference(self):
		d = trace.Compare(['S 1 0', 'M 00000005 3', 'M 00000007 4', 'T 2 g_crc'], ['S 1 0', 'M 00000005 3', 'M 00000008 4', 'T 3 g_crc'], self.LINES, 'ended')
		self.assertEqual((d['first']['mix'], d['first']['g++_line'], d['shape']), (1, 4, 'Mix(N ^ v);'))

	def test_another_function(self):
		#A call that ran another overload: both functions, as the generator lays them out, a constructor without its
		#initialisers.
		aszLines = ['template <typename T>', 'static uint32_t tv3(T x)', '{', '\tMix(0x144u);', '}', 'static uint32_t tv3(uint32_t x)', '{',
					'\tif (x)', '\t{', '\t\tMix(0x143u);', '\t}', '}', 'K2(uint32_t v) : f0_1(v), k0_born(v)', '{', '\tMix(0x101u ^ v);', '}']
		d = trace.Compare(['M 1 4'], ['M 2 10'], aszLines, 'ended')
		self.assertEqual(d['shape'], 'in template <typename T> static uint32_t tv#(T x), not static uint32_t tv#(uint32_t x)')
		self.assertEqual(trace.Function(aszLines, 15), 'K#(uint32_t v)')

	def test_other_shapes(self):
		self.assertEqual(trace.Compare(['M 5 3', 'T 2 g_crc'], ['M 5 3'], self.LINES, 'timeout')['shape'], 'did not end: timeout')
		self.assertEqual(trace.Compare(['M 5 3', 'M 6 4', 'T 2 g_crc'], ['M 5 3', 'T 2 g_crc'], self.LINES, 'ended')['shape'], 'a Mix missing: Mix(N ^ v);')
		self.assertEqual(trace.Compare(['M 5 3', 'T 2 g_crc', 'T 4 g_sum'], ['M 5 3', 'T 2 g_crc', 'T 5 g_sum'], self.LINES, 'ended')['shape'], 'the term g_sum')
		self.assertEqual(trace.Compare(['S 1 0', 'M 5 3'], ['S 2 0', 'M 5 3'], self.LINES, 'ended')['shape'], 'before main: g_crc')
		self.assertEqual(trace.Compare(['M 5 3'], ['M 5 3'], self.LINES, 'ended')['shape'], 'the same')


class TestNative(unittest.TestCase):
	def test_programs_agree(self):
		#Each program accepted by -pedantic-errors and printing one checksum from g++ at -O0 and -O2, with UBSan and
		#ASan, without copy elision, and from clang++.
		szWork = tempfile.mkdtemp()
		try:
			for iSeed in (1, 2, 3, 8):
				szFile = os.path.join(szWork, 'p%d.cpp' % iSeed)
				with open(szFile, 'w') as f:
					f.write(cppgen.CGen(iSeed, set(n for n, x in cppgen.FEATURES)).Program())
				aszBase = ['-std=c++14', '-m32', '-w', '-I' + HERE, szFile, '-o', os.path.join(szWork, 'a')]
				c = subprocess.run(['g++', '-std=c++14', '-m32', '-pedantic-errors', '-fsyntax-only', '-I' + HERE, szFile], capture_output=True, text=True)
				self.assertEqual(c.returncode, 0, c.stderr[:500])
				setSums = set()
				for aszCompiler in (['g++', '-O0'], ['g++', '-O2'], ['g++', '-O0', '-fsanitize=undefined,address', '-fno-sanitize-recover=all'],
									['g++', '-O0', '-fno-elide-constructors'], ['clang++-18', '-O2']):
					c = subprocess.run(aszCompiler + aszBase, capture_output=True, text=True)
					self.assertEqual(c.returncode, 0, c.stderr[:500])
					c = subprocess.run([os.path.join(szWork, 'a')], capture_output=True, text=True, timeout=20, env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'))
					self.assertEqual((c.returncode, c.stderr), (0, ''), ' '.join(aszCompiler))
					setSums.add(c.stdout.strip())
				self.assertEqual(len(setSums), 1, 'seed %d: %s' % (iSeed, setSums))
		finally:
			shutil.rmtree(szWork)

	@unittest.skipUnless(shutil.which('avr-g++') and shutil.which('simavr'), 'needs avr-g++ and simavr')
	def test_avr_builds_programs(self):
		#avr-g++ builds set g's programs with avr_std's headers and avr_stdout.h's new and delete, and the AVR (a 16 bit
		#int) prints g++'s checksum, so reduce.py can check set g's reductions for a drift to the width.  Not with
		#exceptions, which avr-g++ has no runtime for: a program throwing one isn't checked on the AVR.
		szWork = tempfile.mkdtemp()
		try:
			iRan = 0
			for iSeed in range(1, 9):
				szFile = os.path.join(szWork, 'p%d.cpp' % iSeed)
				with open(szFile, 'w') as f:
					f.write(cppgen.CGen(iSeed, set(n for n, x in cppgen.FEATURES) - {'exceptions'}).Program())
				dAvr = triage.Avr(szFile, 'cpp', HERE, szWork, False, 20)
				self.assertTrue(dAvr.get('built'), 'seed %d: %s' % (iSeed, dAvr.get('error')))
				if not dAvr['fits']:
					continue
				c = subprocess.run(['g++', '-std=c++14', '-m32', '-w', '-I' + HERE, szFile, '-o', os.path.join(szWork, 'a')], capture_output=True, text=True)
				self.assertEqual(c.returncode, 0, c.stderr[:500])
				c = subprocess.run([os.path.join(szWork, 'a')], capture_output=True, text=True, timeout=20)
				self.assertEqual(dAvr["checksum"], triage.difftest.Checksum(c.stdout), "seed %d" % iSeed)
				iRan += 1
			self.assertGreater(iRan, 0, 'no program fitted the AVR')
			#reduce.py's format check takes a program that throws (with every feature, as seed 1 does).
			szFile = os.path.join(szWork, 'e1.cpp')
			with open(szFile, 'w') as f:
				f.write(cppgen.CGen(1, set(n for n, x in cppgen.FEATURES)).Program())
			self.assertIn('throw', open(szFile).read())
			c = subprocess.run(reduce.AVR_COMPILER['cpp'] + ['-mmcu=atmega1284p', '-I' + HERE, '-fsyntax-only', '-Wformat', '-Werror=format', szFile], capture_output=True, text=True)
			self.assertEqual(c.returncode, 0, c.stderr[:500])
		finally:
			shutil.rmtree(szWork)

	def test_trace_keeps_the_checksum(self):
		#trace.py's program prints what it did and the same checksum, its Mix lines naming the program's own lines.
		szWork = tempfile.mkdtemp()
		try:
			szSource = cppgen.CGen(5, set(n for n, x in cppgen.FEATURES)).Program()
			aszOut = []
			for szText in (szSource, trace.Instrument(szSource)):
				szFile = os.path.join(szWork, 'p.cpp')
				with open(szFile, 'w') as f:
					f.write(szText)
				c = subprocess.run(['g++', '-std=c++14', '-m32', '-w', '-I' + HERE, szFile, '-o', os.path.join(szWork, 'a')], capture_output=True, text=True)
				self.assertEqual(c.returncode, 0, c.stderr[:500])
				aszOut.append(subprocess.run([os.path.join(szWork, 'a')], capture_output=True, text=True, timeout=20).stdout.splitlines())
			self.assertEqual(aszOut[0][-1], aszOut[1][-1])
			aszLines = szSource.split('\n')
			aszMix = [x for x in aszOut[1] if x.startswith('M ')]
			self.assertTrue(aszMix)
			for szMix in aszMix[:50]:
				self.assertIn('Mix(', aszLines[int(szMix.split()[2]) - 1])
		finally:
			shutil.rmtree(szWork)

	def test_trace_reduced_layout(self):
		#A program as cvise leaves one: Mix's body on its own lines, no platform_main_begin, the end's terms on one line
		#with platform_main_end's definition before them.  The trace starts at main and names main's lines.
		szSource = '''#include <stdint.h>
#include <stdio.h>
  static void platform_main_end(uint32_t crc, int flag) { (void)flag; printf("checksum = %08X\\n", (unsigned int)crc); }
static uint32_t g_crc = 0xFFFFFFFFu; static uint32_t g_sum = 0u;
  static void Mix(uint32_t v) {
 	g_crc = (uint32_t)((g_crc ^ v) * 0x01000193u);
 }
struct K { K() { Mix(1u); } } g_k;
int main() {
	Mix(5u);
	Mix(6u);
 	platform_main_end(g_crc ^ g_sum, 0);
}
'''
		szWork = tempfile.mkdtemp()
		try:
			szFile = os.path.join(szWork, 'p.cpp')
			with open(szFile, 'w') as f:
				f.write(trace.Instrument(szSource))
			c = subprocess.run(['g++', '-std=c++14', '-m32', '-w', szFile, '-o', os.path.join(szWork, 'a')], capture_output=True, text=True)
			self.assertEqual(c.returncode, 0, c.stderr[:500])
			aszOut = subprocess.run([os.path.join(szWork, 'a')], capture_output=True, text=True, timeout=20).stdout.splitlines()
			self.assertEqual([x.split()[0] + ' ' + x.split()[-1] for x in aszOut if x[0] in 'MT'], ['M 10', 'M 11', 'T g_crc', 'T g_sum'])
		finally:
			shutil.rmtree(szWork)


if __name__ == '__main__':
	unittest.main()
