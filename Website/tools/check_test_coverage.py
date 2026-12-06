#!/usr/bin/env python3
"""Every test of the compiler has a home on a page (CommonLibraries' CompilerDocsPlan.txt, step 1).

A page's section names the tests it writes up in a hidden comment under its heading:

    <!-- tests DclStaticAssert* StmtFor* TestCPP65IRMangledNames -->

and a section that will write them up, but doesn't yet, names them the same way as planned:

    <!-- tests-planned Clause07* -->

A name is a case's name or a test function's (compiler_tests.py says which tests there are), and * and ? match as
in file names; a comment may run over several lines.  Every test must be named by exactly one comment, and every name
a comment gives must match a test.  Every test is written up, so a planned test or one with no home is an error too
(STRICT): a new test needs its home on a page before the site builds.

    check_test_coverage.py                 what is written up, planned and left, page by page
    check_test_coverage.py -left           also every test with no home, by where it is
    check_test_coverage.py -page <page>    the tests the page's comments name, with where each is written
    check_test_coverage.py -strict         planned and homeless tests are errors (always, while STRICT is True)

Problems are printed as "<file>:<line>:<column>: error: ..." lines, which the IDE's Build pane opens; it exits 1 if
there are any.
"""
import fnmatch
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compiler_tests  # noqa: E402
import site_sources  # noqa: E402

STRICT = True       # every test is written up: planned and homeless tests are errors

MARKER = re.compile(r'<!--\s*(tests-planned|tests)(\s.*?)?-->', re.S)
HEADING = re.compile(r'^(#{1,6})\s+(.*?)\s*#*\s*$')
FENCE = re.compile(r'^\s*(```+|~~~+)')


class Marker:
    """A comment naming tests: its page, line and column, its section's heading, whether it is planned, its names."""

    def __init__(self, page, line, column, section, planned, names):
        self.page = page
        self.line = line
        self.column = column
        self.section = section
        self.planned = planned
        self.names = names

    def where(self):
        return '%s:%d:%d' % (self.page, self.line, self.column)


def fenced_lines(text):
    """The numbers of the lines inside (or opening and closing) fenced code."""
    inside = set()
    fence = None
    for number, line in enumerate(text.split('\n'), 1):
        match = FENCE.match(line)
        if match:
            inside.add(number)
            fence = None if fence and match.group(1)[0] == fence else (fence or match.group(1)[0])
            continue
        if fence:
            inside.add(number)
    return inside


def markers(page, text):
    """A page's comments naming tests, outside fenced code."""
    fenced = fenced_lines(text)
    headings = []
    for number, line in enumerate(text.split('\n'), 1):
        match = HEADING.match(line)
        if match and number not in fenced:
            headings.append((number, match.group(2)))
    found = []
    for match in MARKER.finditer(text):
        line = text.count('\n', 0, match.start()) + 1
        if line in fenced:
            continue
        column = match.start() - (text.rfind('\n', 0, match.start()) + 1) + 1
        section = ''
        for number, heading in headings:
            if number <= line:
                section = heading
        found.append(Marker(page, line, column, section, match.group(1) == 'tests-planned', (match.group(2) or '').split()))
    return found


def page_markers(pages):
    """Every comment naming tests in the pages, page by page."""
    found = []
    for page in pages:
        with open(page, encoding='utf-8') as file:
            text = file.read()
        if 'tests' in text:
            found += markers(page, text)
    return found


def homes(found, tests):
    """Each test's homes, and the problems: a comment naming nothing, a name matching no test."""
    names = compiler_tests.by_name(tests)
    home_of = {}        # name -> the markers naming it
    problems = []
    for marker in found:
        if not marker.names:
            problems.append((marker.where(), 'the comment names no tests'))
        for pattern in marker.names:
            matched = fnmatch.filter(names, pattern) if any(c in pattern for c in '*?[') else ([pattern] if pattern in names else [])
            if not matched:
                problems.append((marker.where(), '%s names no test of the compiler\'s' % pattern))
            for name in matched:
                if marker not in home_of.setdefault(name, []):
                    home_of[name].append(marker)
    for name, markers_of in sorted(home_of.items()):
        if len(markers_of) > 1:
            for marker in markers_of[1:]:
                problems.append((marker.where(), '%s already has a home at %s' % (name, markers_of[0].where())))
    return home_of, problems


def relative(path):
    return os.path.relpath(path, site_sources.ROOT)


def report(tests, found, strict=False, left=False, out=sys.stdout):
    """Prints the counts and the problems; returns the number of errors."""
    home_of, problems = homes(found, tests)
    names = compiler_tests.by_name(tests)
    written = planned = 0
    per_page = {}
    for name, markers_of in home_of.items():
        marker = markers_of[0]
        count = len(names[name])
        counts = per_page.setdefault(marker.page, [0, 0])
        if marker.planned:
            planned += count
            counts[1] += count
        else:
            written += count
            counts[0] += count
    homeless = [test for test in tests if test.name not in home_of]
    errors = 0
    for where, message in problems:
        out.write('%s: error: %s\n' % (where, message))
        errors += 1
    if strict:
        for marker in found:
            if marker.planned:
                out.write('%s: error: tests planned, not written up: %s\n' % (marker.where(), ' '.join(marker.names)))
                errors += 1
        for test in homeless:
            out.write('%s:%d:1: error: %s has no home on a page\n' % (test.path, test.line, test.name))
            errors += 1
    out.write('The compiler\'s tests: %d written up, %d planned, %d with no home, of %d\n'
              % (written, planned, len(homeless), len(tests)))
    for page, (page_written, page_planned) in sorted(per_page.items(), key=lambda item: relative(item[0])):
        out.write('  %-85s %5d written up %5d planned\n' % (relative(page), page_written, page_planned))
    if left and homeless:
        out.write('With no home:\n')
        by_origin = {}
        for test in homeless:
            by_origin.setdefault(test.origin or test.kind, []).append(test.name)
        for origin, names_of in sorted(by_origin.items()):
            out.write('  %s (%d): %s\n' % (origin, len(names_of), ' '.join(names_of)))
    return errors


def list_page(page, tests, found, out=sys.stdout):
    """The tests a page's comments name, comment by comment, with where each test is written."""
    names = compiler_tests.by_name(tests)
    page = os.path.realpath(page)
    for marker in found:
        if os.path.realpath(marker.page) != page:
            continue
        out.write('%s: %s%s\n' % (marker.where(), marker.section or '(no heading)', ' (planned)' if marker.planned else ''))
        for pattern in marker.names:
            matched = fnmatch.filter(names, pattern) if any(c in pattern for c in '*?[') else [pattern]
            for name in matched:
                for test in names.get(name, []):
                    out.write('  %s:%d: %s%s\n' % (relative(test.path), test.line, test.name,
                                                   ' [%s]' % test.section if test.section else ''))


def main(arguments):
    strict = STRICT or '-strict' in arguments
    left = '-left' in arguments
    try:
        tests = compiler_tests.all_tests()
        pages = sorted(real for real in site_sources.site_files().values() if real.endswith('.md'))
    except (compiler_tests.TestsError, site_sources.SourcesError) as error:
        sys.stdout.write('error: %s\n' % error)
        return 1
    found = page_markers(pages)
    if '-page' in arguments:
        index = arguments.index('-page')
        if index + 1 >= len(arguments):
            sys.stdout.write('error: -page needs a page\n')
            return 1
        list_page(arguments[index + 1], tests, found)
        return 0
    return 1 if report(tests, found, strict=strict, left=left) else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
