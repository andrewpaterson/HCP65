"""How class_pages.py reads hcp65index -classpages' facts (printed by the symbol table's run, symbol_table.py), splits a description into its classes' sections and checks
it (DocsPlan.txt J2, J4), and lays a page out as Javadoc's, a member without a section inheriting the description of
the one it overrides (J8).

Run by web.py's checks: .venv/bin/python tools/test_class_pages.py
"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import class_pages  # noqa: E402
import code_references  # noqa: E402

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

    def test_helper_of_helper(self):
        #A helper of a helper, listed before it, is on the page its main class is on, in its description and library.
        facts, errors = class_pages.parse('helper\tSTileEdge\tSTile\tLib/Maps.h\t5\n' + FACTS)
        self.assertEqual(('Lib/Maps.md', 'lib'), (facts.classes['STileEdge'].description, facts.classes['STileEdge'].library))
        self.assertEqual(('Lib/Maps.md', 'lib'), (facts.classes['STile'].description, facts.classes['STile'].library))
        self.assertEqual(['STileEdge', 'STile'], [found.key for found in facts.helpers_of('CTileGrid')])
        self.assertEqual({'lib'}, set(class_pages.coverage(facts, {'Lib/Maps.md': DESCRIPTION})))

    def test_member_names(self):
        found = class_pages.Class('C', 'h', 1)
        self.assertEqual('Place', found.member_name('bool Place(int x, int y)', 'function'))
        self.assertEqual('operator', found.member_name('bool operator==(C& c)', 'function'))
        self.assertEqual('SVec2', found.member_name('SVec2<M, N>(const M*)', 'function'))
        self.assertEqual('SVec2', found.member_name('SVec2<SPair<M>, N>(M x, M y)', 'function'))
        self.assertEqual('operator', found.member_name('bool operator>(C& c)', 'function'))
        self.assertEqual('operator', found.member_name('SVec2<M, N>& operator>>(int i)', 'function'))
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
        self.assertEqual('As memcmp and #!text do.', class_pages.plain('As `#!text memcmp` and `#!text` do.'))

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

    def test_facility_mark(self):
        #A class marked as a facility has two comment lines above it: the mark isn't its header comment.
        facts, errors = class_pages.parse(FACTS.replace('comment\tCTileGrid\tA grid of tiles.',
                                                        'comment\tCTileGrid\tA grid of tiles.\n'
                                                        'comment\tCTileGrid\tFacility: Grids kept from use to use'))
        self.assertEqual(['A grid of tiles.'], facts.classes['CTileGrid'].comment)

    def test_comment_too_wide(self):
        #A header comment longer than COMMENT_LIMIT would wrap on the Classes page; one as long as it doesn't.
        facts, errors = class_pages.parse(FACTS)
        wraps = ('CTileGrid\'s header comment is longer than 80 characters, so it wraps on the Classes page: '
                 'shorten it, and the section\'s first sentence with it')
        for comment, expected in [('A grid of tiles, ' + 'x' * 62 + '.', []),
                                  ('A grid of tiles, ' + 'x' * 63 + '.', [('Lib/Maps.h', 17, wraps)])]:
            facts.classes['CTileGrid'].comment = [comment]
            self.assertEqual(expected, class_pages.check(facts, 'Lib/Maps.md', '## [`CTileGrid`]\n\n%s\n' % comment))

    def test_home_page_error(self):
        #Only the home page of a library with class pages must link to its Classes page.
        linked = '| [Classes](classes/index.md) | the described classes |\n'
        error = ('libraries/baselib/index.md doesn\'t link to its Classes page: add a row for it to the page\'s Pages '
                 'table')
        self.assertEqual(error, class_pages.home_page_error('# BaseLib\n', 'libraries/baselib/index.md', {'baselib'}))
        self.assertIsNone(class_pages.home_page_error(linked, 'libraries/baselib/index.md', {'baselib'}))
        self.assertIsNone(class_pages.home_page_error('# GerberLib\n', 'libraries/gerberlib/index.md', {'baselib'}))
        self.assertIsNone(class_pages.home_page_error('# Memory\n', 'libraries/baselib/memory.md', {'baselib'}))

    def test_left(self):
        missing = class_pages.left(self.facts, {'Lib/Maps.md': DESCRIPTION})
        #Class by class: a class without a section first, then its methods other classes call, most called first, then
        #the rest by access; Init, a house method, is left out.
        self.assertEqual([('STile', 'x'), ('CTileGrid', 'Count'), ('CTileGrid', 'Place'), ('CTileGrid', 'Place'), ('CTileGrid', 'mpsTiles'), ('CLong', None), ('CLong', 'Grow'),
                          ('CLong', 'Size')],
                         [(found.key, member and found.member_name(member[4], member[1])) for found, member in missing])


class TestPage(unittest.TestCase):
    def test_text_and_places(self):
        #The class's own text, its diagrams' placeholder, its summaries' placeholders, then its details: a field's
        #and a method's with no section say so, Init's has its section's text under its declaration; then STile's.
        facts, errors = class_pages.parse(FACTS)
        ranges = []
        text = class_pages.page_text(facts.classes['CTileGrid'], facts, {'Lib/Maps.md': DESCRIPTION}, ranges)
        lines = text.split('\n')
        self.assertEqual(['---', 'title: CTileGrid', '---', '## [`CTileGrid`]', '', 'A grid of [`STile`]s?  No: a grid of tiles.', '',
                          '<!-- class-page CTileGrid -->', '', '## Field summary', '', '<!-- class-page-table CTileGrid field -->',
                          '', '## Method summary', '', '<!-- class-page-table CTileGrid method -->', '', '## Field detail', '',
                          '### Protected', '', '#### [`CTileGrid::mpsTiles`]', '', '```cpp', 'STile* mpsTiles;', '```', '',
                          'Not described yet.', '', '## Method detail', '', '### Public', '', '#### [`CTileGrid::Init`]', '',
                          '```cpp', 'void Init(int iCount);', '```', '', 'Makes room.'], lines[:40])
        self.assertIn('## [`STile`]', lines)
        self.assertIn('## STile field summary', lines)
        self.assertEqual([(4, 'Lib/Maps.md', 1, 3), (34, 'Lib/Maps.md', 5, 1), (40, 'Lib/Maps.md', 7, 1), (59, 'Lib/Maps.md', 9, 3)], ranges)
        class_pages.State.ranges = {'page.md': ranges}
        self.assertEqual((os.path.join(class_pages.site_sources.ROOT, 'Lib/Maps.md'), 7), class_pages.source_place('page.md', 40))
        self.assertEqual(('page.md', 39), class_pages.source_place('page.md', 39))    # a made line
        class_pages.State.ranges = {}

    def test_table(self):
        facts, errors = class_pages.parse(FACTS)
        table = class_pages.table_markdown(facts.classes['CTileGrid'], 'method', facts, {'Lib/Maps.md': DESCRIPTION}, {})
        self.assertEqual(['| Modifier and type | Method and description |', '| --- | --- |',
                          '| `void` | [`Init`](#ctilegridinit)`(int iCount)`<br>Makes room. |',
                          '| `int` | [`Count`](#ctilegridcount)`(void) const` |',
                          '| `void` | [`Place`](#ctilegridplace)`(STile* psTile, int x, int y = 0)` |',
                          '| `void` | [`Place`](#ctilegridplace)`(STile* psTile, const char* szName, bool)` |'], table)
        fields = class_pages.table_markdown(facts.classes['CTileGrid'], 'field', facts, {'Lib/Maps.md': DESCRIPTION}, {})
        self.assertEqual('| `protected STile*` | [`mpsTiles`](#ctilegridmpstiles) |', fields[2])


    def test_overloads_grouped(self):
        #Overloads described one by one are under one heading, their name's, each with its declaration and text.
        facts, errors = class_pages.parse(FACTS)
        text = DESCRIPTION.replace('## [`STile`]', '### [`CTileGrid::Place(STile*,int,int)`]\n\nAt a place.\n\n'
                                   '### [`CTileGrid::Place(STile*,const char*,bool)`]\n\nBy name.\n\n## [`STile`]')
        lines = class_pages.page_text(facts.classes['CTileGrid'], facts, {'Lib/Maps.md': text}, []).split('\n')
        at = lines.index('#### [`CTileGrid::Place`]')
        self.assertEqual(['#### [`CTileGrid::Place`]', '', '```cpp', 'void Place(STile* psTile, int x, int y = 0);', '```', '',
                          'At a place.', '', '```cpp', 'void Place(STile* psTile, const char* szName, bool);', '```', '',
                          'By name.'], lines[at:at + 13])
        self.assertEqual(1, sum(1 for line in lines if line.startswith('#### [`CTileGrid::Place')))
        table = class_pages.table_markdown(facts.classes['CTileGrid'], 'method', facts, {'Lib/Maps.md': text}, {})
        self.assertEqual('| `void` | [`Place`](#ctilegridplace)`(STile* psTile, const char* szName, bool)`<br>By name. |', table[5])

    def test_short_heading(self):
        #A class page's member headings show the bare name, keeping the full name's anchor and the code link.
        markdown = '\n'.join(['## [`CTileGrid`](u)', '', '<!-- class-page-table CTileGrid method -->', '', '### Public', '',
                              '#### [`CTileGrid::Init`](https://x/Maps.h#L25)', '', '#### [`CTileGrid::Place(STile*,int,int)`]',
                              '', '#### CTileGrid::operator ==', '', '#### [`CTileGrid::Init`](https://x/Maps.h#L30) { #ctilegridinit-protected }',
                              '', '#### Not a member'])
        lines = class_pages.MEMBER_HEADING.sub(class_pages.short_heading, markdown).split('\n')
        self.assertEqual(['### Public', '#### `Init` { #ctilegridinit }', '#### `Place` { #ctilegridplace }',
                          '#### operator == { #ctilegridoperator }', '#### `Init` { #ctilegridinit-protected }',
                          '#### Not a member'], [line for line in lines if line.startswith('###')])

    def test_github_heading(self):
        #A described class's heading loses its link, and the class's one link to its code goes under it; a heading
        #naming no described class is left alone.
        facts, errors = class_pages.parse(FACTS)
        links = code_references.Links({'Lib': 'https://github.com/someone/Lib'}, {'Lib': 'main'})
        markdown = '## [`CTileGrid`](https://x/Maps.h#L18)\n\n## [`STile`]\n\n## [`CGone`](u)\n## Method summary'
        self.assertEqual('## `CTileGrid` { #ctilegrid }\n\nGitHub: [`Maps.h`](https://github.com/someone/Lib/blob/main/Maps.h#L18)\n\n'
                         '## `STile` { #stile }\n\nGitHub: [`Maps.h`](https://github.com/someone/Lib/blob/main/Maps.h#L9)\n\n'
                         '## [`CGone`](u)\n## Method summary',
                         class_pages.CLASS_HEADING.sub(lambda match: class_pages.github_heading(match, facts, links), markdown))

    def test_place_links(self):
        #Each described class and member is found by its declaration: a page's class at its page's top, a helper at
        #its section on its main class's page, a member at its detail's anchor.
        facts, errors = class_pages.parse(FACTS)
        places = class_pages.place_links(facts, {'Lib/Maps.md': DESCRIPTION})
        self.assertEqual(('libraries/lib/classes/CTileGrid.md', None), places[('Lib/Maps.h', 18)])
        self.assertEqual(('libraries/lib/classes/CTileGrid.md', 'stile'), places[('Lib/Maps.h', 9)])
        self.assertEqual(('libraries/lib/classes/CTileGrid.md', 'stilex'), places[('Lib/Maps.h', 11)])
        self.assertEqual(('libraries/lib/classes/CTileGrid.md', 'ctilegridcount'), places[('Lib/Maps.h', 26)])
        self.assertEqual(places[('Lib/Maps.h', 27)], places[('Lib/Maps.h', 28)])

    def test_short_own_members(self):
        #A class page shows its own class's linked members by their bare names; another class's (its base's too), a
        #struct's, a reference that didn't resolve and one in code keep their full names.
        markdown = '\n'.join(['[`CTileGrid::Init`](u1) then [`CTileGrid::Place(STile*,int)`](u2), [`CTileGrid`](u3),',
                              '[`CGrid::Init`](u4), [`CTileGrid::STile::x`](u5), [`STile::x`](u6), [`CTileGrid::Count`].',
                              '`CTileGrid::Init`'])
        self.assertEqual(['[`Init`](u1) then [`Place(STile*,int)`](u2), [`CTileGrid`](u3),',
                          '[`CGrid::Init`](u4), [`CTileGrid::STile::x`](u5), [`STile::x`](u6), [`CTileGrid::Count`].',
                          '`CTileGrid::Init`'], class_pages.short_own_members(markdown, 'CTileGrid').split('\n'))
        self.assertEqual('[`CTileGridX::Init`](u)', class_pages.short_own_members('[`CTileGridX::Init`](u)', 'CTileGrid'))

    def test_accesses(self):
        #A name with overloads in two accesses has a heading in each, the later's anchor naming its access; the
        #summary table links each overload to its own.
        facts, errors = class_pages.parse(FACTS.replace('public\tfunction\tLib/Maps.h\t28', 'protected\tfunction\tLib/Maps.h\t28'))
        lines = class_pages.page_text(facts.classes['CTileGrid'], facts, {'Lib/Maps.md': DESCRIPTION}, []).split('\n')
        details = lines[lines.index('## Method detail'):]
        self.assertEqual(['### Public', '#### [`CTileGrid::Init`]', '#### [`CTileGrid::Count`]', '#### [`CTileGrid::Place`]',
                          '### Protected', '#### [`CTileGrid::Place`] { #ctilegridplace-protected }'],
                         [line for line in details[:details.index('## [`STile`]')] if line.startswith('###')])
        self.assertNotIn('protected:', lines)
        table = class_pages.table_markdown(facts.classes['CTileGrid'], 'method', facts, {'Lib/Maps.md': DESCRIPTION}, {})
        self.assertIn('[`Place`](#ctilegridplace)`(STile* psTile, int x, int y = 0)`', table[4])
        self.assertIn('[`Place`](#ctilegridplace-protected)`(STile* psTile, const char* szName, bool)`', table[5])

#CSquare derives from CShape, which derives from StandardLib's CObject and CBaseObject, which no description describes.
INHERITED_FACTS = '\n'.join([
    'page\tLib/Shapes.md\tlib\tCShape\tLib/Shapes.h\t5',
    'comment\tCShape\tA shape.',
    'member\tCShape\tpublic\tfunction\tLib/Shapes.h\t8\tvirtual int Area(void) =0\t1',
    'member\tCShape\tpublic\tfunction\tLib/Shapes.h\t9\tvoid Init(void)\t-',
    'ancestors\tCShape\tCObject\tCBaseObject',
    'page\tLib/Square.md\tlib\tCSquare\tLib/Square.h\t5',
    'comment\tCSquare\tA square.',
    'member\tCSquare\tpublic\tfunction\tLib/Square.h\t8\tint Area(void) override\t1',
    'override\tCSquare\t8\tCShape\t8',
    'member\tCSquare\tpublic\tfunction\tLib/Square.h\t9\tvoid Free(void) override\t-',
    'override\tCSquare\t9\tCObject\t13',
    'override\tCSquare\t9\tCBaseObject\t20',
    'member\tCSquare\tprotected\tfield\tLib/Square.h\t11\tint miSide\t-',
    'ancestors\tCSquare\tCShape\tCObject\tCBaseObject',
    'base\tCObject\tStd/Object.h\t10',
    'member\tCObject\tpublic\tfunction\tStd/Object.h\t12\tvoid Kill(void)\t-',
    'member\tCObject\tpublic\tfunction\tStd/Object.h\t13\tvoid Free(void) override\t-',
    'base\tCBaseObject\tStd/BaseObject.h\t15',
    'member\tCBaseObject\tpublic\tfunction\tStd/BaseObject.h\t20\tvirtual void Free(void)\t-',
    'member\tCBaseObject\tprotected\tfield\tStd/BaseObject.h\t22\tint miFlags\t-',
    'member\tCBaseObject\tprivate\tfield\tStd/BaseObject.h\t23\tint miSecret\t-',
    'member\tCBaseObject\tpublic\tfunction\tStd/BaseObject.h\t24\tvoid Kill(void)\t-',
    'everyday\tCObject\tobjects',
    'everyday\tCBaseObject\tobjects',
]) + '\n'

SHAPES = '## [`CShape`]\n\nA shape.\n\n### [`CShape::Area`]\n\nIts area in square pixels.  Never negative.\n\n- Returns: the area.\n'
SQUARE = '## [`CSquare`]\n\nA square.\n\n### [`CSquare::miSide`]\n\nIts side\'s length.\n'
TEXTS = {'Lib/Shapes.md': SHAPES, 'Lib/Square.md': SQUARE}


class TestInherited(unittest.TestCase):
    def setUp(self):
        self.facts, errors = class_pages.parse(INHERITED_FACTS)
        self.square = self.facts.classes['CSquare']

    def test_facts(self):
        #The bases are classes the pages link to, not pages.
        self.assertEqual(['CShape', 'CSquare'], [found.key for found in self.facts.pages()])
        self.assertTrue(self.facts.classes['CObject'].base)
        self.assertEqual(['CShape', 'CObject', 'CBaseObject'], self.square.ancestors)
        self.assertEqual({8: [('CShape', 8)], 9: [('CObject', 13), ('CBaseObject', 20)]}, self.square.overrides)
        self.assertEqual(['Kill', 'Free'], self.facts.classes['CObject'].member_names())

    def test_model(self):
        #Area has no section and inherits CShape's; Free overrides only functions no description describes.
        model = class_pages.model_of(self.square, self.facts, TEXTS, {})
        self.assertEqual([('method', 'Area'), ('method', 'Free'), ('field', 'miSide')], [(unit.kind, unit.name) for unit in model.units])
        area, free, side = model.units
        self.assertEqual('CShape', area.inherited[0].key)
        self.assertIsNone(free.inherited)
        self.assertEqual('miSide', side.name)
        self.assertEqual('Its area in square pixels.', class_pages.first_sentence(class_pages.text_of(area)))
        self.assertEqual('csquarearea', area.anchor(self.square))

    def test_page(self):
        #The copied text is marked and its lines come from Shapes.md; Area's says what it specifies, Free's what it
        #overrides, the nearest (no links in the test).
        ranges = []
        lines = class_pages.page_text(self.square, self.facts, TEXTS, ranges).split('\n')
        at = lines.index('#### [`CSquare::Area`]')
        self.assertEqual(['#### [`CSquare::Area`]', '', '```cpp', 'int Area(void) override;', '```', '',
                          '_Description copied from [CShape::Area](CShape.md#cshapearea):_', '',
                          'Its area in square pixels.  Never negative.', '', '_Returns:_ the area.', '',
                          '_Specified by:_ [CShape::Area](CShape.md#cshapearea)', '', '#### [`CSquare::Free`]', '', '```cpp',
                          'void Free(void) override;', '```', '', 'Not described yet.', '', '_Overrides:_ [CObject::Free]()'],
                         lines[at:at + 23])
        self.assertIn((at + 9, 'Lib/Shapes.md', 7, 3), ranges)
        #What it inherits comes last, after the details.
        self.assertEqual(['## Inherited members', '', '<!-- class-page-inherited CSquare -->', ''], lines[-4:])

    def test_inherited(self):
        #Nearest first; a name a nearer class declares is hidden (Area, Free, and CBaseObject's Kill); private isn't
        #inherited; the bases link to their lines (none in the test); the everyday classes are folded, with counts.
        self.assertEqual(['**Methods inherited from [CShape](CShape.md):** [`Init`](CShape.md#cshapeinit)', '',
                          '**Inherited from everyday classes:** [CObject]() (1 method), [CBaseObject]() (1 field)', ''],
                         class_pages.inherited_markdown(self.square, self.facts, TEXTS, {}, None))
        self.assertEqual({'CObject': 'objects', 'CBaseObject': 'objects'}, self.facts.everyday)
        #Not folded, their members are listed.
        self.facts.everyday.clear()
        self.assertEqual(['**Methods inherited from [CShape](CShape.md):** [`Init`](CShape.md#cshapeinit)', '',
                          '**Methods inherited from [CObject]():** [`Kill`]()', '',
                          '**Fields inherited from [CBaseObject]():** [`miFlags`]()', ''],
                         class_pages.inherited_markdown(self.square, self.facts, TEXTS, {}, None))

    def test_returns(self):
        self.assertEqual([], class_pages.check(self.facts, 'Lib/Shapes.md', SHAPES))
        text = SQUARE + '\n### [`CSquare::Free`]\n\nLets go.\n\n- Returns: nothing.\n'
        self.assertEqual([('Lib/Square.md', 13, '- Returns: under CSquare::Free, which returns nothing')],
                         class_pages.check(self.facts, 'Lib/Square.md', text))
        self.assertTrue(class_pages.returns_something('virtual int Area(void) =0', 'Area'))
        self.assertFalse(class_pages.returns_something('static void Free(void)', 'Free'))
        self.assertEqual(['int', 'constchar*', 'bool'], class_pages.parameter_types('void Place(int x, const char* sz = "a", bool)'))

    def test_labels(self):
        page = class_pages.PageLines()
        class_pages.add_text(page, ['', 'Puts it.', '- `x`: its column.', '  Or row.', '- Returns: true.', 'More.'], 'D.md', 10)
        self.assertEqual(['Puts it.', '', '_Parameters:_', '', '- `x`: its column.', '  Or row.', '', '_Returns:_ true.', 'More.'], page.lines)
        self.assertEqual([('D.md', 11), None, None, None, ('D.md', 12), ('D.md', 13), None, ('D.md', 14), ('D.md', 15)], page.places)

    def test_left_and_coverage(self):
        #Every member now, Init and Free too; Area is described by what it inherits.
        missing = class_pages.left(self.facts, TEXTS)
        self.assertEqual([('CShape', 'Init'), ('CSquare', 'Free')],
                         [(found.key, found.member_name(member[4], member[1])) for found, member in missing])
        self.assertEqual({'lib': (3, 5)}, class_pages.coverage(self.facts, TEXTS))

    def test_finished(self):
        #A finished library's undescribed class (from the symbol table) and members are errors; another library's aren't.
        table = 'CCircle\tclass\tR/Libraries/Lib/Circle.h\t4\nCOther\tclass\tR/Libraries/Other/Other.h\t4\nCShape\tclass\tR/Libraries/Lib/Shapes.h\t5\n'
        errors = class_pages.finished_errors(self.facts, TEXTS, ['lib'], table)
        self.assertEqual([('R/Libraries/Lib/Circle.h', 4), ('Lib/Shapes.h', 9), ('Lib/Square.h', 9)], [(path, line) for path, line, message in errors])
        self.assertIn('CCircle has no description, and lib is finished', errors[0][2])
        self.assertIn('CSquare::Free isn\'t described, and lib is finished', errors[2][2])
        self.assertEqual([], class_pages.finished_errors(self.facts, TEXTS, [], table))

    def test_only_declared(self):
        #A class nothing defines has nothing to describe: a friend, a forward declaration, one a macro declares.
        self.assertTrue(class_pages.only_declared('CFree', 'friend class CFree;'))
        self.assertTrue(class_pages.only_declared('CFree', 'class CFree;'))
        self.assertTrue(class_pages.only_declared('SThreadName_Window', 'THREAD_NAME(Window);\t//The window\'s thread.'))
        self.assertFalse(class_pages.only_declared('CFree', 'class CFree'))
        self.assertFalse(class_pages.only_declared('CFree', 'class CFree : public CKillable'))
        self.assertFalse(class_pages.only_declared('SPair', 'struct SPair { int i; };'))
        self.assertFalse(class_pages.only_declared('CFree', ''))


class TestClassesPage(unittest.TestCase):
    def test_index(self):
        #A library's Classes page lists its described classes in their header's order, a helper linking to its section
        #of its main class's page, each with its header comment on one line.  A header in no filter is in the table
        #under the page's title.
        facts, errors = class_pages.parse(FACTS)
        self.assertEqual('\n'.join(['---', 'title: Classes', '---', '', '# Classes', '',
                                    'The classes this library\'s pages describe, under their headers\' filters in the '
                                    'library\'s project as Solution Explorer shows them, each with its header\'s comment.', '',
                                    '| Class | Description |', '|---|---|',
                                    '| [STile](CTileGrid.md#stile) | A tile\'s place in a grid. |',
                                    '| [CTileGrid](CTileGrid.md) | A grid of tiles. |',
                                    '| [CLong](CLong.md) | A comment over two lines. |']) + '\n',
                         class_pages.index_text('lib', facts, lambda header: []))

    def test_index_filters(self):
        #A heading for each filter that holds a class, its whole path on one line, a filter's own table before the
        #filters in it, and filters alphabetical whatever the case.
        facts, errors = class_pages.parse(FACTS)
        facts.classes['CLong'].header = 'Lib/Long.h'
        filters = {'Lib/Maps.h': ['Data', 'maps'], 'Lib/Long.h': ['Data']}
        text = class_pages.index_text('lib', facts, lambda header: filters[header])
        self.assertEqual(['### Data', '| [CLong](CLong.md) | A comment over two lines. |', '### Data \u2192 maps',
                          '| [STile](CTileGrid.md#stile) | A tile\'s place in a grid. |',
                          '| [CTileGrid](CTileGrid.md) | A grid of tiles. |'],
                         [line for line in text.split('\n') if line.startswith('#') and not line.startswith('# ') or line.startswith('| [')])

    def test_header_filters(self):
        #A header's filter is the nearest project's at or above it that lists it, Source or Assembly at the top left
        #out; a header no project lists has none.
        import tempfile
        with tempfile.TemporaryDirectory() as root:
            os.makedirs(os.path.join(root, 'Lib', 'Maps'))
            with open(os.path.join(root, 'Lib', 'Lib.vcxproj.filters'), 'w') as file:
                file.write('<?xml version="1.0" encoding="utf-8"?>\n'
                           '<Project ToolsVersion="4.0" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">\n'
                           '  <ItemGroup>\n'
                           '    <ClInclude Include="Maps\\Maps.h">\n      <Filter>Source\\Data\\Maps</Filter>\n    </ClInclude>\n'
                           '    <ClInclude Include="Long.h">\n      <Filter>Assembly\\Long</Filter>\n    </ClInclude>\n'
                           '    <ClInclude Include="Plain.h">\n      <Filter>Other</Filter>\n    </ClInclude>\n'
                           '    <ClInclude Include="Bare.h" />\n'
                           '  </ItemGroup>\n</Project>\n')
            filters = class_pages.HeaderFilters(root)
            self.assertEqual(['Data', 'Maps'], filters('Lib/Maps/Maps.h'))
            self.assertEqual(['Data', 'Maps'], filters('Lib/Maps/MAPS.h'))
            self.assertEqual(['Long'], filters('Lib/Long.h'))
            self.assertEqual(['Other'], filters('Lib/Plain.h'))
            self.assertEqual([], filters('Lib/Bare.h'))
            self.assertEqual([], filters('Lib/Unlisted.h'))

    def test_nav(self):
        #The Classes section goes last in the library's own section, once, however deep the section is: its index
        #page only, as the class pages would make the sidebar ever longer.
        nav = [{'Home': 'index.md'}, {'Libraries': [{'Lib': ['libraries/lib/index.md', {'Maps': 'libraries/lib/maps.md'}]}]}]
        self.assertTrue(class_pages.add_to_nav(nav, 'lib'))
        self.assertTrue(class_pages.add_to_nav(nav, 'lib'))
        self.assertEqual(['libraries/lib/index.md', {'Maps': 'libraries/lib/maps.md'},
                          {'Classes': ['libraries/lib/classes/index.md']}],
                         nav[1]['Libraries'][0]['Lib'])
        self.assertFalse(class_pages.add_to_nav(nav, 'other'))

    def test_adopt_class_pages(self):
        #A class page, not in the nav, gets the Classes section as its parent, so its breadcrumbs lead back through
        #it; a page elsewhere keeps none.
        from mkdocs.config.defaults import MkDocsConfig
        from mkdocs.structure.files import File, Files
        from mkdocs.structure.nav import get_navigation
        config = MkDocsConfig()
        config.load_dict({'site_name': 'Site', 'docs_dir': os.path.dirname(os.path.abspath(__file__)),
                          'nav': [{'Lib': ['libraries/lib/index.md',
                                           {'Classes': ['libraries/lib/classes/index.md']}]}]})
        config.validate()
        files = Files([File(path, config.docs_dir, '/site', False) for path in
                       ['libraries/lib/index.md', 'libraries/lib/classes/index.md', 'libraries/lib/classes/CGrid.md',
                        'other.md']])
        nav = get_navigation(files, config)
        class_pages.adopt_class_pages(nav.items, files)
        classes = nav.items[0].children[1]
        grid = files.get_file_from_path('libraries/lib/classes/CGrid.md').page
        self.assertIs(classes, grid.parent)
        self.assertEqual(['Lib', 'Classes'], [section.title for section in reversed(grid.ancestors)])
        self.assertIsNone(files.get_file_from_path('other.md').page.parent)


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


class TestFilterTree(unittest.TestCase):
    def test_filter_tree(self):
        #Each filter level nested under the one before it; a level with its own heading links to it, one without to
        #the first heading under it; the levels keep the page's order.
        from mkdocs.structure.toc import AnchorLink
        top = AnchorLink('Classes', 'classes', 1)
        for title, anchor in [('Data \u2192 Array', 'data-array'), ('Data \u2192 List', 'data-list'),
                              ('Data \u2192 List \u2192 Minimal \u2192 Typed', 'data-list-minimal-typed'),
                              ('Error', 'error'), ('File \u2192 Basic', 'file-basic')]:
            top.children.append(AnchorLink(title, anchor, 3))
        tree = class_pages.filter_tree([top])
        self.assertEqual(1, len(tree))
        self.assertEqual(['Data', 'Error', 'File'], [item.title for item in tree[0].children])
        data, error, file = tree[0].children
        self.assertEqual('data-array', data.id)
        self.assertEqual([('Array', 'data-array'), ('List', 'data-list')],
                         [(item.title, item.id) for item in data.children])
        minimal = data.children[1].children[0]
        self.assertEqual(('Minimal', 'data-list-minimal-typed'), (minimal.title, minimal.id))
        self.assertEqual(('Typed', 'data-list-minimal-typed', 5),
                         (minimal.children[0].title, minimal.children[0].id, minimal.children[0].level))
        self.assertEqual(('Error', 'error', []), (error.title, error.id, error.children))
        self.assertEqual(('file-basic', ['Basic']), (file.id, [item.title for item in file.children]))


if __name__ == '__main__':
    unittest.main()
