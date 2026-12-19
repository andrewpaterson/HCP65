"""How diagrams.py finds a mermaid fence's SVG (DiagramPlan.txt E1).

Run by web.py's checks: .venv/bin/python tools/test_diagrams.py
"""
import os
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import diagrams  # noqa: E402
import site_sources  # noqa: E402


class TestNames(unittest.TestCase):
    def test_same_as_hcp65index(self):
        #TestIndexLib's TestPageDiagramsName has the same text and name.
        self.assertEqual('diagram-34ed8d93cb31212c', diagrams.name_of('flowchart LR\n    a["One<br>two"] --> b\n\taccTitle:  A  test\n'))
        self.assertEqual('diagram-cbf29ce484222325', diagrams.name_of(''))

    def test_blanks_dont_matter(self):
        self.assertEqual(diagrams.name_of('flowchart LR\n  a --> b'), diagrams.name_of('\nflowchart \t LR\r\n\n a  -->  b  \n'))
        self.assertNotEqual(diagrams.name_of('flowchart LR\n  a --> b'), diagrams.name_of('flowchart LR\n  a --> c'))

    def test_non_ascii(self):
        self.assertEqual(diagrams.name_of('a["Béziers"]'), diagrams.name_of('a["Béziers"] '))


class TestFences(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.folder)
        self.source = 'flowchart LR\n    a --> b'
        with open(os.path.join(self.folder, diagrams.name_of(self.source) + '.svg'), 'w', encoding='utf-8') as file:
            file.write('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 640 320" width="10em" height="5em" class="diagram" '
                       'role="img">\n  <title>T</title>\n</svg>\n')

    def test_found(self):
        self.assertIn('<title>T</title>', diagrams.svg_of(self.source, self.folder))
        self.assertIsNone(diagrams.svg_of('flowchart LR\n    a --> c', self.folder))

    def test_wrapped(self):
        page = diagrams.wrap(diagrams.svg_of(self.source, self.folder), 3)
        self.assertIn('<a class="glightbox diagram-zoom" data-type="inline"', page)
        self.assertIn('href="#diagram-3"', page)
        self.assertNotIn(' title=', page)
        self.assertIn('<svg id="diagram-3" xmlns=', page)
        #The lightbox shows it at its own width and the slide's padding; without a width, nearly the screen's.
        self.assertIn('data-width="calc(10em + 40px)"', page)
        self.assertIn('data-width="95vw"', diagrams.wrap('<svg class="diagram"></svg>', 4))
        self.assertEqual(1, page.count(' id="diagram-3"'))

    def test_formatted(self):
        diagrams.State.folder = self.folder
        diagrams.State.number = 0
        diagrams.State.errors = 0
        try:
            first = diagrams.fence_diagram(self.source, 'mermaid', 'mermaid', {}, None)
            second = diagrams.fence_diagram(self.source, 'mermaid', 'mermaid', {}, None)
            with self.assertLogs('mkdocs.hooks.diagrams', level='ERROR') as logged:
                missing = diagrams.fence_diagram('flowchart LR\n  x --> <y>', 'mermaid', 'mermaid', {}, None)
        finally:
            diagrams.State.folder = diagrams.FOLDER
        self.assertIn('id="diagram-1"', first)
        self.assertIn('id="diagram-2"', second)
        self.assertIn('x --&gt; &lt;y&gt;', missing)
        self.assertIn('has no diagram (diagram-98a238b96423d94c.svg)', logged.output[0])
        self.assertEqual(1, diagrams.State.errors)
        diagrams.State.errors = 0

    def test_use_format(self):
        config = {'mdx_configs': {'pymdownx.superfences': {'custom_fences': [{'name': 'mermaid', 'class': 'mermaid', 'format': None}]}}}
        diagrams.use_format(config)
        self.assertIs(diagrams.fence_diagram, config['mdx_configs']['pymdownx.superfences']['custom_fences'][0]['format'])


class TestMessages(unittest.TestCase):
    def test_messages(self):
        output = ('/a/page.md:24:1: error: a mermaid block the site can\'t draw\n'
                  '/a/other.md:3:1: warning: the flowchart is wider than the site\'s column\n'
                  'hcp65index: 2 diagrams, 1 written, 0 removed, 1 errors.\n')
        self.assertEqual([('/a/page.md', 24, 'error', 'a mermaid block the site can\'t draw'),
                          ('/a/other.md', 3, 'warning', 'the flowchart is wider than the site\'s column')], diagrams.messages_of(output))

    def test_fonts_folder(self):
        self.assertEqual(os.path.join('x', 'Resources'), diagrams.fonts_folder({'fonts/InterVariable.ttf': os.path.join('x', 'Resources', 'InterVariable.ttf')}))
        with self.assertRaises(site_sources.SourcesError):
            diagrams.fonts_folder({'fonts/Other.ttf': 'Other.ttf'})

    def test_has_diagrams(self):
        self.assertTrue(diagrams.has_diagrams('text\n```mermaid\nflowchart LR\n```\n'))
        self.assertTrue(diagrams.has_diagrams('- item\n\n    ~~~ mermaid\n'))
        self.assertFalse(diagrams.has_diagrams('```cpp\nint a;\n```\n'))


if __name__ == '__main__':
    unittest.main()
