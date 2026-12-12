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
#
# night.py traces each failure of set g that differs (Trace, question 29) and keeps what it found in the failure's
# trace.json; its shape, the statement with its numbers and its names' numbers left out, is the failure's signature
# in findings.py, so the failures of one construct are a group and a new fault's aren't counted against another's.
import argparse, os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
import difftest

#Found by pattern, as cvise lays a reduced program out its own way.
MIX = re.compile(r'static\s+void\s+Mix\s*\(\s*uint32_t\s+v\s*\)\s*\{')
BEGIN = re.compile(r'platform_main_begin\s*\(\s*\)\s*;')
MAIN = re.compile(r'\bint\s+main\s*\([^)]*\)\s*\{')
END = re.compile(r'platform_main_end\s*\(([^;{}]*?),\s*0\s*\)\s*;')


def IsTraceable(szSource):
	return bool(MIX.search(szSource) and END.search(szSource))


def Instrument(szSource):
	#The program with Mix printing its value and its caller's line once main has begun, and the checksum's terms
	#printed at the end.  #line keeps the lines the program's own.  A reduced program may have lost
	#platform_main_begin: then it is from main's start (what is printed before main is lost on the targets).
	m = MIX.search(szSource)
	j = m.end()
	iDepth = 1
	while iDepth:
		iDepth += (szSource[j] == '{') - (szSource[j] == '}')
		j += 1
	szMix = 'static void MixL(uint32_t v, int l) { if (g_tracing) { printf("M %08lX %d\\n", (unsigned long)v, l); }' + szSource[m.end():j]
	iLine = szSource.count('\n', 0, j) + 1
	szSource = szSource[:m.start()] + 'static int g_tracing = %d;\n' % (not BEGIN.search(szSource) and not MAIN.search(szSource)) + szMix + '\n#define Mix(v) MixL((v), __LINE__)\n#line %d\n' % iLine + szSource[j:]
	szStart = 'printf("S %08lX %08lX\\n", (unsigned long)g_crc, (unsigned long)g_sum); g_tracing = 1;'
	if BEGIN.search(szSource):
		szSource = BEGIN.sub(lambda x: 'platform_main_begin(); ' + szStart, szSource, 1)
	else:
		szSource = MAIN.sub(lambda x: x.group(0) + ' ' + szStart, szSource, 1)
	m = END.search(szSource)
	aszTerms = [' '.join(x.split()) for x in re.split(r'\^', m.group(1))]
	szTerms = ' '.join('printf("T %%08lX %s\\n", (unsigned long)(%s));' % (szTerm.replace('"', ''), szTerm) for szTerm in aszTerms)
	szSource = szSource[:m.start()] + szTerms + ' ' + szSource[m.start():]
	return '#include <stdio.h>\n#line 1\n' + szSource


SHAPE_NUMBER = re.compile(r'\b(0[xX][0-9A-Fa-f]+|\d+)[uUlL]*\b')
SHAPE_NAME = re.compile(r'\b([A-Za-z_]\w*?)\d+\b')


def Shape(szStatement):
	#A statement as a construct: ov3(K12(5u)) and ov7(K1(40u)) are both ov#(K#(N)).
	return ' '.join(SHAPE_NAME.sub(r'\1#', SHAPE_NUMBER.sub('N', szStatement)).split())[:160]


NOT_FUNCTION = re.compile(r'\s*(if|for|while|switch|else|do|try|catch|return)\b')


def Function(aszLines, iLine):
	#The header of the function line iLine (counted from 1) is in, as the generator lays it out (its header, then { on
	#a line of its own, the template line above), shaped; or None, as in a program cvise has laid out its own way.
	iIndent = len(aszLines[iLine - 1]) - len(aszLines[iLine - 1].lstrip('\t'))
	for i in range(iLine - 2, 0, -1):
		szText = aszLines[i]
		iOwn = len(szText) - len(szText.lstrip('\t'))
		if szText.strip() != '{' or iOwn >= iIndent:
			continue
		iIndent = iOwn
		szHeader = re.sub(r'\)\s*:\s.*$', ')', aszLines[i - 1].strip())		#A constructor's, without its initialisers.
		if '(' in szHeader and not NOT_FUNCTION.match(szHeader):
			if i >= 2 and aszLines[i - 2].strip().startswith('template'):
				szHeader = aszLines[i - 2].strip() + ' ' + szHeader
			return Shape(szHeader)
		if iOwn == 0:
			return None
	return None


def Compare(aszNative, aszOurs, aszLines, szHow):
	#Where the trace on the target (aszOurs, its run having ended szHow) first goes another way than the native one:
	#a dict with the first difference (its Mix's number, each side's line and the statement at each), the checksum's
	#terms each side printed, and the shape (Shape) that says what kind of fault it is.
	d = {'how': szHow, 'native_lines': len(aszNative), 'our_lines': len(aszOurs), 'first': None,
		 'terms': {'g++': [x[2:] for x in aszNative if x.startswith(('S ', 'T '))], 'ours': [x[2:] for x in aszOurs if x.startswith(('S ', 'T '))]}}
	iMix = 0
	for i, (szN, szO) in enumerate(zip(aszNative, aszOurs)):
		if szN.split()[:2] != szO.split()[:2]:
			dFirst = {'mix': iMix, 'g++': ' '.join(szN.split()[1:]), 'ours': ' '.join(szO.split()[1:]), 'before': [' '.join(x.split()[1:]) for x in aszNative[max(0, i - 4):i]]}
			for szWhich, szText in (('g++', szN), ('ours', szO)):
				aszParts = szText.split()
				if aszParts[0] == 'M' and len(aszParts) > 2 and 0 < int(aszParts[2]) <= len(aszLines):
					dFirst[szWhich + '_line'] = int(aszParts[2])
					dFirst[szWhich + '_statement'] = aszLines[int(aszParts[2]) - 1].strip()[:200]
			d['first'] = dFirst
			break
		iMix += szN.startswith('M')
	dFirst = d['first']
	if dFirst and szN[0] == 'S':
		d['shape'] = 'before main: ' + ('g_crc' if szN.split()[1] != szO.split()[1] else 'g_sum')
	elif dFirst and 'g++_statement' in dFirst and 'ours_statement' in dFirst:
		#Another function run, as a call chose another overload, names both; else the statement.
		aszFunctions = [Function(aszLines, dFirst[x + '_line']) for x in ('g++', 'ours')] if dFirst['g++_line'] != dFirst['ours_line'] else [None]
		d['shape'] = 'in %s, not %s' % tuple(aszFunctions) if None not in aszFunctions and aszFunctions[0] != aszFunctions[1] else Shape(dFirst['g++_statement'])
	elif szHow != 'ended':
		d['shape'] = 'did not end: ' + szHow
	elif dFirst and 'g++_statement' in dFirst:
		d['shape'] = 'a Mix missing: ' + Shape(dFirst['g++_statement'])
	elif dFirst and 'ours_statement' in dFirst:
		d['shape'] = 'an extra Mix: ' + Shape(dFirst['ours_statement'])
	elif dFirst:
		d['shape'] = 'the term ' + Shape(' '.join(szN.split()[2:]))
	elif len(aszNative) != len(aszOurs):
		d['shape'] = 'ends early' if len(aszOurs) < len(aszNative) else 'goes on'
	else:
		d['shape'] = 'the same'
	return d


def Program(szFailure):
	#A failure folder's program of set g (reduced.cpp, else its p<seed>.cpp) and its runtime folder, or a .cpp file.
	if szFailure.endswith('.cpp'):
		return szFailure, HERE
	aszFiles = [f for f in os.listdir(szFailure) if re.match(r'(reduced|p\d+)\.cpp$', f)]
	if not aszFiles:
		return None, None
	szProgram = os.path.join(szFailure, sorted(aszFiles)[-1] if 'reduced.cpp' not in aszFiles else 'reduced.cpp')
	szInclude = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(szFailure))), 'runtime', 'csmith')
	return szProgram, szInclude if os.path.isdir(szInclude) else HERE


def Trace(szProgram, szInclude, szExe, szRoot, szTarget, iSteps, szWork):
	#szProgram traced natively and on szTarget (Compare's dict, with 'program' and 'target'), in szWork, whose copy of
	#the test folder (from szRoot) is made once and kept for the next trace; or a dict with 'error'.
	with open(szProgram, encoding='latin-1') as f:
		szSource = f.read()
	d = {'program': szProgram, 'target': szTarget}
	if not IsTraceable(szSource):
		return dict(d, error='not a program of cppgen.py\'s, or reduced past its Mix or its end')
	os.makedirs(szWork, exist_ok=True)
	szFile = os.path.join(szWork, 'trace.cpp')
	with open(szFile, 'w') as f:
		f.write(Instrument(szSource))
	szNative = os.path.join(szWork, 'trace')
	c = subprocess.run(['g++', '-std=c++14', '-m32', '-w', '-I' + HERE, '-I' + szInclude, szFile, '-o', szNative], capture_output=True, text=True)
	if c.returncode:
		return dict(d, error='g++ refused it: ' + c.stderr[:1000])
	try:
		aszNative = subprocess.run([szNative], capture_output=True, text=True, timeout=60).stdout.splitlines()
	except subprocess.TimeoutExpired:
		return dict(d, error='it ran past 60 s natively')
	szTestDir = os.path.join(szWork, 'tree', 'HCP65', 'Tests', 'TestCppCompiler65Lib', 'TestCppCompiler65Lib')
	if not os.path.isdir(szTestDir):
		szTestDir = difftest.CopyTree(szRoot, os.path.join(szWork, 'tree'))
	dOurs = difftest.Ours(szExe, szTestDir, szFile, szInclude, iSteps, szTarget)
	dTarget = dOurs['targets'].get(szTarget)
	if not dTarget:
		return dict(d, error='the runner gave nothing for %s: %s %s' % (szTarget, dOurs['rc'], dOurs['stderr'][-500:]))
	d.update(Compare(aszNative, dTarget['console'].splitlines(), szSource.split('\n'), dTarget['how']))
	if dTarget['how'] != 'ended':
		d['errors'] = dTarget['errors'][:1000]
	return d


def main():
	p = argparse.ArgumentParser(description='Where a program of set g first differs between g++ and this compiler.')
	p.add_argument('failure', help='a failure folder of set g (failures/g-cpp-<seed>), or a .cpp file')
	p.add_argument('-exe', required=True, help='the TestCppCompiler65Lib binary')
	p.add_argument('-root', default=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(HERE)))), help='the folder holding CommonLibraries and HCP65 the binary was built from')
	p.add_argument('-target', default='65C64', choices=difftest.TARGETS)
	p.add_argument('-steps', type=int, default=400, help='millions of steps: printing every Mix makes it slower')
	p.add_argument('-work', help='where the copy of the test folder goes (kept, for the next trace); else a temporary one')
	a = p.parse_args()

	szProgram, szInclude = Program(a.failure)
	if not szProgram:
		sys.exit('No program of set g in ' + a.failure)
	szWork = a.work or tempfile.mkdtemp(prefix='trace-')
	try:
		d = Trace(szProgram, szInclude, a.exe, a.root, a.target, a.steps, szWork)
	finally:
		if not a.work:
			shutil.rmtree(szWork, ignore_errors=True)
	if 'error' in d:
		sys.exit('%s: %s' % (szProgram, d['error']))
	print('%s: %s, %d lines natively and %d on the %s' % (szProgram, d['how'], d['native_lines'], d['our_lines'], a.target))
	if d.get('errors'):
		print(d['errors'])
	dFirst = d['first']
	if dFirst:
		print('The first difference, Mix %d: g++ %s, the %s %s' % (dFirst['mix'], dFirst['g++'], a.target, dFirst['ours']))
		for szWhich, szName in (('g++', 'g++'), ('ours', a.target)):
			if szWhich + '_line' in dFirst:
				print('  %s, line %d: %s' % (szName, dFirst[szWhich + '_line'], dFirst[szWhich + '_statement']))
		print('  Before it: ' + ', '.join(dFirst['before']))
	else:
		print('The same as far as both go')
	print('Its shape: ' + d['shape'])
	for szWhich, szName in (('g++', 'g++'), ('ours', a.target)):
		print('%s: %s' % (szName, '; '.join(d['terms'][szWhich])))


if __name__ == '__main__':
	main()
