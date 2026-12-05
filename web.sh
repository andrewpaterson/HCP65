#!/usr/bin/env bash
# Build the website (Website/) into Website/site/ and serve it.  Paths below are from Website/.
#
#   ./web.sh             build, then serve site/ as plain static files (as the web server will)
#   ./web.sh live        serve with live reload while editing the pages
#   ./web.sh build       build only (Website.vcxproj's build)
#   ./web.sh rebuild     clean, then build
#   ./web.sh clean       remove site/ and .staging/ (not .symbols/: the symbol table is still right)
#   ./web.sh index       make the symbol table for the references to code again now (it is made again by itself
#                        when a repository's HEAD changes; see tools/symbol_table.py)
#
# A build runs the generators, then the checks, then a strict MkDocs build of the pages gathered from the folders
# mkdocs.yml's extra.sources maps (tools/gather_sources.py).  The checks print problems as "<file>:<line>:1: error:"
# lines, which the IDE's Build pane opens.  References to code ([`CTextArea`]) need hcp65index (HCP65-IDE's
# HCP65Index, built in ../../build/HCP65IDERelease, or $HCP65INDEX) and are checked by the build itself
# (tools/code_references.py).  The memory map and registers are checked against the address decode board, simulated
# by LogiCim (built in ../../build/LogiCimRelease, or $LOGICIM; tools/check_decode.py).  The port defaults to 8000;
# set PORT to change it, e.g. PORT=8080 ./web.sh

set -euo pipefail
cd "$(dirname "$0")/Website"

PORT="${PORT:-8000}"
export NO_MKDOCS_2_WARNING=1

if [[ ! -x .venv/bin/mkdocs ]]; then
    echo "Creating the Python venv..."
    python3 -m venv .venv
    .venv/bin/pip install mkdocs-material mkdocs-glightbox mkdocs-table-reader-plugin openpyxl
fi

# Pages made from other files: the 65C64's Opcode Encoding page and its instruction tables (and the tables' checks)
# from its spreadsheet, and the HCP65's device tables from the boards' descriptions.
generate() {
    .venv/bin/python tools/instruction_tables.py > /dev/null
    .venv/bin/python tools/device_tables.py > /dev/null
    .venv/bin/python tools/sheet_to_html.py "../X65C64-Proposal/65C64 Instruction Architecture.xlsx" \
        "Opcode encoding" B8:AJ371 ../X65C64-Proposal/Docs/65c64/opcode-encoding.md --title "Opcode Encoding" \
        --intro "How each 65C64 instruction is encoded: the 16 bit opcode on the left and the 16 bit operand word that follows it on the right.  Reproduced from the 'Opcode encoding' sheet of the 65C64 Instruction Architecture spreadsheet." \
        > /dev/null
}

check() {
    .venv/bin/python tools/test_instruction_tables.py -q
    .venv/bin/python tools/check_project_items.py
    .venv/bin/python tools/check_files.py
    .venv/bin/python tools/test_check_files.py -q
    .venv/bin/python tools/test_device_tables.py -q
    .venv/bin/python tools/test_kicad_references.py -q
    .venv/bin/python tools/check_decode.py
    .venv/bin/python tools/test_check_decode.py -q
    .venv/bin/python tools/test_code_references.py -q
    .venv/bin/python tools/test_code_examples.py -q
    .venv/bin/python tools/check_test_coverage.py
    .venv/bin/python tools/test_check_test_coverage.py -q
    .venv/bin/python tools/test_case_references.py -q
}

build() {
    generate
    check
    .venv/bin/mkdocs build --strict
}

clean() {
    rm -rf site .staging
}

case "${1:-serve}" in
    live)
        generate
        exec .venv/bin/mkdocs serve --dev-addr "127.0.0.1:${PORT}"
        ;;
    build)
        build
        ;;
    rebuild)
        clean
        build
        ;;
    clean)
        clean
        ;;
    index)
        .venv/bin/python tools/symbol_table.py
        ;;
    serve)
        build
        echo "Serving site/ on http://127.0.0.1:${PORT}/ (Ctrl+C to stop)"
        exec python3 -m http.server "${PORT}" --bind 127.0.0.1 --directory site
        ;;
    *)
        echo "Usage: $0 [serve|live|build|rebuild|clean|index]" >&2
        exit 1
        ;;
esac
