"""MkDocs hook: a page's references to the compiler's tests (CommonLibraries' CompilerDocsPlan.txt, step 2).

A page names a test as `#!case DclStaticAssert`: a case (a clause case or a hand written one) or a test function
(TestCPP65IRMangledNames), as compiler_tests.py reads them.  Each becomes a link to the line on GitHub where the test is
written, so a rule's proof is a click away.  A name that is no test's, or is two tests' (two cases may share a name),
is printed as "<real path>:<line>:<column>: error: ..." and fails the strict build; the page shows the name.  Fenced
code and HTML comments are left alone.

It runs after code_references.py, which places its links by the columns of the page as it was written.
"""
import logging
import os
import re
import sys

from mkdocs.exceptions import PluginError

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import code_references  # noqa: E402
import compiler_tests  # noqa: E402
import site_sources  # noqa: E402
import symbol_table  # noqa: E402

log = logging.getLogger('mkdocs.hooks.case_references')

SPAN = re.compile(r'`#!case ([^`]*)`')
FENCE = re.compile(r'^\s*(```+|~~~+)')
COMMENT = re.compile(r'<!--.*?-->', re.S)


def references(text):
    """A page's references to tests, (line, column, name), outside fenced code and HTML comments."""
    blanked = COMMENT.sub(lambda match: re.sub(r'[^\n]', ' ', match.group(0)), text)
    found = []
    fence = None
    for number, line in enumerate(blanked.split('\n'), 1):
        match = FENCE.match(line)
        if match:
            fence = None if fence and match.group(1)[0] == fence else (fence or match.group(1)[0])
            continue
        if fence:
            continue
        for span in SPAN.finditer(line):
            found.append((number, span.start() + 1, span.group(1).strip()))
    return found


def target(name, names):
    """The test a name means, or the error."""
    tests = names.get(name, [])
    if not tests:
        return None, '%s is no case or test function of the compiler\'s' % name
    if len(tests) > 1:
        return None, '%s names %d tests (%s): give one of them another name' % (
            name, len(tests), ', '.join('%s:%d' % (os.path.relpath(test.path, site_sources.ROOT), test.line) for test in tests))
    return tests[0], None


def put_links(markdown, names, links):
    """The page with each reference that names one test made a link to it."""
    def link(span):
        test, error = target(span.group(1).strip(), names)
        if error:
            return '`%s`' % span.group(1).strip()
        return '[`%s`](%s)' % (test.name, links.url(os.path.relpath(test.path, site_sources.ROOT).replace(os.sep, '/'), test.line))
    lines = markdown.split('\n')
    fence = None
    for index, line in enumerate(lines):
        match = FENCE.match(line)
        if match:
            fence = None if fence and match.group(1)[0] == fence else (fence or match.group(1)[0])
            continue
        if not fence and '#!case' in line:
            lines[index] = SPAN.sub(link, line)
    return '\n'.join(lines)


class State:
    errors = 0
    names = {}
    links = None
    real_of = {}    # site path -> real path


def on_config(config):
    try:
        folders = site_sources.sources(config.extra.get('sources'))
        repositories = symbol_table.repositories(config.extra)
        State.links = code_references.Links(repositories, code_references.branches_of(repositories, folders))
        State.real_of = site_sources.site_files(folders)
        State.names = compiler_tests.by_name(compiler_tests.all_tests(ide_parts=True))
    except (site_sources.SourcesError, symbol_table.SymbolTableError, compiler_tests.TestsError) as error:
        raise PluginError(str(error))
    State.errors = 0
    return config


def on_page_markdown(markdown, page, config, files):
    if '#!case' not in markdown:
        return markdown
    real = State.real_of.get(os.path.normpath(page.file.src_uri), page.file.abs_src_path)
    text = symbol_table.read_text(real) or markdown
    for line, column, name in references(text):
        test, error = target(name, State.names)
        if error:
            sys.stderr.write('%s:%d:%d: error: %s\n' % (real, line, column, error))
            State.errors += 1
    return put_links(markdown, State.names, State.links)


def on_post_build(config):
    if State.errors:
        log.error('%d reference%s to tests name no one test: see the errors above' % (State.errors, '' if State.errors == 1 else 's'))
