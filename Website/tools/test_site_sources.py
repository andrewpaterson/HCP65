"""How site_sources.py reads extra.assets: files the site serves that aren't pages (DiagramPlan.txt A2).

Run by web.py's checks: .venv/bin/python tools/test_site_sources.py
"""
import os
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import site_sources  # noqa: E402


class TestAssetFiles(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.folder)
        for name in ('Font.ttf', 'Font-OFL.txt', 'README.md'):
            with open(os.path.join(self.folder, name), 'w', encoding='utf-8') as file:
                file.write(name)
        self.relative = os.path.relpath(self.folder, site_sources.ROOT)

    def test_named_files_only(self):
        files = site_sources.asset_files([{'folder': self.relative, 'site': 'fonts/',
                                           'files': ['Font.ttf', 'Font-OFL.txt']}])
        self.assertEqual({os.path.join('fonts', 'Font.ttf'): os.path.join(self.folder, 'Font.ttf'),
                          os.path.join('fonts', 'Font-OFL.txt'): os.path.join(self.folder, 'Font-OFL.txt')}, files)

    def test_missing_file(self):
        with self.assertRaisesRegex(site_sources.SourcesError, 'Gone.ttf is not a file'):
            site_sources.asset_files([{'folder': self.relative, 'site': 'fonts', 'files': ['Gone.ttf']}])

    def test_entry_needs_its_keys(self):
        with self.assertRaisesRegex(site_sources.SourcesError, 'needs folder, site and files'):
            site_sources.asset_files([{'folder': self.relative, 'site': 'fonts'}])

    def test_mkdocs_yml(self):
        files = site_sources.asset_files()
        self.assertIn(os.path.join('fonts', 'InterVariable.ttf'), files)
        self.assertTrue(all(os.path.isfile(real) for real in files.values()))


if __name__ == '__main__':
    unittest.main()
