# Sweep.py: the whole test sweep, as one: CommonLibraries' suites and HCP65's, HCP65-IDE's, LogiCim's,
# HCP65-Sculpt's and SFT65's solutions and suites, in the same configurations as CommonLibraries' Tests/Sweep.py, whose code it
# runs; that one sweeps only CommonLibraries' suites, for a CommonLibraries checked out alone (CommonLibraries'
# AssemblerLibPlan.txt Q21).  The same arguments:
#
#   python Sweep.py [-only <text>,...] [-configs Release|x64,...] [-skip <suite>,...] [-new] [-builds N] [-cores N]
#
# Its results are Output/SweepResults.txt here, and Output/Sweep.pause here pauses it.  Don't run it while
# CommonLibraries' sweep runs: they build the same libraries in the same intermediate folders.
import importlib.util, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
COMMON_SWEEP = os.path.join(ROOT, "CommonLibraries", "Tests", "Sweep.py")

sSpec = importlib.util.spec_from_file_location("CommonSweep", COMMON_SWEEP)
Sweep = importlib.util.module_from_spec(sSpec)
sSpec.loader.exec_module(Sweep)

#By exe: the suites run side by side in parts, by RunParallel.py, as many processes as their weight.
PARALLEL = ["TestCppCompiler65Lib", "TestHCP65Lib"]
WEIGHTS = {"TestCppCompiler65Lib": 8, "TestBaseLib65": 4, "TestStandardLib65": 4, "TestSupportLib65": 4, "TestWindowLib65": 4, "TestHCP65Lib": 8}	#By exe; 1 for the others.
#Seconds the longest solutions' suites take (Release|x64), for the order until a sweep has kept its own.
DEFAULT_SECONDS = {"HCP65Emulator.sln": 600, "TestSupportLib65.sln": 1165, "TestBaseLib65.sln": 372, "TestStandardLib65.sln": 429,
				   "TestCppCompiler65Lib.sln": 210}
#The *65 suites copy their non-65 suite's directory (TestProject65CopyDirectory), so they don't run beside it.
COPIES = {"TestBaseLib65": "TestBaseLib", "TestStandardLib65": "TestStandardLib", "TestSupportLib65": "TestSupportLib",
		  "TestWindowLib65": "TestWindowLib"}	#By exe.
#The *65 suites' two processors run at the same time (each in its own Output/<target>), each with its own log.
TOGETHER = ["TestBaseLib65", "TestStandardLib65", "TestSupportLib65", "TestWindowLib65"]	#By exe.


def Items():
	#(solution, suites, configurations), as CommonLibraries' Sweep.py's Items: its items, then these.
	Suite = Sweep.Suite
	aItems = Sweep.Items()
	#The *65 suites: Release|x64 only (2026-11-08), on both processors (2026-11-19).
	for szTest in ["TestBaseLib65", "TestStandardLib65", "TestSupportLib65", "TestWindowLib65"]:
		sSuite = Suite("HCP65", szTest)
		aItems.append((os.path.join(ROOT, "HCP65", "Tests", szTest, szTest + ".sln"),
					   [sSuite, (szTest + " 816", sSuite[1], szTest, ["816"])], ["Release|x64"]))
	#TestCppCompiler65Lib: Release|x64 only (the user, 2026-12-10).
	aItems.append((os.path.join(ROOT, "HCP65", "Tests", "TestCppCompiler65Lib", "TestCppCompiler65Lib.sln"), [Suite("HCP65", "TestCppCompiler65Lib")], ["Release|x64"]))
	for szRepo, szTest in [("LogiCim", "TestLogicimLib"), ("LogiCim", "TestKicadImporterLib"), ("HCP65", "TestAssembler65Lib"), ("HCP65", "TestLibc65"),
						   ("HCP65-Sculpt", "TestSculptLib")]:
		aItems.append((os.path.join(ROOT, szRepo, "Tests", szTest, szTest + ".sln"), [Suite(szRepo, szTest)], None))
	aItems.append((os.path.join(ROOT, "HCP65-IDE", "HCP65IDE", "HCP65IDE.sln"),
				   [Suite("HCP65-IDE", szTest) for szTest in ["TestBuildLib", "TestGitLib", "TestClaudeLib", "TestVisualStudioLib",
																 "TestTemplateLib", "TestIndexLib", "TestInspectionLib"]], None))
	#TestHCP65Lib runs in Release|x64 only (2026-11-19); the other configurations only build the emulator.
	aItems.append((os.path.join(ROOT, "HCP65", "HCP65-Emulator", "HCP65Emulator.sln"),
				   [("TestHCP65Lib", os.path.join(ROOT, "HCP65", "HCP65-Emulator", "TestHCP65Lib", "TestHCP65Lib"), "TestHCP65Lib", [], ["Release|x64"])], None))
	aItems.append((os.path.join(ROOT, "SFT65", "SFT-Emulator", "SFTEmulator.sln"),
				   [("TestSFTLib", os.path.join(ROOT, "SFT65", "SFT-Emulator", "TestSFTLib", "TestSFTLib"), "TestSFTLib", [])], None))
	for szSolution in [r"LogiCim\LogiCim\LogiCim.sln", r"HCP65\HCP65-Tester\HCP65Tester.sln", r"WindowInputTester\WindowInputTester.sln",
					   r"HCP65-Sculpt\HCP65Sculpt\HCP65Sculpt.sln"]:
		aItems.append((os.path.join(ROOT, szSolution), [], None))
	return aItems


if __name__ == "__main__":
	Sweep.Configure(os.path.join(HERE, "Output"), WEIGHTS, DEFAULT_SECONDS, COPIES, PARALLEL, TOGETHER)
	sys.exit(Sweep.main(Items()))
