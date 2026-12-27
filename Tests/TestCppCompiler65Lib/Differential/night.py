#!/usr/bin/env python3
# night.py: a night's differential run (CppCompilerLib/DifferentialTestingPlan.txt step 9).  README.md beside this
# says how to run it.
#
#   python3 night.py [-hours 4] [-gen-hours 4] [-emi-hours 2] [-trace-hours 1] [-reduce-hours 2] [-jobs 12] [-min-free 50]
#                    [-seed <first>] [-gen-seed <first>] [-keep]
#
# 1. Refuses to start with less than -min-free GB free, or while another night's run is going.
# 2. Snapshots what is committed (git archive HEAD of CommonLibraries, and of HCP65's Libraries and this suite) into
#    ~/CodaphelaDiff/night/<run>/src: uncommitted work in the checkouts is not tested and is never touched.
# 3. Builds the snapshot's TestCppCompiler65Lib, Release x64, in ~/CodaphelaDiff/night/<run>/build.
# 4. difftest.py for -hours, from the seed after the last night's (~/CodaphelaDiff/night/next_seed), then for
#    -gen-hours our own generator's, cppgen.py, from the seed after its last night's (next_gen_seed; step 11, question
#    26: 3 of Csmith's 7 hours and 1 more).
# 4b. emi.py for -emi-hours on that run's programs that agreed, both generators' (step 10; question 23: added after
#    the programs, not taken from them): their variants' failures go in the run's failures folder with the rest.
# 5. triage.py on every kept failure; then, for each group of the compiler's failures (pile d) that no open finding
#    is marked with (or by a pattern of patterns.txt) and known.txt doesn't list, reduce.py on its first failure and
#    triage.py again, for at most -reduce-hours.  A fixed finding's mark (its "Since:" line) explains a failure only
#    of a build without the fix: one of a build with it is failing again, or a new fault with the same signature
#    (a wrong code signature is little more than "differs"), so it is reduced too (DifferentialTestingPlan.txt
#    question 20).  Failures counted against a fixed finding by a build that has the fix are reported first.
#    Before grouping, each failure of set g whose program differs is traced (trace.py, for at most -trace-hours,
#    question 29): the shape of the statement where it first differs is its signature, so a group is one construct.
# 6. The morning's report, night.txt in the run's folder (~/CodaphelaDiff/runs/<run>), also printed.
# 7. Deletes the snapshot and its build (unless -keep).
import argparse, datetime, json, os, queue, shutil, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True		#No __pycache__ beside the tools in the checkout.
sys.path.insert(0, HERE)
import findings, trace

CHECKOUTS = os.path.normpath(os.path.join(HERE, '..', '..', '..', '..'))
FIRST_SEED = 10001									#Above the seeds the plan's steps 1 to 4 ran.


def Log(szText):
	print('%s %s' % (time.strftime('%H:%M:%S'), szText), flush=True)


def Run(aszArgs, szLog=None, szCwd=None):
	#Return code; the output to szLog (appended) or to ours.
	if szLog:
		with open(szLog, 'a') as f:
			return subprocess.run(aszArgs, cwd=szCwd, stdout=f, stderr=subprocess.STDOUT).returncode
	return subprocess.run(aszArgs, cwd=szCwd).returncode


def Output(aszArgs):
	return subprocess.run(aszArgs, capture_output=True, text=True).stdout.strip()


def Size(szPath):
	iBytes = 0
	for szDir, aszDirs, aszFiles in os.walk(szPath):
		for szFile in aszFiles:
			szFull = os.path.join(szDir, szFile)
			if not os.path.islink(szFull):
				iBytes += os.path.getsize(szFull)
	return iBytes


class CNight:
	def __init__(self, a):
		self.a = a
		self.szNight = os.path.expanduser(a.work)
		self.szRuns = os.path.expanduser(a.runs)
		self.szLock = os.path.join(self.szNight, 'lock')
		self.szNext = os.path.join(self.szNight, 'next_seed')
		self.szNextGen = os.path.join(self.szNight, 'next_gen_seed')		#cppgen.py's.
		self.aszReport = []
		self.dTimes = {}

	def Locked(self):
		#Another night's run going: its lock names a process that is still alive.
		if not os.path.exists(self.szLock):
			return False
		with open(self.szLock) as f:
			szPid = f.read().strip()
		try:
			os.kill(int(szPid), 0)
			return True
		except (ValueError, ProcessLookupError):
			return False
		except PermissionError:
			return True

	def Phase(self, szName, fStart):
		self.dTimes[szName] = time.time() - fStart

	def Snapshot(self):
		#What is committed: CommonLibraries whole, HCP65's Libraries (Assembler65Lib, CppCompiler65Lib, Libc65), this suite.
		dCommits = {}
		for szRepo, aszPaths in (('CommonLibraries', []), ('HCP65', ['Libraries', 'Tests/TestCppCompiler65Lib'])):
			szRepoDir = os.path.join(CHECKOUTS, szRepo)
			dCommits[szRepo] = Output(['git', '-C', szRepoDir, 'rev-parse', '--short', 'HEAD'])
			szDest = os.path.join(self.szSrc, szRepo)
			os.makedirs(szDest)
			cArchive = subprocess.Popen(['git', '-C', szRepoDir, 'archive', 'HEAD'] + aszPaths, stdout=subprocess.PIPE)
			rc = subprocess.run(['tar', '-x', '-C', szDest], stdin=cArchive.stdout).returncode
			cArchive.stdout.close()
			if cArchive.wait() != 0 or rc != 0:
				raise RuntimeError('git archive of %s failed' % szRepo)
			if Output(['git', '-C', szRepoDir, 'status', '--porcelain', '--untracked-files=no']):
				dCommits[szRepo + '_uncommitted'] = True
		return dCommits

	def Build(self, szLog):
		szSource = os.path.join(self.szSrc, 'HCP65', 'Tests', 'TestCppCompiler65Lib')
		if Run(['cmake', '-S', szSource, '-B', self.szBuild, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DBASELIB_64=ON'], szLog) != 0:
			return None
		if Run(['cmake', '--build', self.szBuild, '-j', str(self.a.jobs), '--target', 'TestCppCompiler65Lib'], szLog) != 0:
			return None
		szExe = os.path.join(self.szBuild, 'TestCppCompiler65Lib')
		return szExe if os.path.exists(szExe) else None

	def Triage(self, aszFailures, szLog):
		#Each in its own process, its work folder in its failure's folder; the jobs side by side.
		def One(szFailure):
			return Run([sys.executable, os.path.join(HERE, 'triage.py'), szFailure, '-exe', self.szExe, '-root', self.szSrc, '-runtime', self.szRuntime, '-commit', self.szCommit, '-steps', str(self.a.steps)], szLog + '.' + os.path.basename(szFailure))
		with ThreadPoolExecutor(self.a.jobs) as cPool:
			list(cPool.map(One, aszFailures))
		with open(szLog, 'a') as f:
			for szFailure in aszFailures:
				szPart = szLog + '.' + os.path.basename(szFailure)
				if os.path.exists(szPart):
					with open(szPart) as fPart:
						f.write(fPart.read())
					os.remove(szPart)

	def Traces(self, aszFailures, szWork, szLog):
		#Each failure of set g whose program differs on a target traced there, the 65C64 first (trace.py; question 29),
		#side by side, each job in its own work folder (its copy of the test folder made once), none started after
		#-trace-hours.  What it found goes in the failure's trace.json, for findings.Signature.  How many were traced.
		aWork = []
		for szFailure in aszFailures:
			dOutcome = findings.Load(szFailure, 'outcome.json') or {}
			aszTargets = sorted((t for t, k in dOutcome.get('targets', {}).items() if k == 'differs'), key=lambda t: t != '65C64')
			szProgram, szInclude = trace.Program(szFailure)
			if aszTargets and szProgram and not os.path.exists(os.path.join(szFailure, 'trace.json')):
				with open(szProgram, encoding='latin-1') as f:
					if trace.IsTraceable(f.read()):
						aWork.append((szFailure, szProgram, szInclude, aszTargets[0]))
		cSlots = queue.Queue()
		for i in range(self.a.jobs):
			cSlots.put(os.path.join(szWork, 'trace%d' % i))
		fDeadline = time.time() + self.a.trace_hours * 3600

		def One(tWork):
			szFailure, szProgram, szInclude, szTarget = tWork
			if time.time() > fDeadline:
				return None
			szSlot = cSlots.get()
			try:
				d = trace.Trace(szProgram, szInclude, self.szExe, self.szSrc, szTarget, 400, szSlot)
			finally:
				cSlots.put(szSlot)
			with open(os.path.join(szFailure, 'trace.json'), 'w') as f:
				json.dump(d, f, indent=1)
			return '%s %s: %s' % (os.path.basename(szFailure), szTarget, d.get('shape') or d.get('error'))
		with ThreadPoolExecutor(self.a.jobs) as cPool:
			aszDone = [x for x in cPool.map(One, aWork) if x]
		with open(szLog, 'a') as f:
			f.write(''.join(x + '\n' for x in aszDone))
			if len(aszDone) < len(aWork):
				f.write('%d not traced: past -trace-hours\n' % (len(aWork) - len(aszDone)))
		return len(aszDone), len(aWork)

	def NewGroups(self):
		#Tonight's groups of the compiler's failures that are new (findings.Rows' 'new'): no failure of any run marked
		#with an open finding has their signature, no pattern of an open finding's matches it, a fixed finding's only
		#if the build hasn't the fix, and known.txt doesn't list their refusal.  A fault on both targets is one group,
		#keyed by findings.Signature without its target; each group has its targets, its failures, the first to
		#reduce, and the fixed finding whose signature it has, if any.
		aRows, dMarked = findings.Rows([self.szFailures])
		dGroups = {}
		for r in aRows:
			if not r['new']:
				continue
			dGroup = dGroups.setdefault(r['sig'][1:], {'targets': [], 'failures': [], 'fixed': r['counted']})
			if r['target'] not in dGroup['targets']:
				dGroup['targets'].append(r['target'])
			if r['failure'] not in dGroup['failures']:
				dGroup['failures'].append(r['failure'])
		for dGroup in dGroups.values():
			dGroup['targets'].sort(key=lambda t: t != 'W65C816')
		return sorted(dGroups.items(), key=lambda kv: (findings.WORST.get(kv[0][0], 4), kv[1]['targets'][0] != 'W65C816'))

	def Go(self):
		a = self.a
		os.makedirs(self.szNight, exist_ok=True)
		os.makedirs(self.szRuns, exist_ok=True)
		fFree = shutil.disk_usage(self.szNight).free / (1 << 30)
		if fFree < a.min_free:
			Log('%.1f GB free in %s, less than the %d GB a night needs (-min-free): not started' % (fFree, self.szNight, a.min_free))
			return 2
		if self.Locked():
			Log('another night\'s run is going (%s): not started' % self.szLock)
			return 2
		with open(self.szLock, 'w') as f:
			f.write(str(os.getpid()))
		try:
			return self.Night(fFree)
		finally:
			os.remove(self.szLock)

	def Night(self, fFree):
		a = self.a
		fNight = time.time()
		szStamp = datetime.datetime.now().strftime('%Y-%m-%d-%H%M')
		szWork = os.path.join(self.szNight, szStamp)
		self.szSrc = os.path.join(szWork, 'src')
		self.szBuild = os.path.join(szWork, 'build')
		szLogs = os.path.join(szWork, 'logs')
		os.makedirs(szLogs)
		Log('Night %s: %.0f GB free; work in %s' % (szStamp, fFree, szWork))

		fStart = time.time()
		dCommits = self.Snapshot()
		self.szCommit = '%s (HCP65 %s)' % (dCommits['CommonLibraries'], dCommits['HCP65'])
		self.Phase('snapshot', fStart)
		Log('Snapshot of %s' % self.szCommit)

		fStart = time.time()
		self.szExe = self.Build(os.path.join(szLogs, 'build.txt'))
		self.Phase('build', fStart)
		if not self.szExe:
			Log('The build failed: %s' % os.path.join(szLogs, 'build.txt'))
			return 1
		iBuilt = Size(szWork)
		Log('Built in %.0f s; the snapshot and its build hold %.1f GB' % (self.dTimes['build'], iBuilt / 1e9))

		if a.seed:
			iSeed = a.seed
		elif os.path.exists(self.szNext):
			with open(self.szNext) as f:
				iSeed = int(f.read())
		else:
			iSeed = FIRST_SEED
		iGenSeed = a.gen_seed or (int(open(self.szNextGen).read()) if os.path.exists(self.szNextGen) else 1)
		fStart = time.time()
		szDiffLog = os.path.join(szLogs, 'difftest.txt')
		setBefore = set(os.listdir(self.szRuns))
		Run([sys.executable, os.path.join(HERE, 'difftest.py'), '-exe', self.szExe, '-root', self.szSrc, '-runs', self.szRuns, '-seeds', '%d-' % iSeed,
			 '-hours', str(a.hours), '-jobs', str(a.jobs), '-steps', str(a.steps), '-min-free', '0', '-commit', self.szCommit]
			+ (['-gen-hours', str(a.gen_hours), '-gen-seeds', '%d-' % iGenSeed] if a.gen_hours > 0 else []), szDiffLog)
		self.Phase('programs', fStart)
		aszNew = sorted(setBefore ^ set(os.listdir(self.szRuns)))
		if len(aszNew) != 1 or not os.path.exists(os.path.join(self.szRuns, aszNew[0], 'run.json')):
			Log('difftest.py didn\'t finish: %s' % szDiffLog)
			return 1
		self.szRun = os.path.join(self.szRuns, aszNew[0])
		self.szFailures = os.path.join(self.szRun, 'failures')
		self.szRuntime = os.path.join(self.szRun, 'runtime', 'csmith')
		with open(os.path.join(self.szRun, 'run.json')) as f:
			dRun = json.load(f)
		if dRun.get('last_seed') is not None:
			with open(self.szNext, 'w') as f:
				f.write('%d\n' % (dRun['last_seed'] + 1))
		if dRun.get('last_gen_seed') is not None:
			with open(self.szNextGen, 'w') as f:
				f.write('%d\n' % (dRun['last_gen_seed'] + 1))
		shutil.copy(szDiffLog, os.path.join(self.szRun, 'difftest.txt'))
		Log('Programs done: %s' % self.szRun)

		if a.emi_hours > 0:
			fStart = time.time()
			Run([sys.executable, os.path.join(HERE, 'emi.py'), self.szRun, '-exe', self.szExe, '-root', self.szSrc, '-hours', str(a.emi_hours),
				 '-jobs', str(a.jobs), '-steps', str(a.steps), '-commit', self.szCommit], os.path.join(self.szRun, 'emi-log.txt'))
			self.Phase('emi', fStart)
			Log('EMI done: %s' % os.path.join(self.szRun, 'emi.txt'))

		aszFailures = findings.Failures([self.szFailures])
		fStart = time.time()
		szTriageLog = os.path.join(self.szRun, 'triage.txt')
		self.Triage(aszFailures, szTriageLog)
		self.Phase('triage', fStart)
		Log('Triaged %d failures' % len(aszFailures))

		self.iTraced = self.iTraceable = 0
		if a.trace_hours > 0:
			fStart = time.time()
			self.iTraced, self.iTraceable = self.Traces(aszFailures, szWork, os.path.join(self.szRun, 'trace.txt'))
			self.Phase('trace', fStart)
			Log('Traced %d of %d failures of set g that differ' % (self.iTraced, self.iTraceable))

		fStart = time.time()
		aGroups = self.NewGroups()
		aReduced = []
		szReduceLog = os.path.join(self.szRun, 'reduce.txt')
		for sig, dGroup in aGroups:
			fLeft = a.reduce_hours - (time.time() - fStart) / 3600
			if fLeft < 0.05:
				break
			szFailure = os.path.join(self.szFailures, dGroup['failures'][0].split('/')[-1])
			if szFailure in aReduced:
				continue		#Reduced already for another group: a program can fail two ways.
			Run([sys.executable, os.path.join(HERE, 'reduce.py'), szFailure, '-exe', self.szExe, '-root', self.szSrc, '-runtime', self.szRuntime, '-target', dGroup['targets'][0],
				 '-jobs', str(a.jobs), '-hours', '%.2f' % min(1.0, fLeft), '-steps', str(a.steps)], szReduceLog)
			self.Triage([szFailure], szTriageLog)
			aReduced.append(szFailure)
		self.Phase('reduce', fStart)
		Log('Reduced %d of %d new groups' % (len(aReduced), len(aGroups)))

		iRun = Size(self.szRun)
		if not a.keep:
			shutil.rmtree(szWork)
		self.Report(dRun, dCommits, aGroups, aReduced, iBuilt, iRun, fNight, szWork)
		return 0

	def Report(self, dRun, dCommits, aGroups, aReduced, iBuilt, iRun, fNight, szWork):
		a = self.a
		L = self.aszReport
		L.append('Night %s, commit %s' % (os.path.basename(self.szRun), self.szCommit))
		for szRepo in ('CommonLibraries', 'HCP65'):
			if dCommits.get(szRepo + '_uncommitted'):
				L.append('  %s had uncommitted changes: they weren\'t tested (the snapshot is HEAD).' % szRepo)
		L.append('Started %s, finished %s; %s' % (datetime.datetime.fromtimestamp(fNight).strftime('%Y-%m-%d %H:%M'), datetime.datetime.now().strftime('%H:%M'),
				 ', '.join('%s %.0f min' % (k, v / 60) for k, v in self.dTimes.items())))
		L.append('')
		with open(os.path.join(self.szRun, 'report.txt')) as f:
			L += ['  ' + l for l in f.read().splitlines()]
		L.append('')
		if os.path.exists(os.path.join(self.szRun, 'emi.txt')):
			with open(os.path.join(self.szRun, 'emi.txt')) as f:
				L += ['  ' + l for l in f.read().splitlines()]
			L.append('')
		aRows, dMarked = findings.Rows([self.szFailures])
		L.append('Kept failures by pile, per failing target: ' + (', '.join('%s %d' % (p, sum(1 for r in aRows if r['d'].get('pile') == p)) for p in ('a', 'b', 'c', 'd')) if aRows else 'none'))
		for r in aRows:
			if r['d'].get('look'):
				L.append('  Look at %s (pile a, but perhaps the compiler\'s): %s' % (r['failure'].split('/')[-1], r['d']['look']))
		iGone = sum(1 for r in aRows if r['d'].get('pile') is None)
		if iGone:
			L.append('  %d no longer fail with the build they were triaged with.' % iGone)
		dFixes = findings.Fixes()
		dAgain = {}
		for r in aRows:
			if r['again']:
				dAgain.setdefault((r['counted'], r['again']), []).append(r)
		iAgain = len(set(r['failure'] for (iFinding, szAgain), aR in dAgain.items() if szAgain == 'again' for r in aR))
		L.append('Fixed findings failing again, with a build that has the fix: %d program%s' % (iAgain, '' if iAgain == 1 else 's'))
		for (iFinding, szAgain), aR in sorted(dAgain.items()):
			aszFailures = sorted(set(r['failure'].split('/')[-1] for r in aR))
			L.append('  finding %d, %s: %s' % (iFinding, findings.AgainText(aR[0], dFixes), ', '.join(aszFailures[:5]) + (', ...' if len(aszFailures) > 5 else '')))
			for szWhat in sorted(set('%s %s: %s' % (r['target'], r['d'].get('kind'), findings.What(r['d'])) for r in aR))[:5]:
				L.append('      ' + szWhat[:110])
		if self.iTraceable:
			L.append('Set g\'s failures that differ traced (trace.txt): %d of %d%s' % (self.iTraced, self.iTraceable, '' if self.iTraced == self.iTraceable else ', the rest past -trace-hours'))
		L.append('New groups of the compiler\'s failures (pile d, no open finding or pattern, not known): %d' % len(aGroups))
		for sig, dGroup in aGroups:
			szFailure = dGroup['failures'][0]
			szPath = os.path.join(self.szFailures, szFailure.split('/')[-1])
			dReduce = findings.Load(szPath, 'reduce.json') or {}
			szReduced = ''
			if szPath in aReduced:
				szReduced = '; reduce.py: %s' % dReduce.get('result', 'no reduce.json')
				if dReduce.get('lines_after') is not None:
					szReduced += ', %s to %s lines' % (dReduce.get('lines_before'), dReduce.get('lines_after'))
			else:
				szReduced = '; not reduced (out of time)'
			L.append('  %s, %s, %s: %s' % (findings.WHAT[findings.WORST.get(sig[0], 3)], ' and '.join(dGroup['targets']), sig[0], (sig[2] or '')[:100]))
			if dGroup['fixed']:
				L.append('      the signature of finding %d, fixed in %s: failing again, or a new fault' % (dGroup['fixed'], findings.FixText(dFixes[dGroup['fixed']])))
			L.append('      %d program%s, %s%s' % (len(dGroup['failures']), '' if len(dGroup['failures']) == 1 else 's', szFailure, szReduced))
		dPatterns = {}
		for r in aRows:
			if r['pattern'] and not r['finding'] and r['d'].get('pile') == 'd':
				dPatterns.setdefault(r['pattern'], []).append(r)
		L.append('The compiler\'s failures counted against a finding by a pattern of patterns.txt: %d' % len(set(r['failure'] for aR in dPatterns.values() for r in aR)))
		for (iFinding, szPattern), aR in sorted(dPatterns.items()):
			aszFailures = sorted(set(r['failure'] for r in aR))
			L.append('  finding %d, %s: %d program%s, %s%s' % (iFinding, szPattern, len(aszFailures), '' if len(aszFailures) == 1 else 's', ', '.join(f.split('/')[-1] for f in aszFailures[:5]), ', ...' if len(aszFailures) > 5 else ''))
			for szError in sorted(set(r['d']['first_error'] for r in aR))[:5]:
				L.append('      ' + szError[:110])
		L.append('Next: findings.py list %s, then draft the new ones.' % self.szFailures)
		L.append('')
		L.append('Disk: the snapshot and its build held %.1f GB (%s); the run folder keeps %.1f MB; %.0f GB free now.' %
				 (iBuilt / 1e9, 'kept, -keep: %s' % szWork if a.keep else 'deleted', iRun / 1e6, shutil.disk_usage(self.szNight).free / (1 << 30)))
		szText = '\n'.join(L) + '\n'
		with open(os.path.join(self.szRun, 'night.txt'), 'w') as f:
			f.write(szText)
		print(szText, flush=True)


def main():
	os.environ['LC_ALL'] = 'C'		#gcc's messages in plain quotes, as triage.py wants.
	p = argparse.ArgumentParser(description='A night\'s differential run (README.md).')
	p.add_argument('-hours', type=float, default=4, help='hours to start Csmith\'s programs in')
	p.add_argument('-gen-hours', dest='gen_hours', type=float, default=4, help='hours to start cppgen.py\'s programs in, after them; 0 for none')
	p.add_argument('-emi-hours', dest='emi_hours', type=float, default=2, help='hours of EMI variants after the programs (emi.py); 0 for none')
	p.add_argument('-trace-hours', dest='trace_hours', type=float, default=1, help='hours to trace set g\'s failures that differ in (trace.py); 0 for none')
	p.add_argument('-reduce-hours', dest='reduce_hours', type=float, default=2, help='hours to reduce the new groups in, at most one each')
	p.add_argument('-jobs', type=int, default=12)
	p.add_argument('-steps', type=int, default=20, help='millions of steps a program may run on a target')
	p.add_argument('-min-free', dest='min_free', type=int, default=50, help='GB that must be free to start')
	p.add_argument('-seed', type=int, help='the first seed; else the one after the last night\'s')
	p.add_argument('-gen-seed', dest='gen_seed', type=int, help='cppgen.py\'s first seed; else the one after the last night\'s')
	p.add_argument('-work', default='~/CodaphelaDiff/night', help='where the snapshot and its build go')
	p.add_argument('-runs', default='~/CodaphelaDiff/runs', help='where the run\'s folder is made')
	p.add_argument('-keep', action='store_true', help='keep the snapshot and its build')
	sys.exit(CNight(p.parse_args()).Go())


if __name__ == '__main__':
	main()
