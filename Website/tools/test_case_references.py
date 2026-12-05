"""How case_references.py reads and links a page's references to the compiler's tests (CompilerDocsPlan.txt step 2).

Run by web.sh's checks: .venv/bin/python tools/test_case_references.py
"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import case_references  # noqa: E402
import code_references  # noqa: E402
import compiler_tests  # noqa: E402
import site_sources  # noqa: E402

CLAUSE = os.path.join(site_sources.ROOT, 'CommonLibraries', 'Tests', 'Clause07a.txt')


def names():
    return compiler_tests.by_name([
        compiler_tests.Test('DclStaticAssert', 'case', CLAUSE, 12),
        compiler_tests.Test('Twice', 'case', CLAUSE, 20),
        compiler_tests.Test('Twice', 'case', CLAUSE, 30)])


class TestCaseReferences(unittest.TestCase):
    def test_references(self):
        text = ('# Declarations\n\nAs `#!case DclStaticAssert` and `#!case Nothing` show.\n'
                '```text\n`#!case InFence`\n```\n<!-- `#!case InComment` -->\nThen `#!case Twice`.\n')
        self.assertEqual([(3, 4, 'DclStaticAssert'), (3, 33, 'Nothing'), (8, 6, 'Twice')], case_references.references(text))

    def test_target(self):
        test, error = case_references.target('DclStaticAssert', names())
        self.assertEqual((12, None), (test.line, error))
        self.assertIn('is no case or test function', case_references.target('Nothing', names())[1])
        self.assertIn('names 2 tests', case_references.target('Twice', names())[1])

    def test_put_links(self):
        links = code_references.Links({'CommonLibraries': 'https://github.com/x/Lib'}, {'CommonLibraries': 'master'})
        page = 'As `#!case DclStaticAssert`, not `#!case Nothing`.\n```text\n`#!case DclStaticAssert`\n```\n'
        self.assertEqual('As [`DclStaticAssert`](https://github.com/x/Lib/blob/master/Tests/Clause07a.txt#L12), not '
                         '`Nothing`.\n```text\n`#!case DclStaticAssert`\n```\n',
                         case_references.put_links(page, names(), links))


if __name__ == '__main__':
    unittest.main()
