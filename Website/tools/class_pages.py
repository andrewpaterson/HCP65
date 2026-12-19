"""The class pages (DocsPlan.txt J): a page for each class a library header's description (Header.md beside Header.h)
describes, at libraries/<library>/classes/<Class>/.  A page is the class's section of the description, its helpers'
sections after it, then its members and its two ring diagrams, made from what hcp65index -classpages finds in the
index (HCP65-IDE's CClassPages).  The symbol table's hcp65index run prints those facts and draws the diagrams too
(symbol_table.py: one index for the table, the class links and the class pages), kept in Website/.classes until a
repository's HEAD, the solutions, hcp65index or the list of descriptions changes.

Each library with class pages has a Classes page too, libraries/<library>/classes/index.md: its described classes in
alphabetical order with their header comments, put last in the library's nav section (DocsPlan.txt J, question 13).
The class pages themselves are not in the nav.

gather_sources.py stages the pages (make), code_references.py resolves their references to code and reports an
error at the description's line (source_place); this hook's on_page_markdown puts the members and the diagrams in.

The checks (J4): a description is its classes' sections, each headed ## [`Class`] naming a class its header declares,
its members' sections ### [`Class::Member`] naming one of the class's members; a section's first sentence is its
class's header comment, one line, white space and reference marks aside.  A member function's section may list the
parameters worth explaining under its text, a bullet each, "- `pCel`: ..."; each must be one of its declaration's
parameters (of one of its overloads), in the declaration's order.  An error fails the build.

Run alone it lists what the descriptions leave out, class by class, the methods most other classes call first:
python3 tools/class_pages.py -left
"""
import html
import logging
import os
import re
import sys

from mkdocs.exceptions import PluginError

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import site_sources  # noqa: E402
import symbol_table  # noqa: E402

log = logging.getLogger('mkdocs.hooks.class_pages')

FOLDER = os.path.join(site_sources.WEBSITE, '.classes')
DIAGRAMS = os.path.join(FOLDER, 'diagrams')
PAGES = os.path.join(FOLDER, 'pages')
FACTS = os.path.join(FOLDER, 'facts.txt')
FONT = 'InterVariable.ttf'
HEADING = re.compile(r'^(#{2,3}) \[`([^`]+)`\][ \t]*$')
PLACEHOLDER = '<!-- class-page %s -->'
PLACEHOLDER_LINE = re.compile(r'^<!-- class-page (\S+) -->$', re.MULTILINE)
REFERENCE = re.compile(r'\[`([^`]*)`\](\([^)]*\))?')
CODE = re.compile(r'`([^`]*)`')
NAME = re.compile(r'[A-Za-z_]\w*')
PARAMETER = re.compile(r'^[-*] `([A-Za-z_]\w*)`:')
ACCESS = ('public', 'protected', 'private')
SIDES = (('out', 'What it derives from, holds and uses'), ('in', 'What derives from, holds and uses it'))


class Class:
    """A class a description describes, as hcp65index -classpages printed it."""

    def __init__(self, key, header, line, description=None, library=None, main=None):
        self.key = key
        self.header = header            # relative to site_sources.ROOT
        self.line = line                # its declaration's, from 1
        self.description = description  # a page's: the .md, relative to site_sources.ROOT
        self.library = library
        self.main = main                # a helper's main class
        self.comment = []
        self.design = None
        self.members = []               # (access, kind, header, line, declaration)
        self.callers = []               # each member's: how many other classes call it, None for a field or a
                                        # house method (Init, Kill, Free, Class, Save, Load, its constructors)

    def member_name(self, declaration, kind):
        """A member's name: a function's is the name before its (, a field's its last name."""
        if kind == 'function':
            names = NAME.findall(declaration.split('(', 1)[0])
        else:
            names = NAME.findall(declaration.split('[', 1)[0].split('=', 1)[0].split(':', 1)[0])
        return names[-1] if names else ''

    def member_names(self):
        return [self.member_name(declaration, kind) for access, kind, header, line, declaration in self.members]

    def parameter_lists(self, name):
        """Each declaration's parameter names of the member function name (its overloads), None for one unnamed."""
        return [parameter_names(declaration) for access, kind, header, line, declaration in self.members
                if kind == 'function' and self.member_name(declaration, kind) == name]


def parameter_names(declaration):
    """A function's declaration's parameters' names, in order, None for one without a name: [] for (void)."""
    inside = declaration.split('(', 1)[1] if '(' in declaration else ''
    depth = 0
    parts = ['']
    for char in inside:
        if char in '(<[':
            depth += 1
        elif char in ')>]':
            if depth == 0 and char == ')':
                break
            depth -= 1
        elif char == ',' and depth == 0:
            parts.append('')
            continue
        parts[-1] += char
    names = []
    for part in parts:
        words = NAME.findall(part.split('=', 1)[0].split('[', 1)[0])
        if not words or words == ['void']:
            continue
        names.append(words[-1] if len(words) > 1 and words[-1] not in TYPE_WORDS else None)
    return names


#The words a parameter's type can end with, so an unnamed parameter's last word isn't taken for its name.
TYPE_WORDS = {'const', 'volatile', 'int', 'char', 'short', 'long', 'unsigned', 'signed', 'float', 'double', 'bool'}


def parameter_errors(found, member, description, lines, start):
    """A member's section's parameter list (bullets "- `pCel`: ..." under its text) checked against its declaration:
    each a parameter, in the declaration's order.  Its errors as (file, line, message)."""
    listed = []
    for number, line in enumerate(lines, start):
        match = PARAMETER.match(line)
        if match:
            listed.append((number, match.group(1)))
    if not listed:
        return []
    lists = found.parameter_lists(member)
    for names in lists:
        if all(name in names for number, name in listed):
            places = [names.index(name) for number, name in listed]
            for (number, name), place, before in zip(listed[1:], places[1:], places):
                if place <= before:
                    return [(description, number, '`%s` comes before `%s` in %s::%s\'s parameters: list them in the '
                             'declaration\'s order' % (name, names[before], found.key, member))]
            return []
    for number, name in listed:
        if not any(name in names for names in lists):
            return [(description, number, '`%s` is no parameter of %s::%s' % (name, found.key, member))]
    return [(description, listed[0][0], 'no declaration of %s::%s has all of %s' % (found.key, member, ', '.join(
        '`%s`' % name for number, name in listed)))]


class Facts:
    """What hcp65index -classpages printed: the classes in order, and the diagrams drawn."""

    def __init__(self):
        self.classes = {}
        self.order = []
        self.diagrams = set()

    def pages(self):
        return [self.classes[key] for key in self.order if self.classes[key].main is None]

    def helpers_of(self, key):
        return [self.classes[other] for other in self.order if self.classes[other].main == key]


def parse(text):
    """hcp65index -classpages' output as Facts; its error lines as (file, line, message)."""
    facts = Facts()
    errors = []
    for line in text.splitlines():
        fields = line.split('\t')
        kind = fields[0]
        if kind == 'page' and len(fields) == 6:
            facts.classes[fields[3]] = Class(fields[3], fields[4], int(fields[5]), description=fields[1], library=fields[2])
            facts.order.append(fields[3])
        elif kind == 'helper' and len(fields) == 5:
            facts.classes[fields[1]] = Class(fields[1], fields[3], int(fields[4]), main=fields[2])
            facts.order.append(fields[1])
        elif kind == 'comment' and len(fields) == 3 and fields[1] in facts.classes:
            facts.classes[fields[1]].comment.append(fields[2])
        elif kind == 'design' and len(fields) == 3 and fields[1] in facts.classes:
            facts.classes[fields[1]].design = fields[2]
        elif kind == 'member' and len(fields) in (7, 8) and fields[1] in facts.classes:
            facts.classes[fields[1]].members.append((fields[2], fields[3], fields[4], int(fields[5]), fields[6]))
            callers = fields[7] if len(fields) == 8 else '0'
            facts.classes[fields[1]].callers.append(int(callers) if callers.isdigit() else None)
        elif kind == 'diagram' and len(fields) == 2:
            facts.diagrams.add(fields[1])
        else:
            match = re.match(r'^(.*):(\d+):\d+: error: (.*)$', line)
            if match:
                errors.append((match.group(1), int(match.group(2)), match.group(3)))
    for key in facts.order:
        found = facts.classes[key]
        if found.main is not None and found.main in facts.classes:
            found.description = facts.classes[found.main].description
            found.library = facts.classes[found.main].library
    return facts, errors


def sections(text):
    """A description's sections: (class, the line its heading is on, from 1, its lines), and the lines before the
    first heading as (None, 1, lines)."""
    found = [[None, 1, []]]
    for number, line in enumerate(text.split('\n'), 1):
        match = HEADING.match(line)
        if match and match.group(1) == '##':
            found.append([match.group(2), number, []])
        found[-1][2].append(line)
    return [tuple(section) for section in found]


def plain(text):
    """Text as its sentence reads: references and code spans as their text, each run of blanks one space."""
    text = REFERENCE.sub(lambda match: match.group(1), text)
    text = CODE.sub(lambda match: match.group(1), text)
    return ' '.join(text.split())


def first_paragraph(lines):
    """A section's first paragraph after its heading (line, text), or (None, '')."""
    start = None
    paragraph = []
    for number, line in enumerate(lines[1:], 1):
        if line.strip():
            if start is None:
                start = number
            if line.lstrip().startswith('#'):
                break
            paragraph.append(line)
        elif start is not None:
            break
    return start, ' '.join(paragraph)


def check(facts, description, text):
    """The description's errors as (file, line, message), its file relative to site_sources.ROOT."""
    errors = []
    declared = {key: found for key, found in facts.classes.items() if found.description == description}
    for key, start, lines in sections(text):
        if key is None:
            for number, line in enumerate(lines, start):
                if line.strip():
                    errors.append((description, number, 'a description is its classes\' sections: this comes before its '
                                   'first ## [`Class`] heading'))
                    break
            continue
        found = declared.get(key)
        if found is None:
            errors.append((description, start, '## [`%s`] names no class %s declares' % (key, header_of(description))))
            continue
        names = found.member_names()
        for number, line in enumerate(lines[1:], start + 1):
            match = HEADING.match(line)
            if match and match.group(1) == '###':
                scope, _, member = match.group(2).rpartition('::')
                member = member.split('(', 1)[0]
                if scope != key or member not in names:
                    errors.append((description, number, '### [`%s`] names no member of %s' % (match.group(2), key)))
                    continue
                end = number - start + 1
                while end < len(lines) and not lines[end].lstrip().startswith('#'):
                    end += 1
                errors.extend(parameter_errors(found, member, description, lines[number - start + 1:end], number + 1))
        if not found.comment:
            errors.append((found.header, found.line, '%s has no header comment: its section\'s first sentence, on one line' % key))
        elif len(found.comment) > 1:
            errors.append((found.header, found.line - len(found.comment),
                           '%s\'s header comment is more than one line: keep its first sentence there and move the rest into %s' % (key, description)))
        else:
            line, paragraph = first_paragraph(lines)
            comment = plain(found.comment[0])
            sentence = plain(paragraph)
            if not (sentence == comment or sentence.startswith(comment + ' ')):
                errors.append((description, start + (line or 0), '%s\'s section doesn\'t start with its header comment, "%s"' % (key, comment)))
    return errors


def header_of(description):
    return os.path.splitext(description)[0] + '.h'


def described(facts, texts):
    """Each class's documented members' names, from the descriptions' ### headings."""
    found = {}
    for description, text in texts.items():
        for key, start, lines in sections(text):
            names = found.setdefault(key, set())
            for line in lines[1:]:
                match = HEADING.match(line)
                if match and match.group(1) == '###':
                    names.add(match.group(2).rpartition('::')[2].split('(', 1)[0])
    return found


def left(facts, texts):
    """What the descriptions leave out, class by class: (class, None) if it has no section, then (class, member) for
    each member without one, the methods other classes call first, most called first, then the rest in access and
    declaration order (DocsPlan.txt J, question 12).  The house's methods are left out."""
    documented = described(facts, texts)
    missing = []
    for key in facts.order:
        found = facts.classes[key]
        if key not in documented:
            missing.append((found, None))
        rows = []
        for index, member in enumerate(found.members):
            callers = found.callers[index] if index < len(found.callers) else 0
            if member[1] == 'function' and callers is None:
                continue
            if found.member_name(member[4], member[1]) in documented.get(key, set()):
                continue
            callers = callers or 0
            rows.append(((0 if callers > 0 else 1, -callers, ACCESS.index(member[0]) if member[0] in ACCESS else 3, index), member))
        missing.extend((found, member) for order, member in sorted(rows, key=lambda row: row[0]))
    return missing


def callers_of(found, member):
    """How many other classes call a member, 0 for a field."""
    index = found.members.index(member)
    return (found.callers[index] if index < len(found.callers) else 0) or 0


def slug(text):
    """MkDocs's anchor for a heading's text (the toc extension's slugify)."""
    text = re.sub(r'[^\w\s-]', '', text).strip().lower()
    return re.sub(r'[-\s]+', '-', text)


def descriptions(folders):
    """Each library's header descriptions, Name.md beside Name.h in the folder of a library whose Docs folder
    extra.sources lists (one inside a Libraries folder), outside its Docs folder."""
    found = []
    for folder, site, branch in folders:
        library = os.path.dirname(folder)
        if os.path.basename(folder) != 'Docs' or os.path.basename(os.path.dirname(library)) != 'Libraries':
            continue
        for directory, directories, names in os.walk(library):
            directories[:] = sorted(name for name in directories if os.path.join(directory, name) != folder)
            for name in sorted(names):
                stem, extension = os.path.splitext(name)
                if extension == '.md' and stem + '.h' in names:
                    found.append(os.path.join(directory, name))
    return found


def fonts_folder(assets):
    for real in assets.values():
        if os.path.basename(real) == FONT:
            return os.path.dirname(real)
    raise site_sources.SourcesError('extra.assets serves no %s: the class pages\' diagrams are measured with it' % FONT)


def load(config_extra, log_info=print):
    """The facts for the descriptions, made by the symbol table's hcp65index run (symbol_table.load), and its
    errors; the diagrams no page has any more are deleted."""
    symbol_table.load(config_extra, log=log_info)
    text = symbol_table.read_text(FACTS) or ''
    facts, errors = parse(text)
    if os.path.isdir(DIAGRAMS):
        for name in os.listdir(DIAGRAMS):
            if name not in facts.diagrams:
                os.remove(os.path.join(DIAGRAMS, name))
    return facts, errors


def page_text(found, facts, texts, ranges):
    """A page's Markdown: its class's section, its helpers', then the placeholder its members and diagrams replace.
    ranges gets (first line of the page, first line of the description, count) for each section copied."""
    lines = ['---', 'title: %s' % found.key, '---']
    for part in [found] + facts.helpers_of(found.key):
        for key, start, section in sections(texts.get(part.description, '')):
            if key == part.key:
                while section and not section[-1].strip():
                    section = section[:-1]
                ranges.append((len(lines) + 1, start, len(section)))
                lines.extend(section)
                lines.append('')
    lines.append(PLACEHOLDER % found.key)
    return '\n'.join(lines) + '\n'


def index_text(library, facts):
    """A library's Classes page (libraries/<library>/classes/index.md): its described classes in alphabetical order,
    each linking to its page (a helper to its section of its main class's page) with its header comment."""
    lines = ['---', 'title: Classes', '---', '', '# Classes', '',
             'The classes this library\'s pages describe, each with its header\'s comment.', '']
    found = [part for key, part in facts.classes.items() if part.library == library]
    for part in sorted(found, key=lambda part: part.key.lower()):
        target = '%s.md' % part.key if part.main is None else '%s.md#%s' % (part.main, slug(part.key))
        comment = ' '.join(line.strip() for line in part.comment if line.strip())
        lines.append('- [%s](%s)%s' % (part.key, target, ': ' + comment if comment else ''))
    return '\n'.join(lines) + '\n'


def add_to_nav(nav, library):
    """The library's Classes page put last in the nav's section that starts with libraries/<library>/index.md;
    False if there is no such section."""
    entry = 'libraries/%s/classes/index.md' % library
    for item in nav or []:
        children = list(item.values())[0] if isinstance(item, dict) and len(item) == 1 else None
        if not isinstance(children, list):
            continue
        if 'libraries/%s/index.md' % library in children:
            if not any(isinstance(child, dict) and entry in child.values() for child in children):
                children.append({'Classes': entry})
            return True
        if add_to_nav(children, library):
            return True
    return False


class State:
    facts = Facts()
    texts = {}          # description (relative to site_sources.ROOT) -> its text
    folders = []        # extra.sources' (real folder, site folder, branch)
    generated = {}      # site path -> the generated page's real path
    ranges = {}         # the generated page's real path -> [(page line, description, description line, count)]
    links = None
    errors = 0


def write_if_changed(path, text):
    if symbol_table.read_text(path) != text:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w', encoding='utf-8') as file:
            file.write(text)


def make(config):
    """The class pages, written to Website/.classes/pages as they change: site path -> real path, for
    gather_sources.py to stage.  Reports the descriptions' errors."""
    import code_references
    folders = site_sources.sources(config.extra.get('sources'))
    State.folders = folders
    repositories = symbol_table.repositories(config.extra)
    State.links = code_references.Links(repositories, code_references.branches_of(repositories, folders))
    pages = descriptions(folders)
    State.generated = {}
    State.ranges = {}
    State.errors = 0
    if not pages:
        State.facts, State.texts = Facts(), {}
        return {}
    try:
        State.facts, errors = load(config.extra, log_info=log.info)
    except symbol_table.SymbolTableError as error:
        raise PluginError(str(error))
    State.texts = {os.path.relpath(page, site_sources.ROOT): symbol_table.read_text(page) or '' for page in pages}
    for description, text in State.texts.items():
        errors.extend(check(State.facts, description, text))
    for path, line, message in errors:
        sys.stderr.write('%s:%d:1: error: %s\n' % (os.path.join(site_sources.ROOT, path), line, message))
        State.errors += 1
    for found in State.facts.pages():
        site = os.path.join('libraries', found.library, 'classes', found.key + '.md')
        real = os.path.join(PAGES, site)
        ranges = []
        write_if_changed(real, page_text(found, State.facts, State.texts, ranges))
        State.generated[site] = real
        State.ranges[real] = [(first, found.description, start, count) for first, start, count in ranges]
    for library in sorted(set(found.library for found in State.facts.pages())):
        site = os.path.join('libraries', library, 'classes', 'index.md')
        real = os.path.join(PAGES, site)
        write_if_changed(real, index_text(library, State.facts))
        State.generated[site] = real
        if not add_to_nav(config.get('nav'), library):
            raise PluginError('the nav has no section starting libraries/%s/index.md for its Classes page' % library)
    return dict(State.generated)


def source_place(real, line):
    """Where a generated page's line came from: (the description's real path, its line), else (real, line)."""
    for first, description, start, count in State.ranges.get(real, []):
        if first <= line < first + count:
            return os.path.join(site_sources.ROOT, description), start + line - first
    return real, line


def members_markdown(found, documented, links):
    """The class's members, public first, each linked to its section if it has one, else to its line."""
    lines = []
    for rank in ACCESS:
        members = [member for member in found.members if member[0] == rank]
        if not members:
            continue
        lines.append('**%s %s**' % (found.key, rank))
        lines.append('')
        for access, kind, header, line, declaration in members:
            name = found.member_name(declaration, kind)
            if name in documented:
                target = '#' + slug('%s::%s' % (found.key, name))
            else:
                target = links.url(header, line) if links else ''
            lines.append('- [`%s`](%s)' % (declaration.replace('`', ''), target))
        lines.append('')
    return lines


def design_link(found, site):
    """The class's design page, as its //Design page: line names it from its header's folder, linked from the page at
    site; None if no extra.sources folder has it."""
    real = os.path.normpath(os.path.join(site_sources.ROOT, os.path.dirname(found.header), found.design))
    for folder, prefix, branch in State.folders:
        if real.startswith(folder + os.sep):
            target = os.path.join(prefix, os.path.relpath(real, folder))
            return os.path.relpath(target, os.path.dirname(site)).replace(os.sep, '/')
    return None


def diagram_html(name):
    svg = symbol_table.read_text(os.path.join(DIAGRAMS, name))
    if svg is None:
        return None
    return '<div class="diagram-frame">%s</div>' % svg


def shared():
    """This module as gather_sources.py and code_references.py import it, whose State make filled: MkDocs loads a
    hook as a module of its own."""
    import class_pages
    return class_pages


def on_page_markdown(markdown, page, config, files):
    return shared().put_generated(markdown, page)


def on_post_build(config):
    return shared().report(config)


def put_generated(markdown, page):
    """The page with its members and diagrams where its placeholder is."""
    match = PLACEHOLDER_LINE.search(markdown)
    if not match or match.group(1) not in State.facts.classes:
        return markdown
    found = State.facts.classes[match.group(1)]
    links = State.links
    documented = described(State.facts, State.texts)
    lines = []
    if not any(key == found.key for text in [State.texts.get(found.description, '')] for key, start, section in sections(text)):
        url = links.url(found.header, found.line) if links else ''
        lines += ['## [`%s`](%s)' % (found.key, url), '']
        lines += [html.escape(' '.join(found.comment)) or 'Not described yet.', '']
    link = design_link(found, page.file.src_uri) if found.design else None
    if link:
        lines += ['Its design is on [%s](%s).' % (os.path.basename(found.design), link), '']
    for part in [found] + State.facts.helpers_of(found.key):
        lines += ['## Members of %s' % part.key, '']
        lines += members_markdown(part, documented.get(part.key, set()), links)
    shown = [(name, title) for name, title in ((found.key + '-' + side + '.svg', title) for side, title in SIDES)
             if name in State.facts.diagrams]
    if shown:
        lines += ['## Diagrams', '']
        for name, title in shown:
            svg = diagram_html(name)
            if svg:
                lines += ['### %s' % title, '', svg, '']
    return markdown[:match.start()] + '\n'.join(lines) + markdown[match.end():]


def report(config):
    if State.errors:
        log.error('%d error%s in the class pages\' descriptions: see the errors above' % (State.errors, '' if State.errors == 1 else 's'))
    return config


def main(arguments):
    if arguments != ['-left']:
        sys.stderr.write('usage: class_pages.py -left\n')
        return 2
    extra = site_sources.read_extra()
    pages = descriptions(site_sources.sources(extra.get('sources')))
    facts, errors = load(extra)
    texts = {os.path.relpath(page, site_sources.ROOT): symbol_table.read_text(page) or '' for page in pages}
    for found, member in left(facts, texts):
        if member is None:
            print('%s:%d: %s has no section in %s' % (found.header, found.line, found.key, found.description))
        else:
            callers = callers_of(found, member)
            print('%s:%d: %s %s %s%s' % (member[2], member[3], found.key, member[0], member[4],
                                         '' if callers == 0 else ' (%d other class%s call%s it)' % (callers, '' if callers == 1 else 'es', 's' if callers == 1 else '')))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
