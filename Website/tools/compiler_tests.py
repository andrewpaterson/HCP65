"""The compiler's tests, by name, and where each is written (CommonLibraries' CompilerDocsPlan.txt, steps 1 and 2).

Two kinds of test:
  - a case: a small program with the value its main returns, or REFUSED.  The clause cases are "### Name | expect |
    reference" in HCP65/Tests/TestCppCompiler65Lib/Conformance/Clauses/*.txt (the reference starts with the N4140
    section, "7.1.5 [dcl.constexpr] p9: ..."); the hand written ones are { "Name", value, source } in a group of
    TestCPPConformanceCases.h (gasConformanceWorks, gasConformanceStage1 ...).  Differential testing's cases,
    the fixed findings of CppCompilerLib's DifferentialFindings.txt, are "### Name | expect | DifferentialFindings.txt
    N: ..." in Clauses/Differential.txt, in the group Differential, with no section.
  - a test function: one a test file's entry point calls, void TestName(void), as TestCPP65IRMangledNames.  A
    program's entry points are TestCppCompilerLib's and TestCppCompiler65Lib's gasTestFiles and the functions
    TestLibc65's main calls; what an entry point calls with no arguments (TEST_PART(...) too) is a test function, and one that calls more of them is
    followed down.  An entry point that calls none (its tests are a table, as TestCPP65ForwardingReferences') is a
    test function itself, as is one that checks things (an Assert) as well as calling more.  TestCPPConformance's
    tests are its cases, so its entry point isn't one.

Names are what pages use: a case by its name, a test function by its function's name.  Two cases may share a name
(their files differ); everything that reads a name gets every test of that name.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import site_sources  # noqa: E402

COMPILER_TESTS = os.path.join(site_sources.ROOT, 'CommonLibraries', 'Tests', 'TestCppCompilerLib')
COMPILER_65_TESTS = os.path.join(site_sources.ROOT, 'HCP65', 'Tests', 'TestCppCompiler65Lib')
CLAUSES = os.path.join(COMPILER_65_TESTS, 'Conformance', 'Clauses')
DIFFERENTIAL = os.path.join(CLAUSES, 'Differential.txt')
CASES = os.path.join(COMPILER_65_TESTS, 'TestCppCompiler65Lib', 'TestCPPConformanceCases.h')

# The test programs whose test functions count: (name, folder, entry file, how the entry file names its entry points).
PROGRAMS = [
    ('TestCppCompilerLib', os.path.join(COMPILER_TESTS, 'TestCppCompilerLib'), 'TestCppCompilerLib.cpp', 'table'),
    ('TestCppCompiler65Lib', os.path.join(COMPILER_65_TESTS, 'TestCppCompiler65Lib'), 'TestCppCompiler65Lib.cpp', 'table'),
    ('TestLibc65', os.path.join(site_sources.ROOT, 'HCP65', 'Tests', 'TestLibc65', 'TestLibc65'), 'TestLibc65.cpp', 'main'),
]

# Entry points whose tests aren't test functions: the conformance test's are its cases.
CASE_ENTRY_POINTS = {'TestCPPConformance'}

CLAUSE_CASE = re.compile(r'^### (\S+) \| ([^|]+?) \| (.*)$')
SECTION = re.compile(r'^(\d+(?:\.\d+)*)\b')
GROUP = re.compile(r'^static const SConformanceCase gasConformance(\w+)\[\]')
HAND_CASE = re.compile(r'^\t\t"(\w+)", (-?\d+(?: \+ \d+)*|CONFORMANCE_REFUSED),')
TABLE_ENTRY = re.compile(r'\{ (Test\w+), "\w+"(?:, (?:true|false))? \}')
FUNCTION = re.compile(r'^(?:static )?void (Test\w+)\((?:void)?\)\s*\n\{\n(.*?)^\}', re.S | re.M)
CALL = re.compile(r'^\s*(?:TEST_PART\()?(Test\w+)\(\)\)?;', re.M)
MAIN = re.compile(r'^int (?:__cdecl )?main\(.*?\)\s*\n\{\n(.*?)^\}', re.S | re.M)
COMPILED = re.compile(r'<ClCompile Include="([^"]+)"')
ASSERT = re.compile(r'\bAssert\w*\s*\(')


class TestsError(Exception):
    pass


class Test:
    """A case or a test function: its name, kind ('case' or 'function'), the file and line it is written at, and
    where it belongs: a clause case's section ("7.1.5") and clause file ("Clause07a"), a hand written case's group
    ("Stage3"), a test function's program and entry point."""

    def __init__(self, name, kind, path, line, section=None, origin=None, refused=False):
        self.name = name
        self.kind = kind
        self.path = path
        self.line = line
        self.section = section
        self.origin = origin
        self.refused = refused

    def __repr__(self):
        return 'Test(%s, %s, %s:%d)' % (self.name, self.kind, os.path.basename(self.path), self.line)


def read(path):
    with open(path, encoding='utf-8-sig', errors='replace') as file:
        return file.read()


def clause_cases(folder=CLAUSES):
    """The clause cases, file by file in name order."""
    found = []
    for name in sorted(os.listdir(folder)):
        if not (name.startswith('Clause') and name.endswith('.txt')):
            continue
        path = os.path.join(folder, name)
        for number, line in enumerate(read(path).split('\n'), 1):
            match = CLAUSE_CASE.match(line)
            if not match:
                continue
            section = SECTION.match(match.group(3))
            if not section:
                raise TestsError('%s:%d: the case %s\'s reference doesn\'t start with its section' % (path, number, match.group(1)))
            found.append(Test(match.group(1), 'case', path, number, section.group(1), name[:-len('.txt')],
                              match.group(2).strip() == 'REFUSED'))
    return found


def differential_cases(path=DIFFERENTIAL):
    """Differential testing's cases, the fixed findings of CppCompilerLib's DifferentialFindings.txt, in their group
    ("Differential"); their reference is the finding's number, not a section."""
    found = []
    for number, line in enumerate(read(path).split('\n'), 1):
        match = CLAUSE_CASE.match(line)
        if match:
            found.append(Test(match.group(1), 'case', path, number, None, 'Differential', match.group(2).strip() == 'REFUSED'))
    return found


def hand_cases(path=CASES):
    """The hand written cases, in their groups."""
    found = []
    group = None
    for number, line in enumerate(read(path).split('\n'), 1):
        match = GROUP.match(line)
        if match:
            group = match.group(1)
            continue
        match = HAND_CASE.match(line)
        if match:
            if group is None:
                raise TestsError('%s:%d: the case %s is in no group' % (path, number, match.group(1)))
            found.append(Test(match.group(1), 'case', path, number, None, group, match.group(2) == 'CONFORMANCE_REFUSED'))
    return found


def entry_points(text, how):
    """A program's entry points, from its entry file: a compiler suite's table, or what TestLibc65's main calls."""
    if how == 'table':
        return TABLE_ENTRY.findall(text)
    match = MAIN.search(text)
    if not match:
        raise TestsError('the entry file has no main')
    return CALL.findall(match.group(1))


def test_functions(program, folder, entry, how):
    """A program's test functions, in the order its entry points call them."""
    project = [name for name in os.listdir(folder) if name.endswith('.vcxproj')]
    if len(project) != 1:
        raise TestsError('%s: expected one .vcxproj' % folder)
    bodies = {}
    for source in COMPILED.findall(read(os.path.join(folder, project[0]))):
        path = os.path.normpath(os.path.join(folder, source.replace('\\', '/')))
        if not os.path.isfile(path):
            continue
        text = read(path)
        for match in FUNCTION.finditer(text):
            bodies.setdefault(match.group(1), (path, text.count('\n', 0, match.start()) + 1, match.group(2)))
    found = []

    def follow(name, entry_point, seen):
        for called in CALL.findall(bodies[name][2]):
            if called in seen or called not in bodies:
                continue
            seen.add(called)
            path, line, body = bodies[called]
            calls_tests = any(inner in bodies for inner in CALL.findall(body))
            if not calls_tests or ASSERT.search(body):
                found.append(Test(called, 'function', path, line, None, '%s:%s' % (program, entry_point)))
            if calls_tests:
                follow(called, entry_point, seen)

    for entry_point in entry_points(read(os.path.join(folder, entry)), how):
        if entry_point in CASE_ENTRY_POINTS:
            continue
        if entry_point not in bodies:
            raise TestsError('%s: the entry point %s isn\'t defined in the project\'s files' % (program, entry_point))
        before = len(found)
        follow(entry_point, entry_point, {entry_point})
        if len(found) == before:
            path, line, body = bodies[entry_point]
            found.append(Test(entry_point, 'function', path, line, None, '%s:%s' % (program, entry_point)))
    return found


def all_tests(programs=None):
    """Every case and test function the pages must give a home (the IDE's parts on the IDE's design pages)."""
    found = clause_cases() + differential_cases() + hand_cases()
    for program in programs if programs is not None else PROGRAMS:
        found += test_functions(*program)
    return found


def by_name(tests):
    """Name -> the tests of that name."""
    names = {}
    for test in tests:
        names.setdefault(test.name, []).append(test)
    return names


if __name__ == '__main__':
    tests = all_tests()
    kinds = {}
    for test in tests:
        key = test.kind if test.kind == 'function' else ('clause case' if test.section else 'hand written case')
        kinds[key] = kinds.get(key, 0) + 1
    print(', '.join('%d %ss' % (count, kind) for kind, count in sorted(kinds.items())))
    for name, same in sorted(by_name(tests).items()):
        if len(same) > 1:
            print('%s names %d tests: %s' % (name, len(same), ', '.join('%s:%d' % (test.path, test.line) for test in same)))
