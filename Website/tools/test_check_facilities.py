"""How check_facilities.py finds the classes marked as facilities and the facilities page's rows (CommonLibraries'
ExistingFacilitiesPlan.txt, step 2).

Run by web.py's checks: .venv/bin/python tools/test_check_facilities.py
"""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_facilities  # noqa: E402


PAGE = ('# Existing Facilities\n'
        'Collections are on [`CArrayTemplate`]\'s page.\n'
        '## Memory kept from use to use\n'
        '| Need | Use |\n'
        '| Scratch | [`CScratchPad`] ([`CScratchPad::Add`]) |\n'
        '## Text\n'
        '| Join | [`CChars`], and `CTextParser` |\n')


class TestCheckFacilities(unittest.TestCase):
    def test_marked_classes(self):
        text = ('//A pad.\n'
                '//Facility: Memory kept from use to use\n'
                '//More about it.\n'
                'class CScratchPad\n{\n};\n'
                '\n'
                '//Facility: Text\n'
                'template<class M>\n'
                'class CCharsBase\n{\n};\n'
                '\n'
                '//Facility: Text\n'
                '\n'
                'class CApart\n{\n};\n'
                '//Facility: Text\n'
                'class CDeclared;\n'
                '//No mark here.\n'
                'class CPlain : public CScratchPad\n{\n};\n'
                '//Facility:\n'
                'class CNoSection\n{\n};\n'
                '//Facility: Text\n'
                'class COneLine : public CCharsBase<int> {};\n')
        self.assertEqual(check_facilities.marked_classes(text),
                         [('CScratchPad', 4, 'Memory kept from use to use'), ('CCharsBase', 10, 'Text'),
                          ('CNoSection', 26, ''), ('COneLine', 30, 'Text')])

    def test_page_sections(self):
        headings, named = check_facilities.page_sections(PAGE)
        self.assertEqual(headings, ['Memory kept from use to use', 'Text'])
        self.assertEqual(named, {'CArrayTemplate': [''], 'CScratchPad': ['Memory kept from use to use'],
                                 'CChars': ['Text']})

    def test_problems(self):
        headings, named = check_facilities.page_sections(PAGE)
        classes = [('CScratchPad', 'ScratchPad.h', 4, 'memory kept from use to use'),
                   ('CChars', 'Chars.h', 230, 'Text'),
                   ('CTextParser', 'TextParser.h', 9, 'Text'),
                   ('CFreeList', 'FreeList.h', 7, 'Memory'),
                   ('CArrayTemplate', 'ArrayTemplate.h', 20, 'Text')]
        self.assertEqual(check_facilities.problems(classes, headings, named, 'facilities.md'),
                         ['TextParser.h:9:1: error: the facility CTextParser has no row on the facilities page '
                          '(facilities.md), in its section Text',
                          'FreeList.h:7:1: error: CFreeList is marked as a facility of "Memory", which is no section '
                          'of the facilities page (facilities.md): its sections are Memory kept from use to use, Text',
                          'ArrayTemplate.h:20:1: error: the facility CArrayTemplate is marked for the section Text of '
                          'the facilities page (facilities.md), but its row is in '])

    def test_facility_classes(self):
        with tempfile.TemporaryDirectory() as folder:
            marked = os.path.join(folder, 'ScratchPad.h')
            with open(marked, 'w', encoding='utf-8') as file:
                file.write('//Facility: Text\nclass CScratchPad\n{\n};\n')
            plain = os.path.join(folder, 'Plain.h')
            with open(plain, 'w', encoding='utf-8') as file:
                file.write('class CPlain\n{\n};\n')
            self.assertEqual(check_facilities.facility_classes([marked, plain]), [('CScratchPad', marked, 2, 'Text')])


if __name__ == '__main__':
    unittest.main()
