#!/usr/bin/env python3
"""How inspection_table.py puts the checks' rows into the analysis page.

Run by web.py's checks: .venv/bin/python tools/test_inspection_table.py
"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import inspection_table  # noqa: E402
from inspection_table import BEGIN, END, HEADING  # noqa: E402

ROWS = '| A (review) | An `a \\| b`. | Do. |\n'


class TestInspectionTable(unittest.TestCase):
    def test_with_table(self):
        page = '# Page\n\n%s\n\nold\n\n%s\n\nMore.\n' % (BEGIN, END)
        written = inspection_table.with_table(page, ROWS)
        self.assertEqual(written, '# Page\n\n%s\n\n%s%s\n%s\n\nMore.\n' % (BEGIN, HEADING, ROWS, END))
        self.assertEqual(inspection_table.with_table(written, ROWS), written)

    def test_no_markers(self):
        with self.assertRaises(inspection_table.InspectionTableError) as caught:
            inspection_table.with_table('# Page\n', ROWS)
        self.assertEqual(caught.exception.line, 1)
        with self.assertRaises(inspection_table.InspectionTableError) as caught:
            inspection_table.with_table('# Page\n\n%s\n' % BEGIN, ROWS)
        self.assertEqual(caught.exception.line, 3)

    def test_first_difference(self):
        self.assertEqual(inspection_table.first_difference('a\nb\nc', 'a\nx\nc'), 2)
        self.assertEqual(inspection_table.first_difference('a', 'a\nb'), 2)


if __name__ == '__main__':
    unittest.main()
