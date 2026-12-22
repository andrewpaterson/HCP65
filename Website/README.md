# Codaphela documents

MkDocs (Material theme) site source.  The plan for it is DocsPlan.txt.

    ../web.py           # build, then serve site/ as static files on http://127.0.0.1:8000
    ../web.py live      # live preview while editing the pages
    ../web.py build     # build only: copy site/ to the web server
    ../web.py rebuild   # clean, then build
    ../web.py clean     # remove site/ and .staging/
    ../web.py index     # make the symbol table for the references to code again now
    ../upload.py        # upload site/ to the web host with lftp (--dry-run lists what it would do)

--port 8080 (or PORT=8080) uses another port.  --ide-images draws every picture of the IDE again; without it only the
missing ones are drawn.  ../web.py creates the venv if it is missing; to do it by hand:

    python3 -m venv .venv
    .venv/bin/pip install mkdocs-material mkdocs-glightbox mkdocs-table-reader-plugin openpyxl

Website.sln / Website.vcxproj is the site as a Visual Studio Makefile project: its build is `python3 ../web.py build`, and
its items are the site's own files.

## Where the pages come from

The pages live in folders that mkdocs.yml's `extra.sources` maps to places in the site:

    extra:
      sources:
        - folder: HCP65/Website/docs    # relative to the folder holding the repositories
          site: ""                      # where it lands in the site ("" is the top)
          branch: main                  # its repository's branch

tools/gather_sources.py (an MkDocs hook, so `mkdocs build` and `mkdocs serve` both use it) copies them into
.staging, laid out as the site, and the site is built from there.  Today every page is in docs/; pages are to move
beside the code they describe, each folder mapped here (DocsPlan.txt step B).

## Generated pages

The 65C64 Opcode Encoding page (../X65C64-Proposal/Docs/65c64/opcode-encoding.md) is generated from the spreadsheet's
'Opcode encoding' sheet by tools/sheet_to_html.py, and the instruction tables (../X65C64-Proposal/Generated/*.txt,
which the instruction pages include, and Generated/Instructions.txt) from its Instructions sheet by
tools/instruction_tables.py, as ../X65C64-Proposal/InstructionTables.yml says.  The HCP65's device tables
(../DeviceROM/Generated: the boards and each board's registers, which devices.md includes) are made from the boards'
descriptions by tools/device_tables.py, through the DeviceROM program for a board described by its schematic (built in
../../build/DeviceROMRelease, or $DEVICEROM).  The pictures of the IDE's pages (../../HCP65-IDE/HCP65IDE/HCP65IDE/Docs)
are drawn by the IDE itself, scripted, by ../../HCP65-IDE/HCP65IDE/Checks/IDEImages.py, which lists them: the missing
ones before every build and live preview, all of them with --ide-images.  web.py regenerates them all before every
build and live preview (the commands are in ../web.py).

## Checks

web.py runs these before every build; problems are printed as `<file>:<line>:1: error:` lines, which the IDE's Build
pane opens, and MkDocs's own warnings about a page are repeated that way with the page's real path.

    .venv/bin/python tools/instruction_tables.py

fails when an instruction page's title names a mnemonic the spreadsheet hasn't, the spreadsheet has one no title
names, an index row links to a page whose table hasn't its row, or the pages the diagram sheets describe differ from
them: operands.md's modes from the Operand encoding and Addressing modes sheets, registers.md's registers, widths and
status bits from the Registers sheet.

    .venv/bin/python tools/check_project_items.py

fails when a file in a mapped folder isn't an item of exactly one Visual Studio project (DocsPlan.txt decision 10):
a page goes in the project of the code it describes, a page about nothing in particular in Website.vcxproj.

    .venv/bin/python tools/check_files.py

fails when a tracked file of the five repositories doesn't say what it is (DocsPlan.txt I): it is an item of a
project, test data, one of a repository's own files, named in a CMakeLists.txt, or a row of the README.md of a folder
above it, whose table (| Files | Are | From |) says whether it is source, generated (from what, by what command) or
third-party (from where, which version).

    .venv/bin/python tools/inspection_table.py --check

fails when the table of checks on the IDE's Analysing a Solution page differs from what the checks say of themselves
(hcp65index -checks).  Run it without --check to write the table again; a check's words are changed in its GetFinds
and GetDo, in HCP65-IDE's InspectionLib.

TestAssembler65Lib (TestAsm65C64Website.cpp) assembles every ```asm example in the site's 65c64 pages, wherever they
live, so fence a syntax summary that isn't real source as ```text.

The Worked Examples page includes the feature programs from
../Tests/TestAssembler65Lib/TestAssembler65Lib/Input (pymdownx.snippets, base_path in mkdocs.yml).
