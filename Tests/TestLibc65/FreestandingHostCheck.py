# Says what TestLibc65's freestanding programs (TestLibc65/Input/Freestanding, TestLibc65Freestanding.cpp) should
# return, by compiling each with the host's g++ as C++14 against the host's own headers and running it: the programs
# are written to return the same value wherever the header is right, so a value that differs from the test's table is
# the program's fault or the table's, not Libc65's.
#
#   python3 FreestandingHostCheck.py [name...]
#
# A program that ends in quick_exit or _Exit has its exit status as its value (so those keep theirs under 256).
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
INPUT = os.path.join(HERE, "TestLibc65", "Input", "Freestanding")
TABLE = os.path.join(HERE, "TestLibc65", "TestLibc65Freestanding.cpp")

expected = {}
if os.path.exists(TABLE):
    for m in re.finditer(r'\{\s*"([A-Za-z0-9_]+)\.cpp",\s*(-?\d+)', open(TABLE).read()):
        expected[m.group(1)] = int(m.group(2))

names = sys.argv[1:] or sorted(f[:-4] for f in os.listdir(INPUT) if f.endswith(".cpp"))
wrong = 0
with tempfile.TemporaryDirectory() as tmp:
    for name in names:
        source = os.path.join(INPUT, name + ".cpp")
        harness = os.path.join(tmp, name + "_host.cpp")
        with open(harness, "w") as f:
            f.write('#include <stdio.h>\n#define main FreestandingMain\n#include "%s"\n#undef main\n' % source)
            f.write('int main() { int r = FreestandingMain(); printf("%d\\n", r); fflush(stdout); return 0; }\n')
        exe = os.path.join(tmp, name)
        r = subprocess.run(["g++", "-std=c++14", "-w", "-msse2", "-mfpmath=sse", "-o", exe, harness], capture_output=True, text=True)
        if r.returncode != 0:
            print("%-44s does not compile: %s" % (name, (r.stderr.strip().splitlines() or [""])[0]))
            wrong += 1
            continue
        r = subprocess.run([exe], capture_output=True, text=True, stdin=subprocess.DEVNULL)
        value = int(r.stdout.strip()) if r.stdout.strip() else r.returncode
        want = expected.get(name)
        if want is None:
            print("%-44s %d (not in the test's table)" % (name, value))
        elif want != value:
            print("%-44s %d, and the test's table has %d" % (name, value, want))
            wrong += 1
        else:
            print("%-44s %d" % (name, value))
print("%d wrong" % wrong)
sys.exit(1 if wrong else 0)
