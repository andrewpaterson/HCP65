#!/usr/bin/env python3
"""The table of Analyse Solution's checks on the IDE's analysis page, written from the checks themselves.

Each check says what it finds and what to do about it (HCP65-IDE's InspectionLib, CInspection::GetFinds and GetDo),
which the IDE shows too, and hcp65index -checks prints them as the table's rows.  They are written into the page
between its two marker comments, not included as the site is built: a reference to code is only linked in a page's own
text, and the page is read in the IDE as well.

    inspection_table.py            the page's table written again, if it differs
    inspection_table.py --check    nothing written: an error if it differs

Problems are printed as "<file>:<line>:1: error: ..." lines, which the IDE's Build pane opens; it exits 1 if there are
any.
"""
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import site_sources  # noqa: E402
import symbol_table  # noqa: E402

PAGE = os.path.join(site_sources.ROOT, 'HCP65-IDE', 'HCP65IDE', 'HCP65IDE', 'Docs', 'ide', 'analysis.md')
BEGIN = '<!-- checks: from hcp65index -checks, by HCP65/Website/tools/inspection_table.py -->'
END = '<!-- checks end -->'
HEADING = '| Check | Finds | Do |\n|---|---|---|\n'


class InspectionTableError(Exception):
    """The page can't take the table; line is where, from 1."""

    def __init__(self, line, message):
        super().__init__(message)
        self.line = line


def with_table(page, rows):
    """The page's text with the rows in place of what is between its markers."""
    begin = page.find(BEGIN + '\n')
    if begin < 0:
        raise InspectionTableError(1, 'the page has no line "%s" for the table of checks to go after' % BEGIN)
    after = begin + len(BEGIN) + 1
    end = page.find(END, after)
    if end < 0:
        raise InspectionTableError(page.count('\n', 0, begin) + 1, 'no "%s" ends the table of checks' % END)
    return page[:after] + '\n' + HEADING + rows + '\n' + page[end:]


def first_difference(old, new):
    """The line, from 1, at which two texts first differ."""
    old_lines = old.split('\n')
    for index, line in enumerate(new.split('\n')):
        if index >= len(old_lines) or old_lines[index] != line:
            return index + 1
    return len(old_lines)


def read_rows():
    """What hcp65index -checks prints."""
    return subprocess.run([symbol_table.program(), '-checks'], capture_output=True, check=True).stdout.decode('utf-8')


def main(arguments):
    if arguments not in ([], ['--check']):
        print(__doc__.strip())
        return 2
    with open(PAGE, encoding='utf-8', newline='') as file:
        page = file.read()
    try:
        written = with_table(page, read_rows())
    except InspectionTableError as error:
        print('%s:%d:1: error: %s' % (PAGE, error.line, error))
        return 1
    if written == page:
        return 0
    if arguments:
        print("%s:%d:1: error: the table of checks isn't what the checks say: run HCP65/Website/tools/inspection_table.py, "
              "and change a check's words in its GetFinds or GetDo" % (PAGE, first_difference(page, written)))
        return 1
    with open(PAGE, 'w', encoding='utf-8', newline='') as file:
        file.write(written)
    print('%s: the table of checks written' % PAGE)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
