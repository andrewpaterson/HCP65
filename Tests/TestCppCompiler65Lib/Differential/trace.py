#!/usr/bin/env python3
# trace.py: where a program of set g (cppgen.py's) first goes another way on this compiler than under g++
# (DifferentialTestingPlan.txt step 11).  README.md beside this says how to run it.
#
#   python3 trace.py <failure> -exe <TestCppCompiler65Lib> [-root <folder>] [-target 65C64] [-steps 400] [-work <folder>]
#
# Every Mix the program makes is printed, with the line it is called from, natively (g++ -m32) and on the target, and
# the first that differs is the statement to look at: a call that chose another function, a branch taken the other
# way.  Then the terms of the checksum at the end.  Much faster than reducing: cvise builds each try six ways, while
# this builds the program twice.  Sum's values aren't traced (their order doesn't count), only its total at the end.
import argparse, os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
import difftest

MIX = 'static void Mix(uint32_t v)'
END = re.compile(r'platform_main_end\((.*), 0\);')


def Instrument(szSource):
	#The program with Mix printing its value and its caller's line once main has begun, and the checksum's terms
	#printed at the end.  #line keeps the lines the program's own.
	i = szSource.index(MIX)
	j = szSource.index('\n}\n', i) + 3
	iAfter = szSource.count('\n', 0, j) + 1
	szMix = szSource[i:j].replace(MIX, 'static void MixL(uint32_t v, int l)').replace('{\n', '{\n\tif (g_tracing)\n\t{\n\t\tprintf("M %08lX %d\\n", (unsigned long)v, l);\n\t}\n', 1)
	szSource = szSource[:i] + 'static int g_tracing = 0;\n' + szMix + '#define Mix(v) MixL((v), __LINE__)\n#line %d\n' % iAfter + szSource[j:]
	szSource = szSource.replace('\tplatform_main_begin();\n', '\tplatform_main_begin(); printf("S %08lX %08lX\\n", (unsigned long)g_crc, (unsigned long)g_sum); g_tracing = 1;\n', 1)
	m = END.search(szSource)
	szTerms = ' '.join('printf("T %%08lX %s\\n", (unsigned long)(%s));' % (szTerm.replace('"', ''), szTerm) for szTerm in m.group(1).split(' ^ '))
	szSource = szSource[:m.start()] + szTerms + ' ' + szSource[m.start():]
	return '#include <stdio.h>\n#line 1\n' + szSource


def main():
	p = argparse.ArgumentParser(description='Where a program of set g first differs between g++ and this compiler.')
	p.add_argument('failure', help='a failure folder of set g (failures/g-cpp-<seed>), or a .cpp file')
	p.add_argument('-exe', required=True, help='the TestCppCompiler65Lib binary')
	p.add_argument('-root', default=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(HERE)))), help='the folder holding CommonLibraries and HCP65 the binary was built from')
	p.add_argument('-target', default='65C64', choices=difftest.TARGETS)
	p.add_argument('-steps', type=int, default=400, help='millions of steps: printing every Mix makes it slower')
	p.add_argument('-work', help='where the copy of the test folder goes (kept, for the next trace); else a temporary one')
	a = p.parse_args()

	if a.failure.endswith('.cpp'):
		szProgram = a.failure
		szInclude = HERE
	else:
		aszFiles = [f for f in os.listdir(a.failure) if re.match(r'(reduced|p\d+)\.cpp$', f)]
		if not aszFiles:
			sys.exit('No program of set g in ' + a.failure)
		szProgram = os.path.join(a.failure, sorted(aszFiles)[-1] if 'reduced.cpp' not in aszFiles else 'reduced.cpp')
		szInclude = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(a.failure))), 'runtime', 'csmith')
		szInclude = szInclude if os.path.isdir(szInclude) else HERE
	with open(szProgram) as f:
		szSource = f.read()
	if MIX not in szSource or not END.search(szSource):
		sys.exit(szProgram + ' is not a program of cppgen.py\'s')
	aszLines = szSource.split('\n')

	szWork = a.work or tempfile.mkdtemp(prefix='trace-')
	try:
		os.makedirs(szWork, exist_ok=True)
		szFile = os.path.join(szWork, 'trace.cpp')
		with open(szFile, 'w') as f:
			f.write(Instrument(szSource))
		szNative = os.path.join(szWork, 'trace')
		c = subprocess.run(['g++', '-std=c++14', '-m32', '-w', '-I' + HERE, '-I' + szInclude, szFile, '-o', szNative], capture_output=True, text=True)
		if c.returncode:
			sys.exit('g++ refused it:\n' + c.stderr[:2000])
		aszNative = subprocess.run([szNative], capture_output=True, text=True, timeout=60).stdout.splitlines()
		szTree = os.path.join(szWork, 'tree')
		szTestDir = os.path.join(szTree, 'HCP65', 'Tests', 'TestCppCompiler65Lib', 'TestCppCompiler65Lib')
		if not os.path.isdir(szTestDir):
			szTestDir = difftest.CopyTree(a.root, szTree)
		dOurs = difftest.Ours(a.exe, szTestDir, szFile, szInclude, a.steps, a.target)
		dTarget = dOurs['targets'].get(a.target)
		if not dTarget:
			sys.exit('The runner gave nothing for %s: %s %s' % (a.target, dOurs['rc'], dOurs['stderr'][-500:]))
		aszOurs = dTarget['console'].splitlines()
		print('%s: %s, %d lines natively and %d on the %s' % (szProgram, dTarget['how'], len(aszNative), len(aszOurs), a.target))
		if dTarget['how'] != 'ended':
			print(dTarget['errors'][:1000])
		iMix = 0
		for szN, szO in zip(aszNative, aszOurs):
			if szN.split()[:2] != szO.split()[:2]:
				print('The first difference, Mix %d: g++ %s, the %s %s' % (iMix, ' '.join(szN.split()[1:]), a.target, ' '.join(szO.split()[1:])))
				for szWhich, szText in (('g++', szN), (a.target, szO)):
					aszParts = szText.split()
					if aszParts[0] == 'M':
						iLine = int(aszParts[2])
						print('  %s, line %d: %s' % (szWhich, iLine, aszLines[iLine - 1].strip()[:200]))
				print('  Before it: ' + ', '.join(' '.join(x.split()[1:]) for x in aszNative[max(0, aszNative.index(szN) - 4):aszNative.index(szN)]))
				break
			iMix += szN.startswith('M')
		else:
			print('The same as far as both go')
		for szWhich, aszOut in (('g++', aszNative), (a.target, aszOurs)):
			print('%s: %s' % (szWhich, '; '.join(x[2:] for x in aszOut if x.startswith(('S ', 'T ')))))
	finally:
		if not a.work:
			shutil.rmtree(szWork, ignore_errors=True)


if __name__ == '__main__':
	main()
