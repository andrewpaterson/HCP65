"""The class pages (DocsPlan.txt J): a page for each class a library header's description (Header.md beside Header.h)
describes, at libraries/<library>/classes/<Class>/.  A page is laid out as Javadoc's (J8): the class's section of the
description (its text before its members' ### sections), its two ring diagrams under it and the link to its design
page, then its members: summary tables of its fields, constructors and methods (each one's modifiers and type, its name
linking to its detail, and its description's first sentence), a detail for each member: its declaration, its
description (its ### section), its Parameters and Returns and the function it overrides, then the members it
inherits, by the class it inherits them from, the everyday classes' folded into a line.  A member with no section of its own that overrides one shows that one's description,
marked as copied, so the house's methods are described once, on CObject and CBaseObject.  Each helper's section
follows, laid out the same.  All of it is made from what hcp65index -classpages finds in the index (HCP65-IDE's
CClassPages).  The symbol table's hcp65index run prints those facts and draws the diagrams too
(symbol_table.py: one index for the table, the class links and the class pages), kept in Website/.classes until a
repository's HEAD, the solutions, hcp65index or the list of descriptions changes.

Each library with class pages has a Classes page too, libraries/<library>/classes/index.md: its described classes
with their header comments, under a heading for each of their headers' filters in the project, its whole path on one
line, in Solution Explorer's order (Source or Assembly at the top left out), put last in the library's nav section (DocsPlan.txt J,
question 13).  The class pages themselves are not in the nav, which would grow with every class described; on_nav
makes the Classes section each one's parent, so its breadcrumbs lead back through it.

gather_sources.py stages the pages (make), code_references.py resolves their references to code and reports an
error at the description's line (source_place); this hook's on_page_markdown puts the members and the diagrams in.

The checks (J4): a description is its classes' sections, each headed ## [`Class`] naming a class its header declares,
its members' sections ### [`Class::Member`] naming one of the class's members; a section's first sentence is its
class's header comment, one line, white space and reference marks aside.  A member function's section may list the
parameters worth explaining under its text, a bullet each, "- `pCel`: ..."; each must be one of its declaration's
parameters (of one of its overloads), in the declaration's order, and its return as "- Returns: ...", only under a
function that returns something.  A heading may name one overload, ### [`CShape::Init(int)`].  A library mkdocs.yml's
extra.classes_finished names has every class its headers declare described, and every member of each (its own section
or one it inherits): one that isn't fails the build.  An error fails the build.

Run alone it lists what the descriptions leave out, library by library with how much of each is described, then class
by class, the methods most other classes call first:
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
REFERENCE = re.compile(r'\[`([^`]*)`\](\([^)]*\))?')
CODE = re.compile(r'`(?:#!\w+ )?([^`]*)`')       # its text, without the language it may name (#!text memcmp)
NAME = re.compile(r'[A-Za-z_]\w*')
PARAMETER = re.compile(r'^[-*] `([A-Za-z_]\w*)`:')
RETURNS = re.compile(r'^[-*] Returns:\s')
PURE = re.compile(r'=\s*0\s*$')
TABLE = '<!-- class-page-table %s %s -->'
INHERITED = '<!-- class-page-inherited %s -->'
MEMBER_HEADING = re.compile(r'^#### (\[`)?([^`\s]+::[^`]+?)(`\](\([^)]*\))?)?(?:[ \t]*\{ #([\w-]+) \})?[ \t]*$', re.MULTILINE)
CLASS_HEADING = re.compile(r'^## \[`([^`\s]+)`\](?:\([^)]*\))?[ \t]*$', re.MULTILINE)
PAGE_CLASS = re.compile(r'^<!-- class-page (\S+) -->$', re.MULTILINE)
GENERATED_LINE = re.compile(r'^<!-- class-page(-table|-inherited)? (\S+)(?: (\S+))? -->$', re.MULTILINE)
ACCESSES = ('public', 'protected', 'private')
KINDS = (('field', 'Field'), ('constructor', 'Constructor'), ('method', 'Method'))
SENTENCE_END = re.compile(r'(?<=[.!?])\s+(?=[A-Z`\[(])')
ACCESS = ('public', 'protected', 'private')
SIDES = (('out', 'What it derives from, holds and uses'), ('in', 'What derives from, holds and uses it'))


class Class:
    """A class a description describes, as hcp65index -classpages printed it."""

    def __init__(self, key, header, line, description=None, library=None, main=None, base=False):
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
        self.base = base                # a class described classes derive from that isn't described itself
        self.ancestors = []             # the classes it derives from, nearest first
        self.overrides = {}             # a function's line -> [(a class above, the line of the function it overrides)]

    def member_name(self, declaration, kind):
        """A member's name: a function's is the name before its (, a field's its last name."""
        if kind == 'function':
            names = NAME.findall(without_template_arguments(declaration.split('(', 1)[0]))
        else:
            names = NAME.findall(declaration.split('[', 1)[0].split('=', 1)[0].split(':', 1)[0])
        return names[-1] if names else ''

    def member_names(self):
        return [self.member_name(declaration, kind) for access, kind, header, line, declaration in self.members]

    def short_name(self):
        return self.key.rpartition('::')[2]

    def member_kind(self, member):
        """field, constructor (its class's name, not its destructor) or method."""
        access, kind, header, line, declaration = member
        if kind == 'field':
            return 'field'
        if '~' not in declaration.split('(', 1)[0] and self.member_name(declaration, kind) == self.short_name():
            return 'constructor'
        return 'method'

    def find_member(self, line):
        for member in self.members:
            if member[3] == line:
                return member
        return None

    def parameter_lists(self, name):
        """Each declaration's parameter names of the member function name (its overloads), None for one unnamed."""
        return [parameter_names(declaration) for access, kind, header, line, declaration in self.members
                if kind == 'function' and self.member_name(declaration, kind) == name]


def without_template_arguments(text):
    """A function's text before its ( without the template arguments it ends with: a constructor written
    SVec2<M, N>(...) is SVec2's, not N's.  An operator's name may end with > and is left as it is."""
    text = text.rstrip()
    if not text.endswith('>') or re.search(r'\boperator\b', text):
        return text
    depth = 0
    for at in range(len(text) - 1, -1, -1):
        if text[at] == '>':
            depth += 1
        elif text[at] == '<':
            depth -= 1
            if depth == 0:
                return text[:at]
    return text


def split_parameters(declaration):
    """A function's declaration's parameters' texts, as written between its ( and )."""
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
    return parts


def parameter_names(declaration):
    """A function's declaration's parameters' names, in order, None for one without a name: [] for (void)."""
    names = []
    for part in split_parameters(declaration):
        words = NAME.findall(part.split('=', 1)[0].split('[', 1)[0])
        if not words or words == ['void']:
            continue
        names.append(words[-1] if len(words) > 1 and words[-1] not in TYPE_WORDS else None)
    return names


#The words a parameter's type can end with, so an unnamed parameter's last word isn't taken for its name.
TYPE_WORDS = {'const', 'volatile', 'int', 'char', 'short', 'long', 'unsigned', 'signed', 'float', 'double', 'bool'}
#The words before a function's return type that aren't part of it.
SPECIFIERS = {'virtual', 'static', 'inline', 'explicit', 'constexpr', 'friend', 'extern'}


def parameter_types(declaration):
    """A function's declaration's parameters' types, each without its name, default or blanks: as a heading naming an
    overload writes them, ### [`CShape::Init(int)`]."""
    types = []
    for part, name in zip(split_parameters(declaration), parameter_names(declaration) + [None] * 64):
        text = part.split('=', 1)[0]
        if not NAME.findall(text) or NAME.findall(text) == ['void']:
            continue
        if name:
            at = text.rfind(name)
            text = text[:at] + text[at + len(name):]
        types.append(re.sub(r'\s+', '', text))
    return types


def split_declaration(declaration, name, kind):
    """A member's declaration split before its name: (its modifiers and type, its name and what follows)."""
    head = declaration.split('(', 1)[0] if kind == 'function' else declaration
    found = None
    for match in re.finditer(r'\b%s\b' % re.escape(name), head):
        found = match.start()
    if found is None:
        return '', declaration
    if found > 0 and declaration[found - 1] == '~':
        found -= 1
    return declaration[:found].strip(), declaration[found:]


def returns_something(declaration, name):
    """Whether a function's declaration returns a value: its type, without its specifiers, isn't void."""
    before, rest = split_declaration(declaration, name, 'function')
    words = [word for word in before.split() if word not in SPECIFIERS]
    return bool(words) and ' '.join(words) != 'void'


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


def returns_errors(found, heading, member, description, lines, start):
    """A member's section's "- Returns: ..." checked: only under a function that returns something."""
    errors = []
    declarations = [declaration for access, kind, header, line, declaration in found.members
                    if found.member_name(declaration, kind) == member and kind == 'function'
                    and found.member_kind((access, kind, header, line, declaration)) == 'method']
    if '(' in heading:
        types = [re.sub(r'\s+', '', part) for part in heading.split('(', 1)[1].rsplit(')', 1)[0].split(',') if part.strip()]
        declarations = [declaration for declaration in declarations if parameter_types(declaration) == types] or declarations
    for number, line in enumerate(lines, start):
        if RETURNS.match(line) and not any(returns_something(declaration, member) for declaration in declarations):
            errors.append((description, number, '- Returns: under %s::%s, which returns nothing' % (found.key, member)))
    return errors


class Facts:
    """What hcp65index -classpages printed: the classes in order, and the diagrams drawn."""

    def __init__(self):
        self.classes = {}
        self.order = []
        self.diagrams = set()
        self.everyday = {}              # each everyday class a class derives from, to its group (CClassRings)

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
            #A //Facility: line (check_facilities.py's mark) is in the comment block and isn't the header comment.
            if not fields[2].startswith('Facility:'):
                facts.classes[fields[1]].comment.append(fields[2])
        elif kind == 'design' and len(fields) == 3 and fields[1] in facts.classes:
            facts.classes[fields[1]].design = fields[2]
        elif kind == 'member' and len(fields) in (7, 8) and fields[1] in facts.classes:
            facts.classes[fields[1]].members.append((fields[2], fields[3], fields[4], int(fields[5]), fields[6]))
            callers = fields[7] if len(fields) == 8 else '0'
            facts.classes[fields[1]].callers.append(int(callers) if callers.isdigit() else None)
        elif kind == 'override' and len(fields) == 5 and fields[1] in facts.classes:
            facts.classes[fields[1]].overrides.setdefault(int(fields[2]), []).append((fields[3], int(fields[4])))
        elif kind == 'ancestors' and len(fields) >= 3 and fields[1] in facts.classes:
            facts.classes[fields[1]].ancestors = fields[2:]
        elif kind == 'base' and len(fields) == 4:
            facts.classes[fields[1]] = Class(fields[1], fields[2], int(fields[3]), base=True)
        elif kind == 'everyday' and len(fields) == 3:
            facts.everyday[fields[1]] = fields[2]
        elif kind == 'diagram' and len(fields) == 2:
            facts.diagrams.add(fields[1])
        else:
            match = re.match(r'^(.*):(\d+):\d+: error: (.*)$', line)
            if match:
                errors.append((match.group(1), int(match.group(2)), match.group(3)))
    for key in facts.order:
        found = facts.classes[key]
        #A helper's main class may be a helper itself, listed after it: its main is made the one with the page, which
        #lays it out and which links to it name.
        main = found
        seen = set()
        while main.main in facts.classes and main.key not in seen:
            seen.add(main.key)
            main = facts.classes[main.main]
        if main is not found:
            found.main = main.key
            found.description = main.description
            found.library = main.library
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


# The longest header comment a described class may have: the Classes page's table shows it on one line, at the site's
# desktop width, beside a class name up to about 30 characters long.
COMMENT_LIMIT = 80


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
                body = lines[number - start + 1:end]
                errors.extend(parameter_errors(found, member, description, body, number + 1))
                errors.extend(returns_errors(found, match.group(2), member, description, body, number + 1))
        if not found.comment:
            errors.append((found.header, found.line, '%s has no header comment: its section\'s first sentence, on one line' % key))
        elif len(found.comment) > 1:
            errors.append((found.header, found.line - len(found.comment),
                           '%s\'s header comment is more than one line: keep its first sentence there and move the rest into %s' % (key, description)))
        elif len(plain(found.comment[0])) > COMMENT_LIMIT:
            errors.append((found.header, found.line - 1,
                           '%s\'s header comment is longer than %d characters, so it wraps on the Classes page: '
                           'shorten it, and the section\'s first sentence with it' % (key, COMMENT_LIMIT)))
        else:
            line, paragraph = first_paragraph(lines)
            comment = plain(found.comment[0])
            sentence = plain(paragraph)
            if not (sentence == comment or sentence.startswith(comment + ' ')):
                errors.append((description, start + (line or 0), '%s\'s section doesn\'t start with its header comment, "%s"' % (key, comment)))
    return errors


def library_of(path):
    """The library a file is in, as a class page names it (its Libraries folder's child, in lower case), or None."""
    parts = path.replace(os.sep, '/').split('/')
    for index, part in enumerate(parts[:-2]):
        if part == 'Libraries':
            return parts[index + 1].lower()
    return None


def only_declared(name, line):
    """Whether a class's line in a header only names it, so there is nothing to describe: "class CName;", a friend's
    too, or a macro's declaration, "THREAD_NAME(Window);".  The table gives such a line for a class nothing defines."""
    if re.search(r'\b(class|struct|union)\s+%s\s*;' % re.escape(name), line):
        return True
    return not re.search(r'\b%s\b' % re.escape(name), line) and bool(re.match(r'\s*[A-Z][A-Z0-9_]*\(\w+\);', line))


def header_line(path, line):
    """A line of a header the table names, from 1; empty if it isn't there.  A header may be Latin-1."""
    try:
        with open(os.path.join(site_sources.ROOT, path), encoding='utf-8', errors='replace') as file:
            lines = file.read().splitlines()
    except FileNotFoundError:
        return ''
    return lines[line - 1] if 0 < line <= len(lines) else ''


def finished_errors(facts, texts, finished, table):
    """A finished library's (mkdocs.yml's extra.classes_finished) classes without a description, from the symbol
    table's classes its headers declare, and its described classes' members that have no section and inherit none,
    as (file, line, message)."""
    errors = []
    if not finished:
        return errors
    for row in table.splitlines():
        fields = row.split('\t')
        if len(fields) < 4 or fields[1] != 'class' or not fields[2].endswith('.h') or '/Tests/' in fields[2]:
            continue
        if ':' in fields[0] or '<' in fields[0] or '/Docs/' in fields[2] or library_of(fields[2]) not in finished:
            continue
        if ((fields[0] not in facts.classes or facts.classes[fields[0]].base)
                and not only_declared(fields[0], header_line(fields[2], int(fields[3])))):
            errors.append((fields[2], int(fields[3]), '%s has no description, and %s is finished (mkdocs.yml\'s '
                           'extra.classes_finished): describe it in %s.md' % (fields[0], library_of(fields[2]),
                                                                            os.path.splitext(fields[2])[0])))
    missing = [(found, member) for found, member in left(facts, texts) if member is not None and found.library in finished]
    for found, member in missing:
        errors.append((member[2], member[3], '%s::%s isn\'t described, and %s is finished (mkdocs.yml\'s '
                       'extra.classes_finished): give it a ### section in %s' % (
                           found.key, found.member_name(member[4], member[1]), found.library, found.description)))
    return errors


def header_of(description):
    return os.path.splitext(description)[0] + '.h'


def member_sections(lines, start):
    """A class's section split: its own lines (its heading and text before its members' sections), and each member's
    section as (what its heading names, the heading's line, its lines from the heading), blank lines at their ends
    left out."""
    own = []
    found = []
    for number, line in enumerate(lines, start):
        match = HEADING.match(line)
        if match and match.group(1) == '###':
            found.append((match.group(2), number, []))
        (found[-1][2] if found else own).append(line)
    for part in [own] + [lines for heading, number, lines in found]:
        while part and not part[-1].strip():
            part.pop()
    return own, found


def heading_member(heading):
    """What a ### heading names: (its scope, its member's name, its parameters' types or None)."""
    head, bracket, rest = heading.partition('(')
    scope, _, name = head.rpartition('::')
    types = None
    if bracket:
        types = [re.sub(r'\s+', '', part) for part in rest.rsplit(')', 1)[0].split(',') if part.strip()]
    return scope, name, types


class Unit:
    """A member's detail: the members it is about (overloads with no section of their own share one), its section
    (heading, line, lines, description) if it has one, else the section it inherits (class, section)."""

    def __init__(self, kind, name, section):
        self.kind = kind
        self.name = name
        self.members = []
        self.section = section
        self.inherited = None
        self.access = None
        self.suffix = None

    def anchor(self, found):
        #A name's overloads are under one heading in each access, the first's anchor the name's, a later one's
        #the name's and its access's.
        base = slug('%s::%s' % (found.key, self.name))
        return '%s-%s' % (base, self.suffix) if self.suffix else base


class Model:
    """A described class's page parts: its own lines (description, start, lines) and its members' details."""

    def __init__(self, own, units):
        self.own = own
        self.units = units

    def unit_of(self, member):
        for unit in self.units:
            if member in unit.members:
                return unit
        return None


def class_section(found, texts):
    """The class's section in its description: (start, lines), or (None, [])."""
    for key, start, lines in sections(texts.get(found.description, '') if found.description else ''):
        if key == found.key:
            return start, lines
    return None, []


def model_of(found, facts, texts, cache=None):
    """The class's Model, its units in the order their first members are declared; each without a section of its own
    inheriting the nearest overridden function's (DocsPlan.txt J8)."""
    if cache is not None and found.key in cache:
        return cache[found.key]
    start, lines = class_section(found, texts)
    own, found_sections = member_sections(lines, start) if start else ([], [])
    units = []
    by_key = {}
    for member in found.members:
        kind = found.member_kind(member)
        name = found.member_name(member[4], member[1])
        section = None
        for heading, number, section_lines in found_sections:
            scope, member_name, types = heading_member(heading)
            if scope != found.key or member_name != name:
                continue
            if types is not None and member[1] == 'function' and types == parameter_types(member[4]):
                section = (heading, number, section_lines, found.description)
                break
            if types is None and section is None:
                section = (heading, number, section_lines, found.description)
        key = ('section', section[1], member[0]) if section else ('name', kind, name, member[0])
        if key not in by_key:
            by_key[key] = Unit(kind, name, section)
            by_key[key].access = member[0]
            units.append(by_key[key])
        by_key[key].members.append(member)
    for unit in units:
        first = min((ACCESSES.index(other.access) for other in units if other.kind == unit.kind and other.name == unit.name))
        if ACCESSES.index(unit.access) != first:
            unit.suffix = unit.access
    model = Model((found.description, start, own), units)
    if cache is not None:
        cache[found.key] = model
    for unit in units:
        if unit.section is None:
            unit.inherited = inherited_section(found, unit, facts, texts, cache)
    return model


def inherited_section(found, unit, facts, texts, cache):
    """The section of the nearest function a unit's members override that has one: (class, unit there), or None."""
    for member in unit.members:
        for key, line in found.overrides.get(member[3], []):
            above = facts.classes.get(key)
            if above is None or above.base:
                continue
            overridden = above.find_member(line)
            if overridden is None:
                continue
            there = model_of(above, facts, texts, cache).unit_of(overridden)
            if there is not None and there.section is not None:
                return above, there
    return None


def text_of(unit):
    """A unit's description's lines after its heading, its own or the one it inherits, [] for none."""
    if unit.section:
        return unit.section[2][1:]
    if unit.inherited:
        return unit.inherited[1].section[2][1:]
    return []


def first_sentence(lines):
    """The first sentence of a section's text, as it reads (plain), '' if it has none."""
    paragraph = []
    for line in lines:
        if not line.strip():
            if paragraph:
                break
            continue
        if PARAMETER.match(line) or RETURNS.match(line) or line.lstrip().startswith('#'):
            break
        paragraph.append(line)
    text = plain(' '.join(paragraph))
    return SENTENCE_END.split(text, 1)[0] if text else ''


def is_described(unit):
    return unit.section is not None or unit.inherited is not None


def left(facts, texts):
    """What the descriptions leave out, class by class: (class, None) if it has no section, then (class, member) for
    each member that has no section and inherits none, the methods other classes call first, most called first, then
    the rest in access and declaration order (DocsPlan.txt J, question 12; J8: every member)."""
    missing = []
    cache = {}
    for key in facts.order:
        found = facts.classes[key]
        if class_section(found, texts)[0] is None:
            missing.append((found, None))
        rows = []
        model = model_of(found, facts, texts, cache)
        for index, member in enumerate(found.members):
            unit = model.unit_of(member)
            if unit is not None and is_described(unit):
                continue
            callers = (found.callers[index] if index < len(found.callers) else 0) or 0
            rows.append(((0 if callers > 0 else 1, -callers, ACCESS.index(member[0]) if member[0] in ACCESS else 3, index), member))
        missing.extend((found, member) for order, member in sorted(rows, key=lambda row: row[0]))
    return missing


def coverage(facts, texts):
    """Each library's (members described, members), its classes' own and their helpers'."""
    counts = {}
    cache = {}
    for key in facts.order:
        found = facts.classes[key]
        model = model_of(found, facts, texts, cache)
        described_count, total = counts.get(found.library, (0, 0))
        for member in found.members:
            unit = model.unit_of(member)
            described_count += 1 if unit is not None and is_described(unit) else 0
            total += 1
        counts[found.library] = (described_count, total)
    return counts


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


class PageLines:
    """A generated page's lines, each with where it came from: (description, its line) or None for a made one."""

    def __init__(self):
        self.lines = []
        self.places = []

    def add(self, text, place=None):
        self.lines.append(text)
        self.places.append(place)

    def blank(self):
        if self.lines and self.lines[-1].strip():
            self.add('')

    def ranges(self):
        """The copied lines as runs: (first line of the page, description, first line of the description, count)."""
        found = []
        for number, place in enumerate(self.places, 1):
            if place is None:
                continue
            if found and found[-1][1] == place[0] and found[-1][0] + found[-1][3] == number and found[-1][2] + found[-1][3] == place[1]:
                found[-1][3] += 1
            else:
                found.append([number, place[0], place[1], 1])
        return [tuple(run) for run in found]


def add_text(page, lines, description, start):
    """A section's text (its lines after its heading, the first on the description's line start) added to the page,
    its parameters' bullets under Parameters: and its "- Returns: ..." as Returns: (in the same columns, so a reference's
    column stays right)."""
    in_parameters = False
    while lines and not lines[0].strip():
        lines = lines[1:]
        start += 1
    for offset, line in enumerate(lines):
        place = (description, start + offset)
        match = RETURNS.match(line)
        if PARAMETER.match(line):
            if not in_parameters:
                page.blank()
                page.add('_Parameters:_')
                page.add('')
                in_parameters = True
            page.add(line, place)
        elif match:
            page.blank()
            page.add('_Returns:_' + line[len('- Returns:'):], place)
            in_parameters = False
        else:
            if in_parameters and line.strip() and not line[0].isspace():
                in_parameters = False
            page.add(line, place)


def page_of(found, facts):
    """(library, the key of the page) a class is on: a helper's is its main class's."""
    return found.library, found.main or found.key


def page_link(here, found, facts, anchor=None):
    """A link from the page of the class here to the class found's page (its section, for a helper), or to the anchor
    on it."""
    library, key = page_of(found, facts)
    path = '%s.md' % key if library == here.library else '../../%s/classes/%s.md' % (library, key)
    if anchor is None and found.main is not None:
        anchor = slug(found.key)
    return path + ('#' + anchor if anchor else '')


def place_links(facts, texts):
    """Where each described class and member is on the site, by its declaration: (header, line) -> (the class page's
    site path, its anchor there or None for the page's own class), so a reference to it links there, not to GitHub."""
    places = {}
    cache = {}
    for key in facts.order:
        found = facts.classes[key]
        if found.base or not (found.description or found.main):
            continue
        library, page = page_of(found, facts)
        site = 'libraries/%s/classes/%s.md' % (library, page)
        places[(found.header, found.line)] = (site, slug(found.key) if found.main else None)
        model = model_of(found, facts, texts, cache)
        for member in found.members:
            unit = model.unit_of(member)
            if unit:
                places[(member[2], member[3])] = (site, unit.anchor(found))
    return places


def member_link(here, found, member, facts, texts, cache, links):
    """A link to a member's detail on its class's page, or for a base no description describes to its line."""
    if found.base:
        return links.url(member[2], member[3]) if links else ''
    unit = model_of(found, facts, texts, cache).unit_of(member)
    return page_link(here, found, facts, unit.anchor(found) if unit else None)


def overridden_line(here, unit, facts, texts, cache, links):
    """A unit's "Overrides:" or "Specified by:" line, naming the nearest function its members override, or None."""
    for member in unit.members:
        for key, line in here.overrides.get(member[3], []):
            above = facts.classes.get(key)
            overridden = above.find_member(line) if above else None
            if overridden is None:
                continue
            label = 'Specified by' if PURE.search(overridden[4]) else 'Overrides'
            name = above.member_name(overridden[4], overridden[1])
            return '_%s:_ [%s::%s](%s)' % (label, above.key, name, member_link(here, above, overridden, facts, texts, cache, links))
    return None


def add_details(page, found, model, facts, texts, cache, links, part_label):
    """Each kind's details: a heading for each name, all its overloads under it (the user, 2026-12-20), then each of
    its units: its declarations, its text (its own, or the one it inherits, marked), its overridden function."""
    for kind, word in KINDS:
        units = [unit for unit in model.units if unit.kind == kind]
        if not units:
            continue
        page.blank()
        page.add('## %s%s detail' % (part_label, word if not part_label else word.lower()))
        for access in ACCESSES:
            groups = {}
            for unit in units:
                if unit.access == access:
                    groups.setdefault(unit.name, []).append(unit)
            if not groups:
                continue
            page.add('')
            page.add('### %s' % access.capitalize())
            for name, group in groups.items():
                page.add('')
                anchor = ' { #%s }' % group[0].anchor(found) if group[0].suffix else ''
                if len(group) == 1 and group[0].section:
                    heading, number, lines, description = group[0].section
                    page.add('#' + lines[0].rstrip() + anchor, (description, number))
                elif NAME.fullmatch(name) and name != 'operator':
                    page.add('#### [`%s::%s`]%s' % (found.key, name, anchor))     # a reference, as a section's heading is
                else:
                    page.add('#### %s::%s%s' % (found.key, name, anchor))
                for unit in group:
                    add_unit(page, found, unit, kind, facts, texts, cache, links)


def add_unit(page, found, unit, kind, facts, texts, cache, links):
    """A unit under its name's heading: its declarations, its text, its overridden function."""
    page.add('')
    page.add('```cpp')
    for access, member_kind, header, line, declaration in unit.members:
        page.add(declaration + ';')
    page.add('```')
    page.add('')
    if unit.section:
        heading, number, lines, description = unit.section
        add_text(page, lines[1:], description, number + 1)
    elif unit.inherited:
        above, there = unit.inherited
        heading, number, lines, description = there.section
        page.add('_Description copied from [%s::%s](%s):_' % (above.key, there.name, page_link(found, above, facts, there.anchor(above))))
        page.add('')
        add_text(page, lines[1:], description, number + 1)
    else:
        page.add('Not described yet.')
    line = overridden_line(found, unit, facts, texts, cache, links) if kind == 'method' else None
    if line:
        page.blank()
        page.add(line)


def page_text(found, facts, texts, ranges, links=None):
    """A page's Markdown, laid out as Javadoc's (DocsPlan.txt J8): for its class and then each helper, its own text,
    under the class's its diagrams and design page (the placeholder put_generated replaces), its members' summary
    tables and what it inherits (placeholders too), then its members' details.  ranges gets (first line of the page,
    description, first line of the description, count) for each run of lines copied."""
    page = PageLines()
    for line in ['---', 'title: %s' % found.key, '---']:
        page.add(line)
    cache = {}
    for part in [found] + facts.helpers_of(found.key):
        model = model_of(part, facts, texts, cache)
        description, start, own = model.own
        if part is not found:
            page.blank()
        if own:
            for offset, line in enumerate(own):
                page.add(line, (description, start + offset))
        else:
            page.add('## `%s`' % part.key)
            page.add('')
            page.add(' '.join(part.comment) or 'Not described yet.')
        page.add('')
        if part is found:
            page.add(PLACEHOLDER % found.key)
        label = '' if part is found else '%s ' % part.key
        for kind, word in KINDS:
            if any(unit.kind == kind for unit in model.units):
                page.blank()
                page.add('## %s%s summary' % (label, word if not label else word.lower()))
                page.add('')
                page.add(TABLE % (part.key, kind))
        add_details(page, part, model, facts, texts, cache, links, label)
        if part.ancestors:
            page.blank()
            page.add('## %s%s' % (label, 'Inherited members' if not label else 'inherited members'))
            page.add('')
            page.add(INHERITED % part.key)
    ranges.extend(page.ranges())
    return '\n'.join(page.lines) + '\n'


# The filters that hold a project's sources as a whole, left out of a Classes page's headings.
TOP_FILTERS = ('source', 'assembly')


class HeaderFilters:
    """Each header's filter in the project that lists it, from that project's .vcxproj.filters: the project is the
    nearest one at or above the header's folder that has it, its path compared whatever the case, as Visual Studio
    and the IDE do (BaseLib lists FileNames.h as Filenames.h).  A header's filter is its levels, Source or Assembly at
    the top left out; [] for none."""
    def __init__(self, root=None):
        self.root = root or site_sources.ROOT
        self.projects = {}              # a .vcxproj.filters -> {the header's real path: its filter}

    def read(self, path):
        import xml.etree.ElementTree as ElementTree
        found = {}
        try:
            tree = ElementTree.parse(path)
        except (OSError, ElementTree.ParseError):
            return found
        folder = os.path.dirname(path)
        for element in tree.getroot().iter():
            if not element.tag.endswith('}ClInclude') and element.tag != 'ClInclude':
                continue
            include = element.get('Include')
            if not include:
                continue
            levels = []
            for child in element:
                if child.tag.endswith('Filter') and child.text:
                    levels = [level for level in child.text.strip().split('\\') if level]
            real = os.path.normpath(os.path.join(folder, include.replace('\\', '/'))).lower()
            found[real] = levels
        return found

    def __call__(self, header):
        real = os.path.normpath(os.path.join(self.root, header))
        folder = os.path.dirname(real)
        top = os.path.normpath(self.root)
        while True:
            try:
                names = sorted(name for name in os.listdir(folder) if name.endswith('.vcxproj.filters'))
            except OSError:
                names = []
            for name in names:
                path = os.path.join(folder, name)
                if path not in self.projects:
                    self.projects[path] = self.read(path)
                levels = self.projects[path].get(real.lower())
                if levels is not None:
                    if levels and levels[0].lower() in TOP_FILTERS:
                        levels = levels[1:]
                    return levels
            above = os.path.dirname(folder)
            if folder == top or above == folder:
                return []
            folder = above


def index_text(library, facts, filters=None):
    """A library's Classes page (libraries/<library>/classes/index.md): its described classes by their headers'
    filters in the project, as Solution Explorer shows them (DocsPlan.txt J).  A heading for each filter that holds a
    described class's header, its whole path on one line (Text \u2192 Parser), the top Source or Assembly left out,
    with a table of the classes whose headers are directly in it; the filters in it follow.  Filters are in alphabetical
    order whatever the case, and classes by their headers' names, then as their header declares them.  Each class
    links to its page (a helper to its section of its main class's page), with its header comment."""
    filters = filters or HeaderFilters()
    lines = ['---', 'title: Classes', '---', '', '# Classes', '',
             'The classes this library\'s pages describe, under their headers\' filters in the library\'s project as '
             'Solution Explorer shows them, each with its header\'s comment.']
    tree = {'classes': [], 'filters': {}}
    for part in (part for key, part in facts.classes.items() if part.library == library):
        node = tree
        for level in filters(part.header):
            node = node['filters'].setdefault(level, {'classes': [], 'filters': {}})
        node['classes'].append(part)

    def add(node, path):
        if node['classes']:
            if path:
                lines.extend(['', '### %s' % ' \u2192 '.join(path)])
            lines.extend(['', '| Class | Description |', '|---|---|'])
            for part in sorted(node['classes'], key=lambda part: (os.path.basename(part.header).lower(), part.line,
                                                                  part.key.lower())):
                target = '%s.md' % part.key if part.main is None else '%s.md#%s' % (part.main, slug(part.key))
                lines.append('| [%s](%s) | %s |' % (part.key, target, cell(comment_of(part))))
        for name in sorted(node['filters'], key=lambda name: name.lower()):
            add(node['filters'][name], path + [name])

    add(tree, [])
    return '\n'.join(lines) + '\n'


def comment_of(part):
    return ' '.join(line.strip() for line in part.comment if line.strip())


def add_to_nav(nav, library):
    """The library's Classes section put last in the nav's section that starts with libraries/<library>/index.md:
    its index page only, the class pages left out (adopt_class_pages gives them their place in the breadcrumbs);
    False if there is no such section."""
    index = 'libraries/%s/classes/index.md' % library
    entry = {'Classes': [index]}
    for item in nav or []:
        children = list(item.values())[0] if isinstance(item, dict) and len(item) == 1 else None
        if not isinstance(children, list):
            continue
        if 'libraries/%s/index.md' % library in children:
            children[:] = [child for child in children if not (isinstance(child, dict) and 'Classes' in child)]
            children.append(entry)
            return True
        if add_to_nav(children, library):
            return True
    return False


def adopt_class_pages(items, files):
    """Each class page's parent made the Classes section whose index page is in its folder, so the page's breadcrumbs
    and the sidebar's open section lead back through it though it isn't in the nav."""
    for item in items:
        if not item.is_section:
            continue
        index = [child for child in item.children
                 if child.is_page and child.file.src_uri.endswith('/classes/index.md')]
        if item.title == 'Classes' and index:
            folder = index[0].file.src_uri[:-len('index.md')]
            for file in files.documentation_pages():
                if file.src_uri.startswith(folder) and file.page is not None and file.page.parent is None and \
                   file.page is not index[0]:
                    file.page.parent = item
        adopt_class_pages(item.children, files)


class State:
    facts = Facts()
    texts = {}          # description (relative to site_sources.ROOT) -> its text
    folders = []        # extra.sources' (real folder, site folder, branch)
    generated = {}      # site path -> the generated page's real path
    places = {}         # a described class's or member's (header, line) -> (its class page, anchor): place_links
    ranges = {}         # the generated page's real path -> [(page line, description, description line, count)]
    links = None
    libraries = set()   # the libraries with class pages, so with a Classes page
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
    State.libraries = set()
    if not pages:
        State.facts, State.texts = Facts(), {}
        State.places = {}
        return {}
    try:
        State.facts, errors = load(config.extra, log_info=log.info)
    except symbol_table.SymbolTableError as error:
        raise PluginError(str(error))
    State.texts = {os.path.relpath(page, site_sources.ROOT): symbol_table.read_text(page) or '' for page in pages}
    for description, text in State.texts.items():
        errors.extend(check(State.facts, description, text))
    errors.extend(finished_errors(State.facts, State.texts, config.extra.get('classes_finished') or [],
                                  symbol_table.read_text(symbol_table.TABLE) or ''))
    for path, line, message in errors:
        sys.stderr.write('%s:%d:1: error: %s\n' % (os.path.join(site_sources.ROOT, path), line, message))
        State.errors += 1
    State.places = place_links(State.facts, State.texts)
    for found in State.facts.pages():
        site = os.path.join('libraries', found.library, 'classes', found.key + '.md')
        real = os.path.join(PAGES, site)
        ranges = []
        write_if_changed(real, page_text(found, State.facts, State.texts, ranges, State.links))
        State.generated[site] = real
        State.ranges[real] = ranges
    State.libraries = set(found.library for found in State.facts.pages())
    for library in sorted(State.libraries):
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


def cell(text):
    return text.replace('|', '\\|')


def table_markdown(found, kind, facts, texts, cache):
    """A kind's summary table, Javadoc's: each member's modifiers and type, its name linking to its detail with what
    follows its name, and its description's first sentence."""
    model = model_of(found, facts, texts, cache)
    word = dict(KINDS)[kind]
    lines = ['| Modifier and type | %s and description |' % word, '| --- | --- |']
    for unit in model.units:
        if unit.kind != kind:
            continue
        sentence = first_sentence(text_of(unit))
        for member in unit.members:
            access, member_kind, header, line, declaration = member
            before, rest = split_declaration(declaration, unit.name, member_kind)
            modifiers = ' '.join(word for word in [access if access != 'public' else '', before] if word)
            after = rest[len(unit.name) + (1 if rest.startswith('~') else 0):]
            name = rest[:len(rest) - len(after)]
            text = '[`%s`](#%s)' % (cell(name), unit.anchor(found))
            if after.strip():
                text += '`%s`' % cell(after)
            if sentence:
                text += '<br>' + cell(sentence)
            lines.append('| %s | %s |' % ('`%s`' % cell(modifiers) if modifiers else '', text))
    return lines


def counted(number, word):
    return '%d %s%s' % (number, word, '' if number == 1 else 's')


def inherited_markdown(found, facts, texts, cache, links):
    """What the class inherits, by the class it inherits it from, nearest first: the public and protected fields and
    methods no nearer class declares a member of the same name of, each linking to its detail or its line.  The
    everyday classes' (CObject's and CBaseObject's, collections, geometric types) are folded into one line, each class
    with how many it gives, as a page is about what its own class does (DocsPlan.txt J8)."""
    lines = []
    folded = []
    hidden = set(found.member_names())
    for key in found.ancestors:
        above = facts.classes.get(key)
        if above is None:
            continue
        names = {'field': [], 'method': []}
        for member in above.members:
            kind = above.member_kind(member)
            name = above.member_name(member[4], member[1])
            if member[0] in ('public', 'protected') and kind in names and name not in hidden and name not in [found_name for found_name, link in names[kind]]:
                names[kind].append((name, member_link(found, above, member, facts, texts, cache, links)))
        hidden.update(above.member_names())
        target = (links.url(above.header, above.line) if links else '') if above.base else page_link(found, above, facts)
        if key in facts.everyday:
            counts = [counted(len(names[kind]), kind) for kind in ('method', 'field') if names[kind]]
            if counts:
                folded.append('[%s](%s) (%s)' % (above.key, target, ' and '.join(counts)))
            continue
        for kind, word in (('field', 'Fields'), ('method', 'Methods')):
            if names[kind]:
                lines += ['**%s inherited from [%s](%s):** %s' % (word, above.key, target, ', '.join(
                    '[`%s`](%s)' % (name, link) for name, link in names[kind])), '']
    if folded:
        lines += ['**Inherited from everyday classes:** %s' % ', '.join(folded), '']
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


def design_title(found):
    """The title of the class's design page, its first heading; the file's name if it has none."""
    real = os.path.normpath(os.path.join(site_sources.ROOT, os.path.dirname(found.header), found.design))
    try:
        with open(real, encoding='utf-8') as file:
            for line in file:
                if line.startswith('# '):
                    return line[2:].strip()
    except OSError:
        pass
    return os.path.basename(found.design)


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


def on_nav(nav, config, files):
    adopt_class_pages(nav.items, files)
    return nav


def on_page_markdown(markdown, page, config, files):
    error = home_page_error(markdown, page.file.src_uri, shared().State.libraries)
    if error:
        log.error(error)
        shared().State.errors += 1
    return shared().put_generated(markdown, page)


def on_page_context(context, page, config, nav):
    if CLASSES_PAGE.match(page.file.src_uri) and page.toc:
        from mkdocs.structure.toc import TableOfContents
        page.toc = TableOfContents(filter_tree(list(page.toc)))
    return context


CLASSES_PAGE = re.compile(r'libraries/[^/]+/classes/index\.md$')
FILTER_ARROW = '\u2192'


def filter_tree(items):
    """A Classes page's table of contents as a tree of its filters: each heading names its filter's whole path
    (Data \u2192 List \u2192 Minimal), which becomes Data, then List under it, then Minimal under that.  A level links to
    its own heading, or, for a filter with no classes of its own and so no heading, to the first heading under it.
    The page's headings are left as they are."""
    from mkdocs.structure.toc import AnchorLink
    result = []
    for item in items:
        top = AnchorLink(item.title, item.id, item.level)
        nodes = {}
        for heading in flattened(item.children):
            path = [name.strip() for name in heading.title.split(FILTER_ARROW)]
            children = top.children
            for depth in range(len(path)):
                key = tuple(path[:depth + 1])
                node = nodes.get(key)
                if node is None:
                    node = AnchorLink(path[depth], heading.id, top.level + depth + 1)
                    nodes[key] = node
                    children.append(node)
                if depth == len(path) - 1:
                    node.id = heading.id
                children = node.children
        result.append(top)
    return result


def flattened(items):
    """The table of contents' items in the page's order, whatever their nesting."""
    for item in items:
        yield item
        yield from flattened(item.children)


HOME_PAGE = re.compile(r'libraries/([^/]+)/index\.md$')


def home_page_error(markdown, site, libraries):
    """A library's home page that doesn't link to its Classes page, which its Pages table lists last."""
    match = HOME_PAGE.match(site)
    if not match or match.group(1) not in libraries or '](classes/index.md)' in markdown:
        return None
    return '%s doesn\'t link to its Classes page: add a row for it to the page\'s Pages table' % site


def on_post_build(config):
    return shared().report(config)


def put_generated(markdown, page):
    """The page with what its placeholders stand for: under the class's text its diagrams and design page, its summary
    tables and what it inherits."""
    cache = {}
    def replace(match):
        kind, key, which = match.group(1), match.group(2), match.group(3)
        found = State.facts.classes.get(key)
        if found is None:
            return match.group(0)
        if kind == '-table':
            return '\n'.join(table_markdown(found, which, State.facts, State.texts, cache))
        if kind == '-inherited':
            return '\n'.join(inherited_markdown(found, State.facts, State.texts, cache, State.links))
        lines = []
        for name, title in ((found.key + '-' + side + '.svg', title) for side, title in SIDES):
            svg = diagram_html(name) if name in State.facts.diagrams else None
            if svg:
                lines += ['### %s' % title, '', svg, '']
        link = design_link(found, page.file.src_uri) if found.design else None
        if link:
            lines += ['The design for %s can be found in the [%s](%s) documentation.' % (found.short_name(), design_title(found), link), '']
        return '\n'.join(lines)
    if GENERATED_LINE.search(markdown):
        markdown = MEMBER_HEADING.sub(short_heading, markdown)
        markdown = CLASS_HEADING.sub(lambda match: github_heading(match, State.facts, State.links), markdown)
    found = PAGE_CLASS.search(markdown)
    markdown = GENERATED_LINE.sub(replace, markdown)
    return short_own_members(markdown, found.group(1)) if found else markdown


def short_own_members(markdown, key):
    """A class page's links to its own class's members shown by their bare names ([`CBaseMap::SetViewport`](url) shows
    SetViewport, as Javadoc's do); the description keeps the full name, which the references resolve and a rename
    finds.  Another class's members, its bases' included, keep theirs: it says where they are."""
    own = re.compile(r'\[`' + re.escape(key) + r'::([^`(:\s]+(?:\([^`]*\))?)`\]\(')
    return own.sub(lambda match: '[`%s`](' % match.group(1), markdown)


def github_heading(match, facts, links):
    """A class page's heading of a class it describes (its own, a helper's) unlinked, with the page's explicit link
    to its code under it, "GitHub: <file>", the only one to GitHub on the page (DocsPlan.txt J8)."""
    found = facts.classes.get(match.group(1))
    if found is None:
        return match.group(0)
    heading = '## `%s` { #%s }' % (found.key, slug(found.key))
    if not links:
        return heading
    return '%s\n\nGitHub: [`%s`](%s)' % (heading, found.header.split('/', 1)[1], links.url(found.header, found.line))


def short_heading(match):
    """A class page's member heading as its bare name (CBaseMap::Init(int) shows Init, as Javadoc's do), keeping
    the anchor the full name gives (the summary tables' and other pages' links); it doesn't link to the code, the
    class's "GitHub:" line does (github_heading)."""
    opened, full, closed, link, anchor = match.group(1), match.group(2), match.group(3), match.group(4), match.group(5)
    if bool(opened) != bool(closed):
        return match.group(0)
    head = full.partition('(')[0]
    name = head.rpartition('::')[2]
    anchor = anchor or slug(head)
    if opened:
        return '#### `%s` { #%s }' % (name, anchor)
    return '#### %s { #%s }' % (name, anchor)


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
    for library, (count, total) in sorted(coverage(facts, texts).items()):
        print('%s: %d of %d members described (%d%%)' % (library, count, total, 100 * count // total if total else 100))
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
