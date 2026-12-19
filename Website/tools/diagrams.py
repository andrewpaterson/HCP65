"""MkDocs hook: each ```mermaid flowchart is an SVG drawn by our own code, not by mermaid.js (DiagramPlan.txt D, E).

Once a build, hcp65index -diagrams (HCP65-IDE's CPageDiagrams) reads every page with a mermaid block and draws each
flowchart with SupportLib's diagrams, laid out to the site's column and measured with the fonts the site serves, into
Website/.diagrams as diagram-<hash>.svg: the FNV-1a 64 hash of the block's text with every run of blanks made one
space.  The hook then formats each mermaid fence (pymdownx.superfences' custom fence, whose format it replaces) as that
SVG, found by the same hash of the fence's text: Markdown never sees the SVG.  A block hcp65index can't draw, or a
fence with no SVG, is an error that fails the strict build.  A class diagram is checked against the symbol table
(-table Website/.symbols, made by code_references.py's hook before this one): a box naming no class, or a member line
naming no member of its class, is an error; a box the class explorer wouldn't draw around the diagram's subject is
drawn lighter (DiagramPlan.txt F5, F6).

Each SVG goes into the page inline, its colours from the stylesheet (extra.css, .diagram), inside a link GLightbox
opens: data-type="inline" copies the SVG into the lightbox by its id, so a click enlarges a diagram the column
shrinks.  With no .mermaid block on a page, Material doesn't load mermaid.js.
"""
import html
import logging
import os
import re
import subprocess
import sys

from mkdocs.exceptions import PluginError

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import site_sources  # noqa: E402
import symbol_table  # noqa: E402

log = logging.getLogger('mkdocs.hooks.diagrams')

FOLDER = os.path.join(site_sources.WEBSITE, '.diagrams')
SVG_WIDTH = re.compile(r'<svg [^>]*?\bwidth="([0-9.]+em)"')
LIGHTBOX_PADDING = 40       # GLightbox's inline slide's padding, 20px a side (.ginlined-content)
MERMAID_FENCE = re.compile(r'^[ \t]*(```+|~~~+)[ \t]*mermaid\b', re.MULTILINE)
ERROR = re.compile(r'^(.*):(\d+):(\d+): (error|warning): (.*)$')
BLANKS = re.compile(r'[ \t\r\n\f\v]+')
FONT = 'InterVariable.ttf'
FNV_START = 0xCBF29CE484222325
FNV_PRIME = 0x100000001B3


def name_of(source):
    """A fence's diagram's file name without .svg, as CPageDiagrams::GetName makes it."""
    text = BLANKS.sub(' ', source).strip(' ')
    value = FNV_START
    for byte in text.encode('utf-8'):
        value = ((value ^ byte) * FNV_PRIME) & 0xFFFFFFFFFFFFFFFF
    return 'diagram-%016x' % value


def has_diagrams(text):
    return MERMAID_FENCE.search(text) is not None


def fonts_folder(assets):
    """The folder of the fonts the site serves (extra.assets), which the diagrams are measured with."""
    for real in assets.values():
        if os.path.basename(real) == FONT:
            return os.path.dirname(real)
    raise site_sources.SourcesError('extra.assets serves no %s: the diagrams are measured with the fonts the site serves' % FONT)


def messages_of(output):
    """hcp65index -diagrams' error and warning lines as (page, line, kind, message)."""
    messages = []
    for line in output.splitlines():
        match = ERROR.match(line)
        if match:
            messages.append((match.group(1), int(match.group(2)), match.group(4), match.group(5)))
    return messages


def draw(pages, fonts, folder=FOLDER):
    """Runs hcp65index -diagrams over the pages, with the symbol table code_references.py made (its folder, once it has
    the class links): a class diagram's names are checked and its boxes ranked.  Its errors and warnings."""
    executable = symbol_table.program()
    symbol_table.check_program(executable)
    table = ['-table', symbol_table.TABLE_FOLDER] if os.path.exists(symbol_table.TABLE_RELATIONS) else []
    result = subprocess.run([executable, '-diagrams', folder, '-fonts', fonts] + table + ['-pages'] + list(pages),
                            capture_output=True, text=True, encoding='utf-8')
    messages = messages_of(result.stdout)
    if result.returncode != 0 and not any(kind == 'error' for _, _, kind, _ in messages):
        raise symbol_table.SymbolTableError('hcp65index -diagrams failed (%d):\n%s%s' % (result.returncode, result.stdout, result.stderr))
    return messages


def svg_of(source, folder=FOLDER):
    """The fence's drawn SVG, None if there is none."""
    path = os.path.join(folder, name_of(source) + '.svg')
    if not os.path.isfile(path):
        return None
    with open(path, encoding='utf-8') as file:
        return file.read()


def wrap(svg, number):
    """The SVG as it goes into a page: given an id, inside the link GLightbox enlarges it from.  The lightbox shows it
    at its own size (its width attribute, in the page's ems, and the slide's padding), shrunk only to fit the
    screen.  The link has no title, which GLightbox would show as a caption under it."""
    identifier = 'diagram-%d' % number
    svg = svg.replace('<svg ', '<svg id="%s" ' % identifier, 1)
    match = SVG_WIDTH.search(svg)
    width = 'calc(%s + %dpx)' % (match.group(1), LIGHTBOX_PADDING) if match else '95vw'
    return ('<div class="diagram-frame"><a class="glightbox diagram-zoom" data-type="inline" data-width="%s" '
            'data-height="auto" href="#%s" aria-label="Click to enlarge">%s</a></div>' % (width, identifier, svg))


class State:
    errors = 0
    number = 0
    folder = FOLDER


def fence_diagram(source, language, class_name, options, md, **kwargs):
    """superfences' format for a mermaid fence: its SVG."""
    svg = svg_of(source, State.folder)
    if svg is None:
        State.errors += 1
        log.error('A mermaid block has no diagram (%s.svg): hcp65index -diagrams didn\'t draw it' % name_of(source))
        return '<pre class="diagram-missing"><code>%s</code></pre>' % html.escape(source)
    State.number += 1
    return wrap(svg, State.number)


def use_format(config):
    """Makes superfences format mermaid fences as diagrams."""
    fences = config['mdx_configs'].get('pymdownx.superfences', {}).get('custom_fences', [])
    for fence in fences:
        if fence.get('name') == 'mermaid':
            fence['format'] = fence_diagram
            return
    raise PluginError('mkdocs.yml: pymdownx.superfences has no mermaid custom fence for the diagrams')


def on_config(config):
    try:
        folders = site_sources.sources(config.extra.get('sources'))
        fonts = fonts_folder(site_sources.asset_files(config.extra.get('assets')))
        pages = sorted(real for real in site_sources.site_files(folders).values()
                       if real.endswith('.md') and has_diagrams(symbol_table.read_text(real) or ''))
        messages = draw(pages, fonts) if pages else []
    except (site_sources.SourcesError, symbol_table.SymbolTableError) as error:
        raise PluginError(str(error))
    use_format(config)
    State.errors = 0
    for page, line, kind, message in messages:
        sys.stderr.write('%s:%d:1: %s: %s\n' % (page, line, kind, message))
        if kind == 'error':
            State.errors += 1
        else:
            log.warning('%s:%d: %s' % (page, line, message))
    log.info('Drew the mermaid flowcharts of %d pages' % len(pages))
    return config


def on_page_markdown(markdown, page, config, files):
    State.number = 0
    return markdown


def on_post_build(config):
    if State.errors:
        log.error('%d error%s in mermaid blocks: see the errors above' % (State.errors, '' if State.errors == 1 else 's'))
