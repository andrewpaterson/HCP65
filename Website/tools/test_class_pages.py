"""How class_pages.py reads hcp65index -classpages' facts (printed by the symbol table's run, symbol_table.py), splits a description into its classes' sections and checks
it (DocsPlan.txt J2, J4).

Run by web.py's checks: .venv/bin/python tools/test_class_pages.py
"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import class_pages  # noqa: E402

FACTS = '\n'.join([
    'helper\tSTile\tCTileGrid\tLib/Maps.h\t9',
    'comment\tSTile\tA tile\'s place in a grid.',
    'member\tSTile\tpublic\tfield\tLib/Maps.h\t11\tint x\t-',
    'page\tLib/Maps.md\tlib\tCTileGrid\tLib/Maps.h\t18',
    'design\tCTileGrid\tDocs/maps.md',
    'comment\tCTileGrid\tA grid of tiles.',
    'member\tCTileGrid\tprotected\tfield\tLib/Maps.h\t21\tSTile* mpsTiles\t-',
    'member\tCTileGrid\tpublic\tfunction\tLib/Maps.h\t25\tvoid Init(int iCount)\t-',
    'member\tCTileGrid\tpublic\tfunction\tLib/Maps.h\t26\tint Count(void) const\t2',
    'member\tCTileGrid\tpublic\tfunction\tLib/Maps.h\t27\tvoid Place(STile* psTile, int x, int y = 0)\t1',
    'member\tCTileGrid\tpublic\tfunction\tLib/Maps.h\t28\tvoid Place(STile* psTile, const char* szName, bool)\t1',
    'page\tLib/Maps.md\tlib\tCLong\tLib/Maps.h\t40',
    'comment\tCLong\tA comment',
    'comment\tCLong\tover two lines.',
    'member\tCLong\tpublic\tfunction\tLib/Maps.h\t42\tint Size(void)\t0',
    'member\tCLong\tpublic\tfunction\tLib/Maps.h\t43\tint Grow(void)\t4',
    'diagram\tCTileGrid-out.svg',
    '/root/Lib/Gone.md:1:1: error: its header declares no class the solutions index.',
    'hcp65index: 3 classes, 1 diagrams, 1 written.',
]) + '\n'

DESCRIPTION = '\n'.join([
    '## [`CTileGrid`]',
    '',
    'A grid of [`STile`]s?  No: a grid of tiles.',
    '',
    '### [`CTileGrid::Init`]',
    '',
    'Makes room.',
    '',
    '## [`STile`]',
    '',
    'A tile\'s place in a grid.  Its x and y.',
    '',
])


class TestParse(unittest.TestCase):
    def test_facts(self):
        facts, errors = class_pages.parse(FACTS)
        self.assertEqual(['STile', 'CTileGrid', 'CLong'], facts.order)
        self.assertEqual(['CTileGrid', 'CLong'], [found.key for found in facts.pages()])
        self.assertEqual(['STile'], [found.key for found in facts.helpers_of('CTileGrid')])
        tiles = facts.classes['CTileGrid']
        self.assertEqual(('lib', 'Lib/Maps.md', 'Lib/Maps.h', 18, 'Docs/maps.md'),
                         (tiles.library, tiles.description, tiles.header, tiles.line, tiles.design))
        self.assertEqual(['mpsTiles', 'Init', 'Count', 'Place', 'Place'], tiles.member_names())
        self.assertEqual([None, None, 2, 1, 1], tiles.callers)
        self.assertEqual('Lib/Maps.md', facts.classes['STile'].description)    # a helper is in its main class's
        self.assertEqual({'CTileGrid-out.svg'}, facts.diagrams)
        self.assertEqual([('/root/Lib/Gone.md', 1, 'its header declares no class the solutions index.')], errors)

    def test_member_names(self):
        found = class_pages.Class('C', 'h', 1)
        self.assertEqual('Place', found.member_name('bool Place(int x, int y)', 'function'))
        self.assertEqual('operator', found.member_name('bool operator==(C& c)', 'function'))
        self.assertEqual('macBlocks', found.member_name('CArrayTemplate<CBlock> macBlocks', 'field'))
        self.assertEqual('miBits', found.member_name('int miBits : 4', 'field'))
        self.assertEqual('maiCounts', found.member_name('int maiCounts[4]', 'field'))


class TestSections(unittest.TestCase):
    def test_split(self):
        found = class_pages.sections('Before.\n' + DESCRIPTION)
        self.assertEqual([None, 'CTileGrid', 'STile'], [key for key, start, lines in found])
        self.assertEqual([1, 2, 10], [start for key, start, lines in found])
        self.assertEqual('### [`CTileGrid::Init`]', found[1][2][4])

    def test_plain(self):
        self.assertEqual('A grid of STiles and int x.', class_pages.plain('A grid  of [`STile`](https://x/y)s\nand `int x`.'))

    def test_slug(self):
        self.assertEqual('cspritemapaddsprite', class_pages.slug('CSpriteMap::AddSprite'))
        self.assertEqual('members-of-cspritemap', class_pages.slug('Members of CSpriteMap'))


class TestCheck(unittest.TestCase):
    def setUp(self):
        self.facts, errors = class_pages.parse(FACTS)

    def test_first_sentence(self):
        #CTileGrid's section starts with something else; STile's starts with its comment.
        errors = class_pages.check(self.facts, 'Lib/Maps.md', DESCRIPTION)
        self.assertEqual([('Lib/Maps.md', 3, 'CTileGrid\'s section doesn\'t start with its header comment, "A grid of tiles."')], errors)

    def test_clean(self):
        text = DESCRIPTION.replace('A grid of [`STile`]s?  No: a grid of tiles.', 'A grid of tiles.  Of [`STile`]s.')
        self.assertEqual([], class_pages.check(self.facts, 'Lib/Maps.md', text))

    def test_names(self):
        text = 'Text first.\n\n## [`CMissing`]\n\nA.\n\n## [`STile`]\n\nA tile\'s place in a grid.\n\n### [`STile::y`]\n\n### [`CTileGrid::Init`]\n'
        self.assertEqual([
            ('Lib/Maps.md', 1, 'a description is its classes\' sections: this comes before its first ## [`Class`] heading'),
            ('Lib/Maps.md', 3, '## [`CMissing`] names no class Lib/Maps.h declares'),
            ('Lib/Maps.md', 11, '### [`STile::y`] names no member of STile'),
            ('Lib/Maps.md', 13, '### [`CTileGrid::Init`] names no member of STile')], class_pages.check(self.facts, 'Lib/Maps.md', text))

    def test_parameters(self):
        #Place's list: psTile and y in order is one overload's; y before x is out of order; pcName is no parameter.
        section = '## [`CTileGrid`]\n\nA grid of tiles.\n\n### [`CTileGrid::Place`]\n\nPuts a tile.\n\n%s\n\n## [`STile`]\n\nA tile\'s place in a grid.\n'
        self.assertEqual([], class_pages.check(self.facts, 'Lib/Maps.md', section % '- `psTile`: the tile.\n- `y`: its row.'))
        self.assertEqual([('Lib/Maps.md', 10, '`x` comes before `y` in CTileGrid::Place\'s parameters: list them in the '
                           'declaration\'s order')],
                         class_pages.check(self.facts, 'Lib/Maps.md', section % '- `y`: its row.\n- `x`: its column.'))
        self.assertEqual([('Lib/Maps.md', 9, '`pcName` is no parameter of CTileGrid::Place')],
                         class_pages.check(self.facts, 'Lib/Maps.md', section % '- `pcName`: a name.'))
        self.assertEqual([('Lib/Maps.md', 9, 'no declaration of CTileGrid::Place has all of `x`, `szName`')],
                         class_pages.check(self.facts, 'Lib/Maps.md', section % '- `x`: its column.\n- `szName`: its name.'))

    def test_parameter_names(self):
        self.assertEqual(['psTile', 'x', 'y'], class_pages.parameter_names('void Place(STile* psTile, int x, int y = 0)'))
        self.assertEqual(['psTile', 'szName', None], class_pages.parameter_names('void Place(STile* psTile, const char* szName, bool)'))
        self.assertEqual([None], class_pages.parameter_names('void Draw(const char*)'))
        self.assertEqual([], class_pages.parameter_names('int Count(void) const'))
        self.assertEqual(['pmMap', 'ai'], class_pages.parameter_names('void Fill(CMap<int, Ptr<CImage>>* pmMap, int ai[4]) override'))

    def test_long_comment(self):
        errors = class_pages.check(self.facts, 'Lib/Maps.md', '## [`CLong`]\n\nA comment over two lines.\n')
        self.assertEqual([('Lib/Maps.h', 38, 'CLong\'s header comment is more than one line: keep its first sentence there and '
                           'move the rest into Lib/Maps.md')], errors)

    def test_left(self):
        missing = class_pages.left(self.facts, {'Lib/Maps.md': DESCRIPTION})
        #Class by class: a class without a section first, then its methods other classes call, most called first, then
        #the rest by access; Init, a house method, is left out.
        self.assertEqual([('STile', 'x'), ('CTileGrid', 'Count'), ('CTileGrid', 'Place'), ('CTileGrid', 'Place'), ('CTileGrid', 'mpsTiles'), ('CLong', None), ('CLong', 'Grow'),
                          ('CLong', 'Size')],
                         [(found.key, member and found.member_name(member[4], member[1])) for found, member in missing])


class TestPage(unittest.TestCase):
    def test_text_and_places(self):
        facts, errors = class_pages.parse(FACTS)
        ranges = []
        text = class_pages.page_text(facts.classes['CTileGrid'], facts, {'Lib/Maps.md': DESCRIPTION}, ranges)
        lines = text.split('\n')
        self.assertEqual(['---', 'title: CTileGrid', '---', '## [`CTileGrid`]'], lines[:4])
        self.assertEqual('## [`STile`]', lines[11])
        self.assertEqual('<!-- class-page CTileGrid -->', lines[-2])
        self.assertEqual([(4, 1, 7), (12, 9, 3)], ranges)
        class_pages.State.ranges = {'page.md': [(first, 'Lib/Maps.md', start, count) for first, start, count in ranges]}
        self.assertEqual((os.path.join(class_pages.site_sources.ROOT, 'Lib/Maps.md'), 11), class_pages.source_place('page.md', 14))
        self.assertEqual(('page.md', 11), class_pages.source_place('page.md', 11))    # the blank line between
        class_pages.State.ranges = {}


class TestClassesPage(unittest.TestCase):
    def test_index(self):
        #A library's Classes page lists its described classes alphabetically, a helper linking to its section of its
        #main class's page, each with its header comment on one line.
        facts, errors = class_pages.parse(FACTS)
        self.assertEqual('\n'.join(['---', 'title: Classes', '---', '', '# Classes', '',
                                    'The classes this library\'s pages describe, each with its header\'s comment.', '',
                                    '- [CLong](CLong.md): A comment over two lines.',
                                    '- [CTileGrid](CTileGrid.md): A grid of tiles.',
                                    '- [STile](CTileGrid.md#stile): A tile\'s place in a grid.']) + '\n',
                         class_pages.index_text('lib', facts))

    def test_nav(self):
        #The Classes page goes last in the library's own section, once, however deep the section is.
        nav = [{'Home': 'index.md'}, {'Libraries': [{'Lib': ['libraries/lib/index.md', {'Maps': 'libraries/lib/maps.md'}]}]}]
        self.assertTrue(class_pages.add_to_nav(nav, 'lib'))
        self.assertTrue(class_pages.add_to_nav(nav, 'lib'))
        self.assertEqual(['libraries/lib/index.md', {'Maps': 'libraries/lib/maps.md'}, {'Classes': 'libraries/lib/classes/index.md'}],
                         nav[1]['Libraries'][0]['Lib'])
        self.assertFalse(class_pages.add_to_nav(nav, 'other'))


class TestOneRun(unittest.TestCase):
    def test_split(self):
        #The symbol table's run prints its summary, the class links and the class pages' facts together.
        import symbol_table
        stdout = ('hcp65index: 8 classes, 12 diagrams, 0 written.\nclass\tCTileGrid\tLib/Maps.h\t18\t0\n'
                  'page\tLib/Maps.md\tlib\tCTileGrid\tLib/Maps.h\t18\nlink\tCTileGrid\tSTile\tpointer\t1\n'
                  '/root/Lib/Gone.md:1:1: error: its header declares no class the solutions index.\n'
                  'hcp65index: 119747 symbols from 2601 units in 171319 ms.\n')
        summary, relations, facts = symbol_table.split_output(stdout)
        self.assertEqual(['hcp65index: 8 classes, 12 diagrams, 0 written.', 'hcp65index: 119747 symbols from 2601 units in 171319 ms.'], summary)
        self.assertEqual(['class\tCTileGrid\tLib/Maps.h\t18\t0', 'link\tCTileGrid\tSTile\tpointer\t1'], relations)
        self.assertEqual(['page\tLib/Maps.md\tlib\tCTileGrid\tLib/Maps.h\t18',
                          '/root/Lib/Gone.md:1:1: error: its header declares no class the solutions index.'], facts)
        found, errors = class_pages.parse('\n'.join(facts))
        self.assertEqual(['CTileGrid'], found.order)
        self.assertEqual(1, len(errors))


if __name__ == '__main__':
    unittest.main()
