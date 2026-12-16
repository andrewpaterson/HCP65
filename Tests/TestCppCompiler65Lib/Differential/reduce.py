#!/usr/bin/env python3
# reduce.py: a failing program kept by difftest.py, shrunk by cvise while it still fails the same way
# (CppCompilerLib/DifferentialTestingPlan.txt step 6).  README.md beside this says how to run it.
#
#   python3 reduce.py <run>/failures/<set>-<lang>-<seed> -exe <TestCppCompiler65Lib> [-target W65C816|65C64]
#                     [-root <folder>] [-jobs 12] [-hours 1] [-steps 20]
#   python3 reduce.py -test <reduce.json> <program>		(cvise's interestingness test; cvise runs it)
#
# The program's Csmith runtime is put into it first (its #include "..." lines that name a file of the run's runtime),
# so cvise shrinks the runtime too and the result stands alone.  The failure kept is the first target's that didn't
# agree (or -target's), and a smaller program is kept only if, on that target:
#   refused: gcc or g++ -pedantic-errors accepts it, clang finds nothing of the kinds below in it, and this
#     compiler refuses it with the same first error (difftest.Message's form);
#   slow or timeout compiling (a slow compile, step 13): valid as a refusal's, and this compiler's compile is still
#     going after difftest.REDUCE_SLOW s (20; question 43), whatever the program then does (it needn't run, nor have
#     main): the runner is stopped then and runs a program a million steps at most, so a try takes 20 s, not 600;
#   anything else (differs, unfinished, stopped, bad stores, no checksum, crashed, timeout): it is valid as above;
#     gcc or g++ -m32 at -O0 and -O2, and clang -m32, build it with no warning of the kinds that hide undefined
#     behaviour, and run it to the same checksum within 5 s; avr-gcc -Werror=format takes it (a 16 bit int: no
#     uint32_t printed by %X), and the runtime's checksum printing is as it was; on the W65C816 (Csmith's sets only:
#     safe_math.h's branches), built natively with a 16 bit INT_MAX (int16_limits.h) it prints the same checksum; and
#     this compiler's outcome is the same (for differs, a checksum other than the native one).  For a W65C816
#     difference, the AVR (avr-gcc on simavr, a 16 bit int, its output avr_stdout.h's, as cvise strips the program's
#     own) doesn't print the W65C816's checksum, while the program fits the AVR (question 19: a reduction otherwise
#     drifts to a difference of the width, a uint16_t compared with a signed value; set g's too, which cvise strips of
#     casts, avr-g++ finding what it uses of C++'s library in avr_std: 2026-12-12-1's g-cpp-1020 drifted to an
#     int16_t times 41).  Last, as they are slowest: built with UBSan and ASan it runs clean to the same checksum, and
#     built without copy elision (g++ -fno-elide-constructors) it prints it too: C++14 allows an elision but doesn't
#     require one, and a reduction otherwise drifts to a program whose copies are seen (cppgen.py's g-cpp-16,
#     2026-12-12).  Reducers make undefined behaviour from defined programs, hence two compilers and both sanitizers.
# Leaves reduced.<c|cpp> and reduce.json (what was kept, sizes, times, and for a W65C816 difference the AVR's view of
# the result) in the failure's folder; the work folder is deleted.
import argparse, json, os, re, shutil, signal, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True		#No __pycache__ beside the tools in the checkout.
sys.path.insert(0, HERE)
import difftest, triage

NATIVE_TIMEOUT = 5
AVR_TIMEOUT = 10		#simavr on a program being reduced: the first night's ran in 13 ms to a few seconds.
GCC_WARNINGS = ['-Wall', '-Wextra', '-Werror=format', '-Werror=uninitialized', '-Werror=maybe-uninitialized', '-Werror=sequence-point', '-Werror=return-type',
				'-Werror=array-bounds', '-Werror=div-by-zero', '-Werror=shift-count-overflow', '-Werror=shift-negative-value',
				'-Werror=aggressive-loop-optimizations', '-Werror=stringop-overflow']
CLANG_WARNINGS = ['-Wall', '-Wextra', '-Werror=format', '-Werror=uninitialized', '-Werror=sometimes-uninitialized', '-Werror=conditional-uninitialized',
				  '-Werror=unsequenced', '-Werror=return-type', '-Werror=array-bounds', '-Werror=division-by-zero',
				  '-Werror=shift-count-overflow', '-Werror=shift-negative-value']
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"\s*$')
#The runtime's checksum printing (platform_generic.h's platform_main_end), white space aside: a program that has lost
#it isn't kept, as cvise otherwise makes it print by an int, or a cast to one, which a 16 bit int prints half of, so
#the W65C816 "differs" only for that (2026-12-09-1's a-c-53016, twice).
CHECKSUM_PRINT = ['platform_main_end(uint32_tcrc,', 'printf("checksum=%04X%04X\\n",(unsignedint)(crc>>16),(unsignedint)(crc&0xFFFFu));']
#avr-g++ with -fexceptions: it has no runtime for them, but the format check builds nothing (set g's seed 96 throws).
AVR_COMPILER = {'c': ['avr-gcc', '-std=c99'], 'cpp': ['avr-g++', '-std=c++14', '-fexceptions', '-I' + triage.AVR_STD]}


def Inline(szText, szRuntime, aszOpen=()):
	#szText with each #include "x" whose x is in szRuntime replaced by x's text, at every #include (the headers'
	#guards keep a second copy empty, and a copy in a dead branch mustn't stand for the live one); the others (in
	#branches for platforms nobody defines) are left for cvise to remove.  aszOpen: the files being inlined, so a
	#file including itself isn't followed.
	aszLines = []
	for szLine in szText.splitlines():
		m = INCLUDE.match(szLine)
		szPath = os.path.join(szRuntime, m.group(1)) if m else None
		if szPath and os.path.exists(szPath) and m.group(1) not in aszOpen:
			with open(szPath, encoding='latin-1') as f:
				aszLines.append(Inline(f.read(), szRuntime, aszOpen + (m.group(1),)))
		else:
			aszLines.append(szLine)
	return '\n'.join(aszLines)


def Native(aszCompiler, szFile, szExe, aszOptions):
	#The checksum szFile prints built with aszCompiler, or None if it doesn't build, warns, fails or runs too long.
	szExe = os.path.abspath(szExe)
	rc, out, err, t = difftest.Run(aszCompiler + ['-m32'] + aszOptions + [szFile, '-o', szExe], 300)
	if rc != 0:
		return None
	rc, out, err, t = difftest.Run([szExe], NATIVE_TIMEOUT, dEnv=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'))
	if rc != 0 or err.strip():
		return None
	return difftest.Checksum(out)


def Test(szConfig, szFile):
	#cvise's test: '' if szFile (in the current folder) still fails as the config says, else the check it failed.
	with open(szConfig) as f:
		d = json.load(f)
	szFile = os.path.abspath(szFile)
	szLang = d['lang']
	aszCompiler = difftest.Compiler(szLang)
	rc, out, err, t = difftest.Run(aszCompiler + ['-m32', '-pedantic-errors', '-fsyntax-only', szFile], 300)
	if rc != 0:
		return 'not valid (-pedantic-errors): ' + (err.splitlines() or [''])[0]
	aszClang = ['clang-18', '-std=c99'] if szLang == 'c' else ['clang++-18', '-std=c++14']		#clang++ links C++'s runtime.
	bSafeMath = d.get('set') != difftest.GENERATED		#Csmith's: safe_math.h picks its branches by INT_MAX.
	bSlow = d['kind'] in difftest.SLOW_KINDS
	if d['kind'] == 'refused' or bSlow:
		#clang's warnings that hide undefined behaviour, without building: an index past an array a reduced
		#program's initialiser makes, which -pedantic-errors doesn't see.
		rc, out, err, t = difftest.Run(aszClang + ['-m32', '-fsyntax-only'] + CLANG_WARNINGS + [szFile], 300)
		if rc != 0:
			return 'clang with warnings: ' + (err.splitlines() or [''])[0]
	if bSlow:
		dOurs = difftest.Ours(d['exe'], d['test_dir'], szFile, d['include'], 1, d['target'], (), difftest.REDUCE_SLOW)
		if difftest.SlowKind(dOurs, d['target'], difftest.REDUCE_SLOW):
			return ''
		return 'compiled in %s s' % dOurs['targets'].get(d['target'], {}).get('compile_s')
	szReference = None
	if d['kind'] != 'refused':
		with open(szFile, encoding='latin-1') as f:
			szBare = re.sub(r'\s', '', f.read())
		if not all(x in szBare for x in CHECKSUM_PRINT):
			return 'the runtime\'s checksum printing changed'
		#printf's formats as a 16 bit int sees them: a reducer drops a cast and prints a uint32_t by %X, which reads an
		#int, so the W65C816 prints part of it, and on -m32 the two are one type, so no warning above says so.
		rc, out, err, t = difftest.Run(AVR_COMPILER[szLang] + ['-mmcu=atmega1284p', '-fsyntax-only', '-Wformat', '-Werror=format', szFile], 300)
		if rc != 0:
			return 'avr-gcc -Werror=format (a 16 bit int): ' + (err.splitlines() or [''])[0]
		szReference = Native(aszCompiler, szFile, 'n0', ['-O0', '-w'])
		if szReference is None:
			return 'native -O0 failed'

	dOurs = difftest.Ours(d['exe'], d['test_dir'], szFile, d['include'], d['steps'], d['target'])
	if d['kind'] == 'refused':
		if difftest.Outcome(dOurs, d['target'], None) != 'refused':
			return 'not refused'
		szMessage = difftest.FirstError(dOurs, d['target'])
		return '' if szMessage == d['message'] else 'refused with another first error: ' + szMessage
	szOutcome = difftest.Outcome(dOurs, d['target'], szReference)
	if szOutcome != d['kind']:
		return 'the target\'s outcome is ' + szOutcome

	if d['target'] == 'W65C816':
		#The W65C816's int is 16 bits: a program whose safe_math branches for that alone print its checksum differs for
		#the width, not the compiler (int16_limits.h).
		if bSafeMath and Native(aszCompiler, szFile, 'n16', ['-O0', '-w', '-include', os.path.join(HERE, 'int16_limits.h')]) != szReference:
			return 'a 16 bit INT_MAX changes the checksum'
		if d['kind'] == 'differs':
			#C's own promotions, which the 16 bit INT_MAX build keeps at 32 bits: the AVR's int is 16 bits too.
			dAvr = triage.Avr(szFile, szLang, d['include'], '.', False, AVR_TIMEOUT)
			if dAvr.get('fits') and dAvr.get('checksum') and dAvr['checksum'] == dOurs['targets'][d['target']]['checksum']:
				return 'the AVR (a 16 bit int) prints the W65C816\'s checksum'
	for szCheck, aszC, aszOptions in (('-O2 with warnings', aszCompiler, ['-O2'] + GCC_WARNINGS), ('clang with warnings', aszClang, ['-O1'] + CLANG_WARNINGS),
									  ('UBSan and ASan', aszCompiler, ['-O0', '-w', '-fsanitize=undefined,address', '-fno-sanitize-recover=all']),
('no copy elision', aszCompiler, ['-O0', '-w', '-fno-elide-constructors'])):
		if Native(aszC, szFile, 'n1', aszOptions) != szReference:
			return szCheck + ' failed or printed another checksum'
	return ''


def KillGroup(cProcess):
	try:
		os.killpg(cProcess.pid, signal.SIGTERM)
		cProcess.wait(30)
	except (ProcessLookupError, subprocess.TimeoutExpired):
		os.killpg(cProcess.pid, signal.SIGKILL)


def Reduce(a):
	szFailure = os.path.abspath(a.failure)
	with open(os.path.join(szFailure, 'outcome.json')) as f:
		dOutcome = json.load(f)
	szLang = dOutcome['lang']
	aszPrograms = [x for x in os.listdir(szFailure) if x.startswith('p') and x.endswith('.' + szLang)]
	if len(aszPrograms) != 1:
		print('%s: no program p<seed>.%s' % (szFailure, szLang))
		return 2
	szTarget = a.target or next(t for t in difftest.TARGETS if dOutcome['targets'][t] not in ('agrees', 'not run'))
	szKind = dOutcome['targets'][szTarget]
	if szKind == 'agrees':
		print('%s agrees on %s: nothing to reduce' % (szFailure, szTarget))
		return 2
	szRuntime = os.path.abspath(a.runtime or os.path.join(szFailure, '..', '..', 'runtime', 'csmith'))

	szWork = os.path.join(szFailure, 'reduce')
	shutil.rmtree(szWork, ignore_errors=True)
	os.makedirs(szWork)
	szTestDir = difftest.CopyTree(os.path.abspath(a.root), os.path.join(szWork, 'tree'))
	with open(os.path.join(szFailure, aszPrograms[0]), encoding='latin-1') as f:
		szText = Inline(f.read(), szRuntime) + '\n'
	szFile = os.path.join(szWork, 'reduced.' + szLang)
	with open(szFile, 'w', encoding='latin-1') as f:
		f.write(szText)
	dConfig = {'set': dOutcome.get('set'), 'lang': szLang, 'kind': szKind, 'target': szTarget, 'exe': os.path.abspath(a.exe), 'test_dir': szTestDir,
			   'include': szRuntime, 'steps': a.steps,
			   'message': dOutcome.get('first_errors', {}).get(szTarget) if szKind == 'refused' else None}
	szConfig = os.path.join(szWork, 'reduce.json')
	with open(szConfig, 'w') as f:
		json.dump(dConfig, f, indent=1)
	szScript = os.path.join(szWork, 'test.sh')
	with open(szScript, 'w') as f:
		f.write('#!/bin/sh\nexec python3 %s -test %s %s\n' % (os.path.abspath(__file__), szConfig, os.path.basename(szFile)))
	os.chmod(szScript, 0o755)

	dResult = {'program': aszPrograms[0], 'target': szTarget, 'kind': szKind, 'message': dConfig['message'],
			   'started': time.strftime('%Y-%m-%dT%H:%M:%S'), 'lines_before': szText.count('\n'), 'bytes_before': len(szText)}
	fStart = time.time()
	cWithIt = subprocess.run([sys.executable, os.path.abspath(__file__), '-test', szConfig, szFile], cwd=szWork, capture_output=True, text=True, errors='replace')
	dResult['first_test_s'] = round(time.time() - fStart, 1)
	if cWithIt.returncode != 0:
		dResult['result'] = 'not reduced: the program as it is fails the test (%s)' % (cWithIt.stderr.strip()[-500:] or cWithIt.returncode)
	else:
		print('Reducing %s (%s on %s), %d lines; at most %g hours' % (szFailure, szKind, szTarget, dResult['lines_before'], a.hours), flush=True)
		with open(os.path.join(szWork, 'cvise.log'), 'w') as fLog:
			#cvise reads a key from stdin as it goes, which nohup leaves unreadable (EBADF): give it an empty one.
			#cvise's own limit on a try: a slow compile's test stops the runner sooner (difftest.REDUCE_SLOW).
			szTimeout = str(difftest.REDUCE_SLOW + 30 if szKind in difftest.SLOW_KINDS else 600)
			cProcess = subprocess.Popen(['cvise', '--n', str(a.jobs), '--timeout', szTimeout, '--tidy', szScript, os.path.basename(szFile)], cwd=szWork, stdin=subprocess.DEVNULL, stdout=fLog, stderr=subprocess.STDOUT, start_new_session=True)
			try:
				cProcess.wait(a.hours * 3600)
				dResult['result'] = 'reduced' if cProcess.returncode == 0 else 'cvise failed (%d): see the log' % cProcess.returncode
			except subprocess.TimeoutExpired:
				KillGroup(cProcess)
				dResult['result'] = 'stopped at the time limit: the smallest program so far'
		with open(os.path.join(szWork, 'cvise.log')) as f:
			dResult['cvise_log_tail'] = f.read()[-1500:]
	dResult['seconds'] = round(time.time() - fStart)
	if szTarget == 'W65C816' and szKind == 'differs' and dOutcome.get('set') != difftest.GENERATED:
		#What the AVR makes of the result, to read beside it: while the program didn't fit, the test skipped the AVR.
		dResult['avr'] = triage.Avr(szFile, szLang, szRuntime, szWork, False, AVR_TIMEOUT)
	with open(szFile, encoding='latin-1') as f:
		szReduced = f.read()
	dResult['lines_after'] = szReduced.count('\n')
	dResult['bytes_after'] = len(szReduced)
	shutil.copy(szFile, os.path.join(szFailure, 'reduced.' + szLang))
	with open(os.path.join(szFailure, 'reduce.json'), 'w') as f:
		json.dump(dResult, f, indent=1)
	shutil.rmtree(szWork)
	print('%s: %s; %d lines to %d in %d s' % (os.path.basename(szFailure), dResult['result'], dResult['lines_before'], dResult['lines_after'], dResult['seconds']))
	return 0


def main():
	if len(sys.argv) == 4 and sys.argv[1] == '-test':
		szFailed = Test(sys.argv[2], sys.argv[3])
		if szFailed:
			sys.stderr.write(szFailed + '\n')
		sys.exit(1 if szFailed else 0)
	p = argparse.ArgumentParser(description='A failing program shrunk by cvise (README.md).')
	p.add_argument('failure', help='a failure\'s folder, <run>/failures/<set>-<lang>-<seed>')
	p.add_argument('-exe', required=True, help='TestCppCompiler65Lib, the build the failure was found with')
	p.add_argument('-target', choices=difftest.TARGETS, help='the target whose failure is kept; the first that failed if not given')
	p.add_argument('-root', default=os.path.normpath(os.path.join(HERE, '..', '..', '..', '..')), help='the folder holding CommonLibraries and HCP65 the exe was built from')
	p.add_argument('-runtime', help='the Csmith runtime the program was built with; the run\'s runtime/csmith if not given')
	p.add_argument('-jobs', type=int, default=12)
	p.add_argument('-hours', type=float, default=1)
	p.add_argument('-steps', type=int, default=20, help='millions of steps a program may run on the target')
	sys.exit(Reduce(p.parse_args()))


if __name__ == '__main__':
	main()
