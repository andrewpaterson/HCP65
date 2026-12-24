#!/usr/bin/env python3
"""Every class marked as a facility for others' use has a row on the facilities page, in the section its mark names
(CommonLibraries' ExistingFacilitiesPlan.txt, step 2).

The facilities page (CommonLibraries/Libraries/BaseLib/Docs/libraries/facilities.md) is read before something is
written that might already exist.  It has no library of its own to keep it current, so a class says in its header
that it is there for other code to use, and which of the page's sections it belongs in:

    //Facility: Memory kept from use to use
    class CScratchPad

The mark is a line of the comment block directly above the class (the template line, if any, goes between them as it
does in the code).  The class has its row when the page names it as a reference to code, [`CScratchPad`], under the
## heading the mark names (letters' case aside).  A class named on the page with no mark is not an error: the page
may name what isn't marked yet.

The headers are the tracked .h files of mkdocs.yml's extra.repositories.

    check_facilities.py        the marked classes with no row, or a row in another section

Problems are printed as "<file>:<line>:<column>: error: ..." lines, which the IDE's Build pane opens; it exits 1 if
there are any.
"""
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import site_sources  # noqa: E402

PAGE = os.path.join(site_sources.ROOT, 'CommonLibraries', 'Libraries', 'BaseLib', 'Docs', 'libraries', 'facilities.md')

DECLARATION = re.compile(r'^(template\s*<[^>]*>\s*)?class\s+(C\w+)[^;{\n]*(?=\{|$)', re.M)
MARK = re.compile(r'^\s*//\s*Facility:\s*(.*?)\s*$')
COMMENT = re.compile(r'^\s*//')
HEADING = re.compile(r'^##\s+(.*?)\s*$')
REFERENCE = re.compile(r'\[`(C\w+)`\]')


def marked_classes(text):
    """The (class, line, section) of every class with a body whose comment block directly above it has a Facility
    line; section is what the mark says ('' if it says nothing)."""
    lines = text.split('\n')
    found = []
    for match in DECLARATION.finditer(text):
        if not text[match.end():].lstrip().startswith('{'):
            continue
        first = text.count('\n', 0, match.start())
        index = first - 1
        while index >= 0 and COMMENT.match(lines[index]):
            mark = MARK.match(lines[index])
            if mark:
                found.append((match.group(2), text.count('\n', 0, match.start(2)) + 1, mark.group(1)))
                break
            index -= 1
    return found


def page_sections(text):
    """The page's ## headings (as written) and, by class, the headings whose sections name it as a reference."""
    headings = []
    named = {}
    heading = ''
    for line in text.split('\n'):
        match = HEADING.match(line)
        if match:
            heading = match.group(1)
            headings.append(heading)
            continue
        for found in REFERENCE.findall(line):
            named.setdefault(found, [])
            if heading not in named[found]:
                named[found].append(heading)
    return headings, named


def problems(classes, headings, named, page):
    """An error line for each marked class with no row, a mark naming no section, or a row in another section.
    classes are (class, header path, line, section)."""
    lines = []
    known = {heading.lower(): heading for heading in headings}
    for found, path, line, section in classes:
        heading = known.get(section.lower())
        if heading is None:
            lines.append('%s:%d:1: error: %s is marked as a facility of "%s", which is no section of the facilities '
                         'page (%s): its sections are %s' % (path, line, found, section, page, ', '.join(headings)))
        elif found not in named:
            lines.append('%s:%d:1: error: the facility %s has no row on the facilities page (%s), in its section %s'
                         % (path, line, found, page, heading))
        elif heading not in named[found]:
            lines.append('%s:%d:1: error: the facility %s is marked for the section %s of the facilities page (%s), '
                         'but its row is in %s' % (path, line, found, heading, page, ', '.join(named[found])))
    return lines


def headers(repositories):
    """The full path of every tracked .h file of the repositories (folders under site_sources.ROOT)."""
    paths = []
    for repository in repositories:
        folder = os.path.join(site_sources.ROOT, repository)
        listed = subprocess.run(['git', '-C', folder, 'ls-files', '-z', '--', '*.h'], capture_output=True,
                                check=True).stdout.decode('utf-8')
        paths.extend(os.path.join(folder, name) for name in listed.split('\0') if name)
    return sorted(paths)


def facility_classes(paths):
    """The (class, header path, line, section) of every marked class in the headers."""
    classes = []
    for path in paths:
        with open(path, encoding='latin-1') as file:
            text = file.read()
        if 'Facility:' not in text:
            continue
        for found, line, section in marked_classes(text):
            classes.append((found, path, line, section))
    return classes


def main(arguments):
    try:
        with open(PAGE, encoding='utf-8') as file:
            headings, named = page_sections(file.read())
        repositories = site_sources.read_extra().get('repositories') or {}
        classes = facility_classes(headers(repositories))
    except (OSError, subprocess.CalledProcessError) as error:
        sys.stdout.write('error: %s\n' % error)
        return 1
    lines = problems(classes, headings, named, PAGE)
    for line in lines:
        sys.stdout.write(line + '\n')
    sys.stdout.write('%d classes marked as facilities, %d with no row in their section of the facilities page\n'
                     % (len(classes), len(lines)))
    return 1 if lines else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
