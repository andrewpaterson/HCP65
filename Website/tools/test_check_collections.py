"""How check_collections.py finds BaseLib's collection classes and the chooser page's rows (CommonLibraries'
ExistingFacilitiesPlan.txt, step 1).

Run by web.py's checks: .venv/bin/python tools/test_check_collections.py
"""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_collections  # noqa: E402


def write(folder, name, text):
    path = os.path.join(folder, name)
    with open(path, 'w', encoding='utf-8') as file:
        file.write(text)
    return path


class TestCheckCollections(unittest.TestCase):
    def test_header_classes(self):
        text = ('class CChars;\n'
                'struct SMapIterator\n{\n};\n'
                'class CMapBlock : public CMalloc, public CDataIO\n{\n};\n'
                'template<class M>\nclass CMapTemplate : public CMapBlock\n{\n};\n'
                'template<class K, class V> class CMapPair\n{\n};\n'
                'class CMapIntInt : public CMapTemplate<int> {};\n')
        self.assertEqual(check_collections.header_classes(text),
                         [('CMapBlock', 5), ('CMapTemplate', 9), ('CMapPair', 12), ('CMapIntInt', 15)])

    def test_collection_classes(self):
        with tempfile.TemporaryDirectory() as folder:
            write(folder, 'MapBlock.h', 'class CMapBlock\n{\n};\n')
            write(folder, 'QueueTemplate.h', 'template<class M>\nclass CQueueTemplate\n{\n};\n')
            write(folder, 'Chars.h', 'class CChars\n{\n};\n')
            write(folder, 'ListenSocket.h', 'class CListenSocket\n{\n};\n')
            write(folder, 'MapBlock.cpp', 'class CMapHidden\n{\n};\n')
            classes = check_collections.collection_classes(folder)
        self.assertEqual([(found, os.path.basename(path), line) for found, path, line in classes],
                         [('CMapBlock', 'MapBlock.h', 1), ('CQueueTemplate', 'QueueTemplate.h', 2)])

    def test_problems(self):
        named = check_collections.page_classes('| [`CMapBlock`] | Part | the map |\n[`CQueueTemplate`] in text\n'
                                               '| A need | [`CQueueTemplate`] |\n| [`CFreeList`] | Use | |\n')
        self.assertEqual(named, {'CMapBlock', 'CFreeList'})
        classes = [('CMapBlock', 'MapBlock.h', 1), ('CQueueTemplate', 'QueueTemplate.h', 2)]
        self.assertEqual(check_collections.problems(classes, named, 'choosing.md'),
                         ['QueueTemplate.h:2:1: error: the collection class CQueueTemplate has no row on the chooser '
                          'page (choosing.md)'])


if __name__ == '__main__':
    unittest.main()
