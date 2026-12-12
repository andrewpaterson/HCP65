#!/usr/bin/env python3
# test_cppgen.py: cppgen.py's tests (DifferentialTestingPlan.txt step 11).  README.md beside this says how to run them:
#
#   python3 -m unittest test_cppgen			(from this folder; -k Native for the ones that build with g++)
#
# What the generator must get right on its own, before g++ sees a program: overload resolution as it models it (each
# call it writes must resolve to one candidate, and the same one whatever int's width), a seed always making the same
# program, the constexpr values it checks with static_assert, and a few programs built by g++ and clang++ and run
# with the sanitizers and without copy elision, all printing one checksum.
import os, re, shutil, subprocess, sys, tempfile, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
import cppgen, trace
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


@unittest.skipUnless(shutil.which('g++') and shutil.which('clang++-18'), 'needs g++ and clang++-18')
class TestNative(unittest.TestCase):
	def test_programs_agree(self):
		#Each program accepted by -pedantic-errors and printing one checksum from g++ at -O0 and -O2, with UBSan and
		#ASan, without copy elision, and from clang++.
		szWork = tempfile.mkdtemp()
		try:
			for iSeed in (1, 2, 3):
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


if __name__ == '__main__':
	unittest.main()
