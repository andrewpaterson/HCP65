"""The symbol table references to code resolve against, and the program that resolves them (DocsPlan.txt D, E1).

mkdocs.yml lists the solutions to index and the repositories to link to:

    extra:
      repositories:                 # each repository's folder (beside HCP65) and where it is on GitHub
        HCP65: https://github.com/andrewpaterson/HCP65
      solutions:                    # indexed together by hcp65index
        - HCP65/Kernal/HCP65Kernal.sln

hcp65index (HCP65-IDE/HCP65Index) indexes the solutions as the IDE does and writes one line a symbol: its key
("CShape::Init(int)"), kind, file (relative to the folder holding the repositories) and line.  The same run writes
every link between the classes (-relations: class lines, then link lines with their kinds and counts) to
relations.txt beside it, which ranks the boxes of a page's class diagram (DiagramPlan.txt F5), and the class pages'
facts and diagrams (class_pages.py), so the solutions are indexed once.  The table, and the
list of the repositories' tracked files a reference can name, are kept in Website/.symbols and made again only when
one of the repositories' HEAD, the solution list or the program changes.  The program is $HCP65INDEX, or
build/HCP65IDERelease/hcp65index beside the repositories.

What a reference names is decided by hcp65index -resolve, which reads the pages and the table: the same C++
(IndexLib's CReferenceResolver) the IDE resolves them with, so the two can't disagree.
"""
import collections
import hashlib
import os
import subprocess
import tempfile

import site_sources

TABLE_FOLDER = os.path.join(site_sources.WEBSITE, '.symbols')
TABLE = os.path.join(TABLE_FOLDER, 'symbols.txt')
TABLE_FILES = os.path.join(TABLE_FOLDER, 'files.txt')
TABLE_RELATIONS = os.path.join(TABLE_FOLDER, 'relations.txt')
TABLE_STATE = os.path.join(TABLE_FOLDER, 'symbols.state')
PROGRESS_EVERY = 25     # of hcp65index -progress' lines, one is logged

# What hcp65index -resolve says of a page's span; line and column are 1 based, end is the byte after a reference's
# ']' (where its link goes), file is relative to the folder holding the repositories, target 0 for a file.
Result = collections.namedtuple('Result', 'line column kind end file target message')


class SymbolTableError(Exception):
    pass


def program():
    """The hcp65index program, which may not have been built."""
    explicit = os.environ.get('HCP65INDEX')
    if explicit:
        return explicit
    name = 'hcp65index.exe' if os.name == 'nt' else 'hcp65index'
    return os.path.join(site_sources.ROOT, 'build', 'HCP65IDERelease', name)


def repositories(config_extra):
    """Each repository's folder (relative to the folder holding them) to its GitHub URL."""
    entries = config_extra.get('repositories')
    if not isinstance(entries, dict) or not entries:
        raise SymbolTableError('mkdocs.yml has no extra.repositories: the references to code have nothing to link to')
    for folder in entries:
        if not os.path.isdir(os.path.join(site_sources.ROOT, folder, '.git')):
            raise SymbolTableError('extra.repositories: %s is not a git repository beside HCP65' % folder)
    return {folder: url.rstrip('/') for folder, url in entries.items()}


def solutions(config_extra):
    """The solutions to index, as full paths."""
    entries = config_extra.get('solutions')
    if not isinstance(entries, list) or not entries:
        raise SymbolTableError('mkdocs.yml has no extra.solutions: nothing to index for the references to code')
    result = []
    for entry in entries:
        path = os.path.normpath(os.path.join(site_sources.ROOT, entry))
        if not os.path.isfile(path):
            raise SymbolTableError('extra.solutions: %s is not a file' % path)
        result.append(path)
    return result


def git(folder, *arguments):
    return subprocess.run(['git', '-C', folder] + list(arguments), check=True, capture_output=True, text=True).stdout


def tracked_files(repository_folders):
    files = []
    for folder in sorted(repository_folders):
        listed = git(os.path.join(site_sources.ROOT, folder), 'ls-files', '-z')
        files.extend(folder + '/' + name for name in listed.split('\0') if name)
    return files


def state(repository_folders, solution_paths, executable):
    """What the table was made from: when it changes the table is made again."""
    lines = ['%s %s' % (folder, git(os.path.join(site_sources.ROOT, folder), 'rev-parse', 'HEAD').strip())
             for folder in sorted(repository_folders)]
    lines += ['solution %s' % os.path.relpath(path, site_sources.ROOT) for path in solution_paths]
    if os.path.isfile(executable):
        with open(executable, 'rb') as file:
            lines.append('program %s' % hashlib.sha1(file.read()).hexdigest())
    return '\n'.join(lines) + '\n'


def read_text(path):
    try:
        with open(path, encoding='utf-8') as file:
            return file.read()
    except FileNotFoundError:
        return None


def check_program(executable):
    if not os.path.isfile(executable):
        raise SymbolTableError(
            '%s is not built: the references to code need it.  Build it with\n'
            '  cmake -S HCP65-IDE/HCP65IDE -B build/HCP65IDERelease -DCMAKE_BUILD_TYPE=Release\n'
            '  cmake --build build/HCP65IDERelease --target hcp65index\n'
            'from the folder holding the repositories, or set HCP65INDEX to where it is.' % executable)


def run_with_progress(arguments, log):
    """Runs hcp65index -progress, logging every PROGRESS_EVERY'th unit it says it has indexed, and the last, as it
    goes.  Returns its exit code, its stdout and the rest of its stderr.  stdout goes to a file, so a full pipe can't
    stop it while its stderr is read."""
    others = []
    with tempfile.TemporaryFile(mode='w+', encoding='utf-8', errors='replace') as output:
        process = subprocess.Popen(arguments, stdout=output, stderr=subprocess.PIPE, text=True, errors='replace')
        for line in process.stderr:
            line = line.rstrip('\n')
            if line.startswith('hcp65index: indexed '):
                counts = line[len('hcp65index: indexed '):].split(':', 1)[0].split(' of ')
                if len(counts) == 2 and (int(counts[0]) % PROGRESS_EVERY == 0 or counts[0] == counts[1]):
                    log(line)
            elif line.startswith('hcp65index: ') and ' thread' in line:
                log(line)  # how many threads the memory available holds
            else:
                others.append(line + '\n')
        returncode = process.wait()
        output.seek(0)
        stdout = output.read()
    return returncode, stdout, ''.join(others)


def class_pages_of(config_extra):
    """The descriptions the class pages are made from and the fonts their diagrams are measured with."""
    import class_pages
    pages = class_pages.descriptions(site_sources.sources(config_extra.get('sources')))
    fonts = class_pages.fonts_folder(site_sources.asset_files(config_extra.get('assets'))) if pages else None
    return pages, fonts


def split_output(stdout):
    """hcp65index -out -relations -classpages' stdout split: its summary lines, the class links (class and link
    lines) and the rest, the class pages' facts and their descriptions' errors."""
    summary, relations, facts = [], [], []
    for line in stdout.splitlines():
        if line.startswith('hcp65index'):
            summary.append(line)
        elif line.startswith(('class\t', 'link\t')):
            relations.append(line)
        else:
            facts.append(line)
    return summary, relations, facts


def make(solution_paths, repository_folders, executable, log, pages=(), fonts=None):
    """Runs hcp65index into the table folder, and lists the files a reference can name beside it.  The same run
    writes the class links (relations.txt) and, for the descriptions pages, the class pages' facts and diagrams
    (class_pages.FACTS, DIAGRAMS).  False if a description is wrong (its errors are in the facts)."""
    import class_pages
    check_program(executable)
    os.makedirs(TABLE_FOLDER, exist_ok=True)
    arguments = [executable, '-root', site_sources.ROOT, '-out', TABLE, '-relations', '-progress']
    if pages:
        os.makedirs(class_pages.DIAGRAMS, exist_ok=True)
        arguments += ['-classpages', class_pages.DIAGRAMS, '-fonts', fonts]
    arguments += solution_paths
    if pages:
        arguments += ['-pages'] + list(pages)
    log('Indexing %d solutions for the references to code%s (hcp65index, about two minutes)...' %
        (len(solution_paths), ' and %d class page descriptions' % len(pages) if pages else ''))
    returncode, stdout, stderr = run_with_progress(arguments, log)
    summary, relations, facts = split_output(stdout)
    described = pages and any(': error: ' in line for line in facts)
    if returncode != 0 and not described:
        raise SymbolTableError('hcp65index failed (%d):\n%s%s' % (returncode, '\n'.join(summary), stderr))
    for line in summary:
        log(line)
    with open(TABLE_RELATIONS, 'w', encoding='utf-8') as file:
        file.write(''.join(line + '\n' for line in relations))
    with open(TABLE_FILES, 'w', encoding='utf-8') as file:
        file.write(''.join(name + '\n' for name in tracked_files(repository_folders)))
    os.makedirs(class_pages.FOLDER, exist_ok=True)
    with open(class_pages.FACTS, 'w', encoding='utf-8') as file:
        file.write(''.join(line + '\n' for line in facts))
    return returncode == 0


def load(config_extra, log=print, remake=False):
    """Makes the table, the class links and the class pages' facts for mkdocs.yml's extra if what they are made
    from changed (or remake): a repository's HEAD, the solutions, hcp65index or the descriptions listed."""
    import class_pages
    repository_folders = repositories(config_extra)
    solution_paths = solutions(config_extra)
    executable = program()
    pages, fonts = class_pages_of(config_extra)
    now = state(repository_folders, solution_paths, executable) + ''.join(
        'description %s\n' % os.path.relpath(page, site_sources.ROOT) for page in pages)
    if (remake or read_text(TABLE_STATE) != now or read_text(TABLE) is None or read_text(TABLE_FILES) is None or
            not os.path.isfile(TABLE_RELATIONS) or read_text(class_pages.FACTS) is None):
        if os.path.exists(TABLE_STATE):
            os.remove(TABLE_STATE)
        if make(solution_paths, repository_folders, executable, log, pages, fonts):
            with open(TABLE_STATE, 'w', encoding='utf-8') as file:
                file.write(now)


def resolve(pages):
    """Each page's references and the plain spans that could be references (hcp65index -resolve), by its path."""
    executable = program()
    check_program(executable)
    result = subprocess.run([executable, '-resolve', TABLE, '-files', TABLE_FILES] + list(pages),
                            capture_output=True, text=True, encoding='utf-8')
    if result.returncode != 0:
        raise SymbolTableError('hcp65index -resolve failed (%d):\n%s' % (result.returncode, result.stderr))
    results = {page: [] for page in pages}
    for line in result.stdout.splitlines():
        fields = line.split('\t')
        if len(fields) >= 7 and fields[3] == 'link':
            results[fields[0]].append(Result(int(fields[1]), int(fields[2]), 'link', int(fields[4]), fields[5],
                                             int(fields[6]), None))
        elif len(fields) >= 5 and fields[3] in ('error', 'warning'):
            results[fields[0]].append(Result(int(fields[1]), int(fields[2]), fields[3], None, None, None,
                                             '\t'.join(fields[4:])))
        else:
            raise SymbolTableError('hcp65index -resolve wrote a line it shouldn\'t: %r' % line)
    return results


if __name__ == '__main__':
    # web.py index: the symbol table made again now.
    try:
        load(site_sources.read_extra(), remake=True)
    except SymbolTableError as error:
        raise SystemExit('error: %s' % error)
