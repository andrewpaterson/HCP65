#!/usr/bin/env python3
"""Every collection class of BaseLib has a row on the chooser page (CommonLibraries' ExistingFacilitiesPlan.txt,
step 1).

The chooser page (CommonLibraries/Libraries/BaseLib/Docs/libraries/baselib/choosing.md) says, for every collection
BaseLib has, whether it is to be used and for what.  A collection written later would be missing from it, and a page
that leaves classes out stops being believed; so this check fails until the new class has its row.

A collection class is a class whose name starts with C, declared (with its body) in a BaseLib header whose file name
starts with one of PREFIXES.  It has a row when a line of one of the page's tables starts with it as a reference to
code: | [`CArrayBit`] |; a mention elsewhere isn't a row.  A row for a class that no longer exists is the reference
check's to find (code_references.py), not this one's.

    check_collections.py        the classes with no row

Problems are printed as "<file>:<line>:<column>: error: ..." lines, which the IDE's Build pane opens; it exits 1 if
there are any.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import site_sources  # noqa: E402

BASELIB = os.path.join(site_sources.ROOT, 'CommonLibraries', 'Libraries', 'BaseLib')
PAGE = os.path.join(BASELIB, 'Docs', 'libraries', 'baselib', 'choosing.md')
PREFIXES = ('Array', 'Map', 'Hash', 'Index', 'List', 'LinkedList', 'Set', 'Tree', 'Queue')
NOT_COLLECTIONS = ('ListenSocket.h',)        # headers a prefix catches that hold no collection

# A class's declaration, to the end of its line or to a body that starts on it (class CMapInt : public CMap<int> {};).
DECLARATION = re.compile(r'^(?:template\s*<[^>]*>\s*)?class\s+(C\w+)[^;{\n]*(?=\{|$)', re.M)
ROW = re.compile(r'^\|\s*\[`(\w+)`\]\s*\|', re.M)


def header_classes(text):
    """The (class, line) of every class with a name starting C that the header's text declares with its body."""
    found = []
    for match in DECLARATION.finditer(text):
        if text[match.end():].lstrip().startswith('{'):
            found.append((match.group(1), text.count('\n', 0, match.start(1)) + 1))
    return found


def collection_classes(folder):
    """The (class, header path, line) of every collection class declared in the folder's headers, by class."""
    classes = {}
    for name in sorted(os.listdir(folder)):
        if name.endswith('.h') and name.startswith(PREFIXES) and name not in NOT_COLLECTIONS:
            path = os.path.join(folder, name)
            with open(path, encoding='latin-1') as file:
                text = file.read()
            for found, line in header_classes(text):
                classes.setdefault(found, (path, line))
    return [(found, path, line) for found, (path, line) in sorted(classes.items())]


def page_classes(text):
    """The classes the page's tables have a row for."""
    return set(ROW.findall(text))


def problems(classes, named, page):
    """An error line for each class with no row on the page."""
    lines = []
    for found, path, line in classes:
        if found not in named:
            lines.append('%s:%d:1: error: the collection class %s has no row on the chooser page (%s)'
                         % (path, line, found, page))
    return lines


def main(arguments):
    try:
        with open(PAGE, encoding='utf-8') as file:
            named = page_classes(file.read())
        classes = collection_classes(BASELIB)
    except OSError as error:
        sys.stdout.write('error: %s\n' % error)
        return 1
    lines = problems(classes, named, PAGE)
    for line in lines:
        sys.stdout.write(line + '\n')
    sys.stdout.write('%d collection classes, %d with no row on the chooser page\n' % (len(classes), len(lines)))
    return 1 if lines else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
