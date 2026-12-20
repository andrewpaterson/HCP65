"""MkDocs hook: references to code (DocsPlan.txt D2, D3, E1; decisions 8 and 12).

A page names code explicitly, Rust style: [`CTextArea`], [`CTextArea::ReplaceRanges`], [`CShape::Init(int)`],
[`BaseLib/Chars.h`].  Each becomes a link to its line on its repository's branch on GitHub: a symbol's declaration
in its header, a file's top.  A reference that names nothing is an error, and fails the strict build.  A plain code
span that names a symbol declared in a header, `CTextArea`, is a warning: it could be a reference.  Made-up names
(`CTank`), code (`x = 1`), names of one or two letters, functions only a .cpp file declares (each program's `main`),
keywords (`__cdecl`, `restrict`, though BaseLib's Define.h #defines them) and spans in another language (`#!asm lda`,
`#!text abs`) are left alone, as is everything in fenced code blocks and HTML comments.

What each span is, is decided by hcp65index -resolve (IndexLib's CReferenceResolver, which the IDE uses too) for
every page at once when the build starts (symbol_table.py); this hook puts the links in and prints the problems as
"<real path>:<line>:<column>: error|warning: ..." lines, which the IDE's Build pane opens.  The repositories, their
GitHub URLs and the solutions indexed are in mkdocs.yml's extra; each repository's branch is its extra.sources
entries'.
"""
import logging
import os
import posixpath
import sys
import urllib.parse

from mkdocs.exceptions import PluginError

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import site_sources  # noqa: E402
import symbol_table  # noqa: E402
import class_pages  # noqa: E402

log = logging.getLogger('mkdocs.hooks.code_references')


class Links:
    """Where on GitHub a repository's file is."""

    def __init__(self, repositories, branches):
        self.repositories = repositories    # folder -> GitHub URL
        self.branches = branches            # folder -> branch

    def url(self, path, line=None):
        repository, inside = path.split('/', 1)
        url = '%s/blob/%s/%s' % (self.repositories[repository], self.branches[repository], urllib.parse.quote(inside))
        return url + ('#L%d' % line if line else '')


def branches_of(repositories, folders):
    """Each repository's branch, from the extra.sources entries of its folders."""
    branches = {}
    for folder, site, branch in folders:
        repository = os.path.relpath(folder, site_sources.ROOT).split(os.sep)[0]
        if branches.setdefault(repository, branch) != branch:
            raise PluginError('extra.sources: %s has folders on two branches, %s and %s' % (repository, branches[repository], branch))
    missing = sorted(set(repositories) - set(branches))
    if missing:
        raise PluginError('extra.repositories: no extra.sources folder of %s says its branch' % ', '.join(missing))
    return branches


def put_links(markdown, results, offset, links, page=None, places=None, class_page=False):
    """The page with a link after each resolved reference.  results are hcp65index's for the page's file, whose
    lines are offset more than markdown's (the front matter MkDocs took off); their columns are bytes.  A reference
    to a class or member with a class page links there (places, class_pages.place_links; page is this page's site
    path), any other to its line on GitHub; so does one in a class page's heading, which class_pages turns into the page's
    "GitHub:" line (a class's heading) or leaves unlinked (a member's)."""
    lines = markdown.split('\n')
    by_line = {}
    for result in results:
        if result.kind == 'link':
            by_line.setdefault(result.line - 1 - offset, []).append(result)
    for index, found in by_line.items():
        if not 0 <= index < len(lines):
            continue        # the page changed after hcp65index read it (its links are made on the next build)
        line = lines[index]
        encoded = line.encode('utf-8')
        for result in sorted(found, key=lambda result: result.end, reverse=True):
            end = len(encoded[:result.end].decode('utf-8', errors='ignore'))
            url = target_url(result, links, page, places, class_page and line.startswith('#'))
            line = line[:end] + '(' + url + ')' + line[end:]
        lines[index] = line
    return '\n'.join(lines)


def target_url(result, links, page, places, heading):
    """Where a resolved reference links: its class page, else GitHub."""
    place = (places or {}).get((result.file, result.target)) if page and not heading else None
    if place is None:
        return links.url(result.file, result.target)
    site, anchor = place
    path = '' if site == page else posixpath.relpath(site, posixpath.dirname(page))
    if not path and not anchor:
        anchor = class_pages.slug(site.rsplit('/', 1)[1][:-3])
    return path + ('#' + anchor if anchor else '')


class State:
    links = None
    results = {}        # real path -> hcp65index's results
    real_of = {}        # site path -> real path
    errors = 0
    reported = set()    # (path, line, column, message) printed: a description a class page copies is checked once


def on_config(config):
    try:
        folders = site_sources.sources(config.extra.get('sources'))
        repositories = symbol_table.repositories(config.extra)
        State.links = Links(repositories, branches_of(repositories, folders))
        symbol_table.load(config.extra, log=log.info)
        State.real_of = site_sources.site_files(folders)
        State.real_of.update(class_pages.State.generated)
        State.results = symbol_table.resolve(sorted(real for real in State.real_of.values() if real.endswith('.md')))
    except (site_sources.SourcesError, symbol_table.SymbolTableError) as error:
        raise PluginError(str(error))
    State.errors = 0
    State.reported = set()
    return config


def on_page_markdown(markdown, page, config, files):
    real = State.real_of.get(os.path.normpath(page.file.src_uri), page.file.abs_src_path)
    results = State.results.get(real, [])
    text = symbol_table.read_text(real) or ''
    start = text.find(markdown)
    offset = text.count('\n', 0, start) if start > 0 else 0       # the front matter MkDocs took off
    for result in results:
        if result.kind != 'link':
            path, line = class_pages.source_place(real, result.line)
            if (path, line, result.column, result.message) in State.reported:
                continue
            State.reported.add((path, line, result.column, result.message))
            sys.stderr.write('%s:%d:%d: %s: %s\n' % (path, line, result.column, result.kind, result.message))
            if result.kind == 'error':
                State.errors += 1
    page_path = page.file.src_uri.replace(os.sep, '/')
    return put_links(markdown, results, offset, links=State.links, page=page_path, places=class_pages.State.places,
                     class_page=page_path in class_pages.State.generated)


def on_post_build(config):
    if State.errors:
        log.error('%d reference%s to code name nothing: see the errors above' % (State.errors, '' if State.errors == 1 else 's'))
