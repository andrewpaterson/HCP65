"""How check_test_coverage.py and compiler_tests.py read the tests and the pages' comments naming them
(CommonLibraries' CompilerDocsPlan.txt, step 1).

Run by web.py's checks: .venv/bin/python tools/test_check_test_coverage.py
"""
import io
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_test_coverage  # noqa: E402
import compiler_tests  # noqa: E402


def write(folder, name, text):
    path = os.path.join(folder, name)
    with open(path, 'w', encoding='utf-8') as file:
        file.write(text)
    return path


class TestCompilerTests(unittest.TestCase):
    def test_clause_cases(self):
        with tempfile.TemporaryDirectory() as folder:
            write(folder, 'Clause07a.txt', '### DclA | 3 | 7.1.5 [dcl.constexpr] p9: a\nint main() { return 3; }\n\n'
                                           '### DclB | REFUSED | 7 [dcl.dcl] p4: b\nint x\n')
            write(folder, 'Notes.txt', '### NotACase | 1 | 1 [x]: c\n')
            cases = compiler_tests.clause_cases(folder)
        self.assertEqual([('DclA', '7.1.5', 'Clause07a', False, 1), ('DclB', '7', 'Clause07a', True, 4)],
                         [(case.name, case.section, case.origin, case.refused, case.line) for case in cases])

    def test_clause_case_without_section(self):
        with tempfile.TemporaryDirectory() as folder:
            write(folder, 'Clause03.txt', '### Bad | 1 | [basic] p1: no number\n')
            self.assertRaises(compiler_tests.TestsError, compiler_tests.clause_cases, folder)

    def test_differential_cases(self):
        with tempfile.TemporaryDirectory() as folder:
            path = write(folder, 'Differential.txt', '### Diff01A | 63 | DifferentialFindings.txt 1: one\nint main() {}\n'
                                                     '### Diff02B | REFUSED | DifferentialFindings.txt 2, [class.bit] 1: two\n')
            cases = compiler_tests.differential_cases(path)
        self.assertEqual([('Diff01A', None, 'Differential', False, 1), ('Diff02B', None, 'Differential', True, 3)],
                         [(case.name, case.section, case.origin, case.refused, case.line) for case in cases])

    def test_hand_cases(self):
        with tempfile.TemporaryDirectory() as folder:
            path = write(folder, 'Cases.h', 'static const SConformanceCase gasConformanceStage1[] =\n{\n\t{\n'
                                            '\t\t"First", 3,\n\t\t"int main() { return 3; }\\n"\n\t},\n\t{\n'
                                            '\t\t"Sum", 1 + 2 + 4,\t//a comment\n\t},\n\t{\n'
                                            '\t\t"No", CONFORMANCE_REFUSED,\n\t},\n};\n')
            cases = compiler_tests.hand_cases(path)
        self.assertEqual([('First', 'Stage1', False), ('Sum', 'Stage1', False), ('No', 'Stage1', True)],
                         [(case.name, case.origin, case.refused) for case in cases])

    def test_functions(self):
        with tempfile.TemporaryDirectory() as folder:
            write(folder, 'TestProgram.vcxproj', '<ClCompile Include="TestMain.cpp" />\n<ClCompile Include="TestA.cpp" />\n'
                                                 '<ClCompile Include="TestB.cpp" />\n')
            write(folder, 'TestMain.cpp', 'static const STestFile gasTestFiles[] =\n{\n\t{ TestA, "TestA", false },\n'
                                          '\t{ TestB, "TestB", true },\n\t{ TestCPPConformance, "TestCPPConformance", true },\n};\n')
            write(folder, 'TestA.cpp', 'void TestAOne(void)\n{\n\tCheck();\n}\n\n'
                                       'static void TestATwo()\n{\n}\n\n'
                                       'void TestAGroup(void)\n{\n\tTestATwo();\n}\n\n'
                                       'void TestAHelper(int i)\n{\n}\n\n'
                                       'void TestAThree(void)\n{\n}\n\n'
                                       'void TestAAgain(void)\n{\n\tAssertTrue(Check());\n\tTestAThree();\n}\n\n'
                                       'void TestA(void)\n{\n\tBeginTests();\n\tTestAOne();\n\tTEST_PART(TestAGroup());\n'
                                       '\tTestAHelper(3);\n\tTEST_PART(TestAAgain());\n\tTestStatistics();\n}\n')
            write(folder, 'TestB.cpp', 'void TestB(void)\n{\n\tBeginTests();\n\tRunTable(gasTable);\n}\n')
            found = compiler_tests.test_functions('TestProgram', folder, 'TestMain.cpp', 'table')
        self.assertEqual([('TestAOne', 'TestProgram:TestA'), ('TestATwo', 'TestProgram:TestA'),
                          ('TestAAgain', 'TestProgram:TestA'), ('TestAThree', 'TestProgram:TestA'),
                          ('TestB', 'TestProgram:TestB')],
                         [(test.name, test.origin) for test in found])
        self.assertEqual(1, found[0].line)

    def test_main_entry_points(self):
        text = 'int __cdecl main(int argc, char** argv)\n{\n\tTestOne();\n\tif (x)\n\t{\n\t\treturn 2;\n\t}\n\tTestTwo();\n}\n'
        self.assertEqual(['TestOne', 'TestTwo'], compiler_tests.entry_points(text, 'main'))


def tests_named(*names):
    return [compiler_tests.Test(name, 'case', '/c/Clause.txt', number) for number, name in enumerate(names, 1)]


class TestCoverage(unittest.TestCase):
    def test_markers(self):
        text = ('# Declarations\n\n<!-- tests DclA DclB* -->\n\n## Constexpr\n\nText.\n<!-- tests-planned\n  Constexpr*\n'
                '  TestCPP65IRMangledNames -->\n```text\n<!-- tests InFence -->\n# Not a heading\n```\n')
        found = check_test_coverage.markers('page.md', text)
        self.assertEqual([(3, 1, 'Declarations', False, ['DclA', 'DclB*']),
                          (8, 1, 'Constexpr', True, ['Constexpr*', 'TestCPP65IRMangledNames'])],
                         [(marker.line, marker.column, marker.section, marker.planned, marker.names) for marker in found])

    def test_homes(self):
        tests = tests_named('DclA', 'DclB1', 'DclB2', 'StmtA')
        found = check_test_coverage.markers('page.md', '# P\n<!-- tests DclA DclB* Nothing -->\n## Q\n<!-- tests-planned DclB2 -->\n')
        home_of, problems = check_test_coverage.homes(found, tests)
        self.assertEqual(['DclA', 'DclB1', 'DclB2'], sorted(home_of))
        self.assertEqual([('page.md:2:1', 'Nothing names no test of the compiler\'s'),
                          ('page.md:4:1', 'DclB2 already has a home at page.md:2:1')], problems)

    def test_report(self):
        tests = tests_named('DclA', 'DclB', 'StmtA')
        found = check_test_coverage.markers('/p/page.md', '# P\n<!-- tests DclA -->\n<!-- tests-planned DclB -->\n')
        out = io.StringIO()
        self.assertEqual(0, check_test_coverage.report(tests, found, out=out))
        self.assertIn('1 written up, 1 planned, 1 with no home, of 3', out.getvalue())
        out = io.StringIO()
        self.assertEqual(2, check_test_coverage.report(tests, found, strict=True, left=True, out=out))
        self.assertIn('/p/page.md:3:1: error: tests planned, not written up: DclB', out.getvalue())
        self.assertIn('/c/Clause.txt:3:1: error: StmtA has no home on a page', out.getvalue())
        self.assertIn('StmtA', out.getvalue().split('With no home:')[1])

    def test_shared_name_counts_each_test(self):
        tests = tests_named('Same', 'Same')
        found = check_test_coverage.markers('/p/page.md', '<!-- tests Same -->\n')
        out = io.StringIO()
        check_test_coverage.report(tests, found, out=out)
        self.assertIn('2 written up, 0 planned, 0 with no home, of 2', out.getvalue())


if __name__ == '__main__':
    unittest.main()
