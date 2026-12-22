#!/usr/bin/env python3
"""Build the website (Website/) into Website/site/ and serve it.  Paths below are from Website/.

    web.py             build, then serve site/ as plain static files (as the web server will)
    web.py live        serve with live reload while editing the pages
    web.py build       build only (Website.vcxproj's build)
    web.py rebuild     clean, then build
    web.py clean       remove site/ and .staging/ (not .symbols/: the symbol table is still right)
    web.py index       make the symbol table for the references to code again now (it is made again by itself
                       when a repository's HEAD changes; see tools/symbol_table.py)

    --ide-images       make every picture of the IDE again (HCP65-IDE's Checks/IDEImages.py).  Without it only the
                       pictures that are missing are made, and those there are kept.
    --port N           the port to serve on, for serve and live (else $PORT, else 8000)

A build runs the generators, then the checks, then a strict MkDocs build of the pages gathered from the folders
mkdocs.yml's extra.sources maps (tools/gather_sources.py).  The checks print problems as "<file>:<line>:1: error:"
lines, which the IDE's Build pane opens.  References to code ([`CTextArea`]) need hcp65index (HCP65-IDE's
HCP65Index, built in ../../build/HCP65IDERelease, or $HCP65INDEX) and are checked by the build itself
(tools/code_references.py); every command but clean builds hcp65index there first, so the site never runs one older
than its source (skipped with $HCP65INDEX, or before that build folder is configured).  The memory map and registers are checked against the address decode board, simulated
by LogiCim (built in ../../build/LogiCimRelease, or $LOGICIM; tools/check_decode.py).  The pictures of the IDE are
drawn by HCP65IDERef (built in ../../build/HCP65IDERelease, or $HCP65_IDE_REF).  CommonLibraries' Tests/CheckAlone.py
checks that nothing CommonLibraries builds natively needs HCP65.
"""
import argparse
import os
import shutil
import subprocess
import sys

WEBSITE = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'Website')
ROOT = os.path.abspath(os.path.join(WEBSITE, '..', '..'))
IDE_IMAGES = os.path.join(ROOT, 'HCP65-IDE', 'HCP65IDE', 'Checks', 'IDEImages.py')
IDE_BUILD = os.path.join(ROOT, 'build', 'HCP65IDERelease')
PACKAGES = ['mkdocs-material', 'mkdocs-glightbox', 'mkdocs-table-reader-plugin', 'openpyxl']

# The checks, in the order they run; the first that fails stops the build.
CHECKS = [
    ['tools/test_instruction_tables.py', '-q'],
    ['tools/check_project_items.py'],
    ['tools/check_files.py'],
    ['tools/test_check_files.py', '-q'],
    ['tools/test_site_sources.py', '-q'],
    ['../../CommonLibraries/Tests/CheckAlone.py'],
    ['tools/test_device_tables.py', '-q'],
    ['tools/test_kicad_references.py', '-q'],
    ['tools/check_decode.py'],
    ['tools/test_check_decode.py', '-q'],
    ['tools/test_code_references.py', '-q'],
    ['tools/test_code_examples.py', '-q'],
    ['tools/test_diagrams.py', '-q'],
    ['tools/test_class_pages.py', '-q'],
    ['tools/check_test_coverage.py'],
    ['tools/test_check_test_coverage.py', '-q'],
    ['tools/check_collections.py'],
    ['tools/test_check_collections.py', '-q'],
    ['tools/check_facilities.py'],
    ['tools/test_check_facilities.py', '-q'],
    ['tools/test_case_references.py', '-q'],
    ['tools/inspection_table.py', '--check'],
    ['tools/test_inspection_table.py', '-q'],
]


class Failed(Exception):
    """A command failed: web.py exits with its code."""

    def __init__(self, code):
        super().__init__(code)
        self.code = code


def venv(program):
    """A program in the venv, .venv/bin on Linux, .venv/Scripts on Windows."""
    if os.name == 'nt':
        return os.path.join('.venv', 'Scripts', program + '.exe')
    return os.path.join('.venv', 'bin', program)


def run(command, quiet=False):
    """Runs command in Website/; a failure stops web.py with its code.  quiet throws its output away, not its
    errors."""
    result = subprocess.run(command, stdout=subprocess.DEVNULL if quiet else None)
    if result.returncode != 0:
        raise Failed(result.returncode)


def python(*arguments, quiet=False):
    run([venv('python')] + list(arguments), quiet)


def make_venv():
    if not os.access(venv('mkdocs'), os.X_OK):
        print('Creating the Python venv...', flush=True)
        run([sys.executable, '-m', 'venv', '.venv'])
        run([venv('pip'), 'install'] + PACKAGES)


def build_index_program():
    """Builds hcp65index from its current source, unless $HCP65INDEX names another or its build folder isn't
    configured (then tools/symbol_table.py says how to configure it).  The site build fails on an hcp65index older
    than the options its tools pass."""
    if os.environ.get('HCP65INDEX'):
        return
    if not os.path.isfile(os.path.join(IDE_BUILD, 'CMakeCache.txt')):
        print('%s is not configured: hcp65index not built' % IDE_BUILD, flush=True)
        return
    print('Building hcp65index...', flush=True)
    run(['cmake', '--build', IDE_BUILD, '--target', 'hcp65index', '--config', 'Release'], quiet=True)


def generate(all_ide_images):
    """Pages made from other files: the 65C64's Opcode Encoding page and its instruction tables (and the tables'
    checks) from its spreadsheet, the HCP65's device tables from the boards' descriptions, and the pictures of the
    IDE (all of them with all_ide_images, else only those missing)."""
    python('tools/instruction_tables.py', quiet=True)
    python('tools/device_tables.py', quiet=True)
    python('tools/sheet_to_html.py', '../X65C64-Proposal/65C64 Instruction Architecture.xlsx',
           'Opcode encoding', 'B8:AJ371', '../X65C64-Proposal/Docs/65c64/opcode-encoding.md', '--title', 'Opcode Encoding',
           '--intro', 'How each 65C64 instruction is encoded: the 16 bit opcode on the left and the 16 bit operand word '
           'that follows it on the right.  Reproduced from the \'Opcode encoding\' sheet of the 65C64 Instruction '
           'Architecture spreadsheet.', quiet=True)
    run([sys.executable, IDE_IMAGES] + (['--all'] if all_ide_images else []))


def check():
    for command in CHECKS:
        python(*command)


def build(all_ide_images):
    generate(all_ide_images)
    check()
    run([venv('mkdocs'), 'build', '--strict'])


def clean():
    shutil.rmtree('site', ignore_errors=True)
    shutil.rmtree('.staging', ignore_errors=True)


def serve(port):
    import functools
    import http.server
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory='site')
    with http.server.ThreadingHTTPServer(('127.0.0.1', port), handler) as server:
        print('Serving site/ on http://127.0.0.1:%d/ (Ctrl+C to stop)' % port, flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


def main():
    parser = argparse.ArgumentParser(description='Build the website and serve it.')
    parser.add_argument('command', nargs='?', default='serve', choices=['serve', 'live', 'build', 'rebuild', 'clean', 'index'])
    parser.add_argument('--ide-images', action='store_true', help='make every picture of the IDE again')
    parser.add_argument('--port', type=int, default=int(os.environ.get('PORT', '8000')))
    arguments = parser.parse_args()

    os.chdir(WEBSITE)
    os.environ['NO_MKDOCS_2_WARNING'] = '1'
    if arguments.command != 'clean':
        make_venv()
    try:
        if arguments.command != 'clean':
            build_index_program()
        if arguments.command == 'live':
            generate(arguments.ide_images)
            run([venv('mkdocs'), 'serve', '--dev-addr', '127.0.0.1:%d' % arguments.port])
        elif arguments.command == 'build':
            build(arguments.ide_images)
        elif arguments.command == 'rebuild':
            clean()
            build(arguments.ide_images)
        elif arguments.command == 'clean':
            clean()
        elif arguments.command == 'index':
            python('tools/symbol_table.py')
        else:
            build(arguments.ide_images)
            serve(arguments.port)
    except Failed as failed:
        return failed.code
    except KeyboardInterrupt:
        return 130
    return 0


if __name__ == '__main__':
    sys.exit(main())
