#!/usr/bin/env python3
# emi.py: equivalence modulo inputs (CppCompilerLib/DifferentialTestingPlan.txt step 10; Le, Afshari and Su, PLDI
# 2014).  README.md beside this says how to run it.
#
#   python3 emi.py <run> -exe <TestCppCompiler65Lib> [-root <folder>] [-hours 2] [-jobs 12] [-steps 20]
#                  [-min-lines 200] [-variants 50] [-commit <id>]
#
# Each program of a run (difftest.py's folder) that agreed on both targets is made again from its seed, built
# natively with gcc --coverage at -O0 and run (question 22: gcc's coverage, not our line table), and gcov says which
# of its lines never ran.  A variant replaces some of those lines' statements by an empty statement (;): an expression
# statement, break, continue, goto or return, never a declaration, a label or the head of an if, for, while or switch,
# so the program keeps its shape.  The run never reached them, so every variant means what the program meant for that
# run: it must print the same checksum.  A variant is used only if gcc -pedantic-errors takes it and, built natively at
# -O0, it prints the program's checksum; then this compiler builds and runs it on both targets.  A target that doesn't
# agree is a failure, kept as difftest.py keeps one (failures/<set>-<lang>-<seed>-emi<k>, its variant p<seed>e<k>.<lang>
# beside the program as made, original.<lang>), for triage.py and reduce.py as any other.  No second compiler is
# needed: it tests the optimiser on programs of one meaning, where g++ can't help.
#
# Programs shorter than -min-lines (Csmith's lines) are left out: in the first night's sample, every line of a
# program under 200 lines ran.  The programs are taken in seed order, each given one variant, then each a second, and
# so on to -variants, until -hours have gone.  Each variant's lines are chosen with a probability of its own, from
# 0.1 to 0.9, by a generator seeded with the program and the variant's number, so a variant can be made again.
# Leaves emi.csv (a row a variant) and emi.txt (the counts, also printed) in the run's folder.
import argparse, csv, datetime, json, os, random, re, shutil, sys, threading, time
from collections import Counter
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True		#No __pycache__ beside the tools in the checkout.
sys.path.insert(0, HERE)
import difftest

#A statement that can be replaced by ";": a line that ends with ';' and isn't a declaration, a label or a loop's
#head (for (a; b; c) spans one line in Csmith's programs, but a line ending in ';' inside one isn't a statement).
#cppgen.py's programs (set g) declare its classes K<n>, enums E<n>, class templates B<n>, literal classes L<n>, auto and
#constexpr.
DECLARATION = re.compile(r'^(static\s+|const\s+|volatile\s+|register\s+)*(u?int(8|16|32|64)_t|struct\s+S\d+|union\s+U\d+|'
						 r'int|char|short|long|unsigned|signed|void|float|double|K\d+|E\d+|B\d+|L\d+|auto|bool|constexpr)\b')
HEAD = re.compile(r'^(for|while|if|switch|do|else|case|default)\b')
LABEL = re.compile(r'^\w+\s*:')


def Deletable(szLine):
	#Whether a line is one statement that can be replaced by ";".
	szText = szLine.strip()
	if not szText.endswith(';') or szText == ';':
		return False
	if DECLARATION.match(szText) or HEAD.match(szText) or LABEL.match(szText) or szText.startswith(('#', '{', '}')):
		return False
	return szText.count('(') == szText.count(')') and szText.count('{') == szText.count('}') and szText.count('"') % 2 == 0


def Unreached(szGcov):
	#The line numbers gcov's text marks as code that never ran ("#####"), of the program's own file.  A template's
	#lines are listed again for each instance (cppgen.py's programs, set g): a line that ran in any of them, or in the
	#file's own listing, ran.
	setNever = set()
	setRan = set()
	for szLine in szGcov.splitlines():
		aszParts = szLine.split(':', 2)
		if len(aszParts) != 3 or not aszParts[1].strip().isdigit():
			continue
		szCount = aszParts[0].strip().rstrip('*')
		if szCount == '#####':
			setNever.add(int(aszParts[1]))
		elif szCount.isdigit() or re.match(r'^\d+(\.\d+)?[kMGT]?$', szCount):
			setRan.add(int(aszParts[1]))
	return sorted(setNever - setRan)


def Variant(aszLines, aiCandidates, szKey):
	#A variant's text and the lines it replaced: each candidate chosen with the variant's own probability, at least one.
	cRandom = random.Random(szKey)
	fChance = cRandom.uniform(0.1, 0.9)
	aiChosen = [i for i in aiCandidates if cRandom.random() < fChance] or [cRandom.choice(aiCandidates)]
	setChosen = set(aiChosen)
	aszOut = []
	for i, szLine in enumerate(aszLines, 1):
		if i in setChosen:
			szIndent = szLine[:len(szLine) - len(szLine.lstrip())]
			aszOut.append(szIndent + ';')
		else:
			aszOut.append(szLine)
	return '\n'.join(aszOut) + '\n', aiChosen, round(fChance, 3)


class CEmi:
	def __init__(self, a):
		self.a = a
		self.szRun = os.path.abspath(a.run)
		self.szRuntime = os.path.join(self.szRun, 'runtime', 'csmith')
		self.szFailures = os.path.join(self.szRun, 'failures')
		self.szWork = os.path.join(self.szRun, 'emi-work')
		self.szExe = os.path.abspath(a.exe)
		self.cLock = threading.Lock()
		self.aszRefusals = set()

	def Programs(self):
		#The run's programs that agreed on both targets, long enough to have lines that didn't run, in seed order.
		with open(os.path.join(self.szRun, 'summary.csv'), newline='') as f:
			aRows = [r for r in csv.DictReader(f) if r['outcome'] == 'agrees' and int(r['lines'] or 0) >= self.a.min_lines]
		return sorted(aRows, key=lambda r: (int(r['seed']), r['set'], r['lang']))

	def Name(self, r):
		return '%s-%s-%s' % (r['set'], r['lang'], r['seed'])

	def Coverage(self, r):
		#The program made again, checked to be the run's (its native checksum), and its candidate lines; None if not.
		szName = self.Name(r)
		szDir = os.path.join(self.szWork, szName)
		os.makedirs(szDir)
		if r['set'] != difftest.GENERATED:
			with open(os.path.join(szDir, 'platform.info'), 'w') as f:
				f.write(difftest.PlatformInfo(r['set']))
		rc, out, err, t = difftest.Run(difftest.GenerateArgs(r['set'], r['lang'], int(r['seed'])), 120, szDir)
		if rc != 0:
			return None
		szFile = os.path.join(szDir, 'p%s.%s' % (r['seed'], r['lang']))
		with open(szFile, 'w', encoding='latin-1') as f:
			f.write(out)
		szExe = os.path.splitext(szFile)[0]		#Named as the program, so gcc names its coverage files as gcov looks for them.
		rc, out, err, t = difftest.Run(difftest.Compiler(r['lang']) + ['-m32', '-O0', '-w', '--coverage', '-I' + self.szRuntime, szFile, '-o', szExe], 300, szDir)
		if rc != 0:
			return None
		rc, out, err, t = difftest.Run([szExe], difftest.NATIVE_TIMEOUT, szDir)
		if rc != 0 or difftest.Checksum(out) != r['native']:
			return None
		rc, out, err, t = difftest.Run(['gcov', os.path.basename(szFile)], 120, szDir)
		szGcov = os.path.join(szDir, os.path.basename(szFile) + '.gcov')
		if not os.path.exists(szGcov):
			return None
		with open(szGcov, encoding='latin-1') as f:
			aiUnreached = Unreached(f.read())
		with open(szFile, encoding='latin-1') as f:
			aszLines = f.read().splitlines()
		aiCandidates = [i for i in aiUnreached if i <= len(aszLines) and Deletable(aszLines[i - 1])]
		shutil.rmtree(szDir)
		return {'row': r, 'lines': aszLines, 'unreached': len(aiUnreached), 'candidates': aiCandidates}

	def One(self, dProgram, k):
		#Variant k of a program: made, checked natively, run on both targets; kept if a target doesn't agree.
		r = dProgram['row']
		szName = '%s-emi%d' % (self.Name(r), k)
		szDir = os.path.join(self.szWork, szName)
		os.makedirs(szDir)
		szText, aiChosen, fChance = Variant(dProgram['lines'], dProgram['candidates'], szName)
		szFile = os.path.join(szDir, 'p%se%d.%s' % (r['seed'], k, r['lang']))
		with open(szFile, 'w', encoding='latin-1') as f:
			f.write(szText)
		d = {'set': r['set'], 'lang': r['lang'], 'seed': int(r['seed']), 'emi': {'variant': k, 'chance': fChance, 'replaced': aiChosen},
			 'O0': {'checksum': r['native']}}
		aszC = difftest.Compiler(r['lang']) + ['-m32', '-I' + self.szRuntime]
		rc, out, err, t = difftest.Run(aszC + ['-pedantic-errors', '-fsyntax-only', szFile], 300)
		szExe = os.path.join(szDir, 'native')
		if rc == 0:
			rc, out, err, t = difftest.Run(aszC + ['-O0', '-w', szFile, '-o', szExe], 300)
			if rc == 0:
				rc, out, err, t = difftest.Run([szExe], difftest.NATIVE_TIMEOUT)
		if rc != 0 or difftest.Checksum(out) != r['native']:
			d['outcome'] = 'variant not valid'
			shutil.rmtree(szDir)
			return d
		d['ours'] = difftest.Ours(self.szExe, self.szTestDir, szFile, self.szRuntime, self.a.steps)
		d['targets'] = {t: difftest.Outcome(d['ours'], t, r['native']) for t in difftest.TARGETS}
		d['first_errors'] = {t: difftest.FirstError(d['ours'], t) for t in difftest.TARGETS if d['targets'][t] == 'refused'}
		d['outcome'] = 'agrees' if all(o == 'agrees' for o in d['targets'].values()) else 'failed'
		d['kept'] = d['outcome'] == 'failed' and self.Keep(d)
		if d['kept']:
			szKeep = os.path.join(self.szFailures, szName)
			os.makedirs(szKeep)
			shutil.move(szFile, szKeep)
			with open(os.path.join(szKeep, 'original.' + r['lang']), 'w', encoding='latin-1') as f:
				f.write('\n'.join(dProgram['lines']) + '\n')
			d['commit'] = self.szCommit
			with open(os.path.join(szKeep, 'outcome.json'), 'w') as f:
				json.dump(d, f, indent=1)
		shutil.rmtree(szDir)
		return d

	def Keep(self, d):
		#As difftest.py's: wrong code, a crash, a hang, bad stores or no checksum always; a refusal if its first error is
		#new to this EMI run.
		aszErrors = set(d['first_errors'].items())
		with self.cLock:
			bNew = not aszErrors <= self.aszRefusals
			self.aszRefusals |= aszErrors
		return bNew or any(o not in ('agrees', 'refused') for o in d['targets'].values())

	def Go(self):
		a = self.a
		with open(os.path.join(self.szRun, 'run.json')) as f:
			dRun = json.load(f)
		self.szCommit = a.commit or dRun.get('commit', 'unknown')
		shutil.rmtree(self.szWork, ignore_errors=True)
		os.makedirs(self.szWork)
		os.makedirs(self.szFailures, exist_ok=True)
		self.szTestDir = difftest.CopyTree(os.path.abspath(a.root), os.path.join(self.szWork, 'tree'))
		fStart = time.time()
		fDeadline = fStart + a.hours * 3600
		aRows = self.Programs()
		print('EMI on %s: %d programs agreed with %d lines or more; until %s' % (self.szRun, len(aRows), a.min_lines, time.strftime('%H:%M', time.localtime(fDeadline))), flush=True)

		aPrograms = []
		cCounts = Counter()
		aszColumns = ['set', 'lang', 'seed', 'variant', 'chance', 'replaced', 'outcome', 'kept'] + ['%s_%s' % (t, k) for t in difftest.TARGETS for k in ('outcome', 'checksum', 'steps', 'first_error')] + ['runner_s']
		with open(os.path.join(self.szRun, 'emi.csv'), 'w', newline='') as fCsv, ThreadPoolExecutor(a.jobs) as cPool:
			cWriter = csv.writer(fCsv)
			cWriter.writerow(aszColumns)
			#Coverage first, side by side; then the variants a round at a time: every program's first, then its second.
			for dProgram in cPool.map(self.Coverage, aRows):
				if dProgram is None:
					cCounts['not made again'] += 1
				elif not dProgram['candidates']:
					cCounts['no line to replace'] += 1
				else:
					aPrograms.append(dProgram)
			cJobs = ((dProgram, k) for k in range(1, a.variants + 1) for dProgram in aPrograms)
			setRunning = set()
			while True:
				while len(setRunning) < 2 * a.jobs and time.time() < fDeadline:
					tJob = next(cJobs, None)
					if tJob is None:
						break
					setRunning.add(cPool.submit(self.One, *tJob))
				if not setRunning:
					break
				setDone, setRunning = wait(setRunning, return_when=FIRST_COMPLETED)
				for cFuture in setDone:
					d = cFuture.result()
					cCounts[d['outcome']] += 1
					for szTarget, szOutcome in d.get('targets', {}).items():
						if szOutcome != 'agrees':
							cCounts['%s %s' % (szTarget, szOutcome)] += 1
					aRow = [d['set'], d['lang'], d['seed'], d['emi']['variant'], d['emi']['chance'], len(d['emi']['replaced']), d['outcome'], 'yes' if d.get('kept') else '']
					for szTarget in difftest.TARGETS:
						dT = d.get('ours', {}).get('targets', {}).get(szTarget, {})
						aRow += [d.get('targets', {}).get(szTarget, ''), dT.get('checksum') or '', dT.get('steps', ''), d.get('first_errors', {}).get(szTarget, '')]
					aRow.append(d.get('ours', {}).get('wall_s', ''))
					cWriter.writerow(aRow)
					fCsv.flush()
		shutil.rmtree(self.szWork)

		iVariants = sum(cCounts[k] for k in ('agrees', 'failed', 'variant not valid'))
		aszLines = ['EMI (DifferentialTestingPlan.txt step 10), %s to %s, commit %s' % (datetime.datetime.fromtimestamp(fStart).strftime('%H:%M'), datetime.datetime.now().strftime('%H:%M'), self.szCommit),
					'  Programs that agreed, %d lines or more: %d; with lines to replace %d, none %d, not made again %d' % (a.min_lines, len(aRows), len(aPrograms), cCounts['no line to replace'], cCounts['not made again']),
					'  Variants: %d; not valid (gcc refuses or prints another checksum) %d, agrees %d, failed %d (kept %d)' % (iVariants, cCounts['variant not valid'], cCounts['agrees'], cCounts['failed'],
					sum(1 for x in os.listdir(self.szFailures) if '-emi' in x))]
		for szKey in sorted(k for k in cCounts if k.startswith(difftest.TARGETS)):
			aszLines.append('    %s: %d' % (szKey, cCounts[szKey]))
		szReport = '\n'.join(aszLines) + '\n'
		with open(os.path.join(self.szRun, 'emi.txt'), 'w') as f:
			f.write(szReport)
		print(szReport, end='')
		return 0


def main():
	os.environ['LC_ALL'] = 'C'
	p = argparse.ArgumentParser(description='EMI variants of a run\'s programs that agreed (README.md).')
	p.add_argument('run', help='a run\'s folder, ~/CodaphelaDiff/runs/<run>')
	p.add_argument('-exe', required=True, help='TestCppCompiler65Lib, a build of the commit to test')
	p.add_argument('-root', default=os.path.normpath(os.path.join(HERE, '..', '..', '..', '..')), help='the folder holding CommonLibraries and HCP65 the exe was built from')
	p.add_argument('-hours', type=float, default=2)
	p.add_argument('-jobs', type=int, default=12)
	p.add_argument('-steps', type=int, default=20, help='millions of steps a program may run on a target')
	p.add_argument('-min-lines', dest='min_lines', type=int, default=200, help='the shortest program (Csmith\'s lines) to make variants of')
	p.add_argument('-variants', type=int, default=50, help='the most variants of a program')
	p.add_argument('-commit', help='the commit the exe was built from; the run\'s if not given')
	sys.exit(CEmi(p.parse_args()).Go())


if __name__ == '__main__':
	main()
