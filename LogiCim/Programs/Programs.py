#!/usr/bin/env python3
"""Assembles each test program here, <name>.asm, into the 64KB image a machine's test loads into its flash, <name>.bin.

    python3 Programs.py [name...]
"""

import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
CODAPHELA = HERE.parents[2]
BUILDER = CODAPHELA / "build" / "HCP65IDERelease" / "hcp65build"
LIBRARIES = CODAPHELA / "CommonLibraries" / "Libraries"
SIZE = "0x10000"


def assemble(name):
    """The image alone is kept: the listings and the debug information go with the temporary folder."""
    with tempfile.TemporaryDirectory() as output:
        subprocess.run([str(BUILDER), "-I", str(LIBRARIES), "-program", "Test", "-dir", ".", name + ".asm",
                        "-nofloats", "-no-mathtables", "-image", name + ".bin", "-size", SIZE, "-limit", SIZE,
                        "-load", "0", "-region", "0x8000,0x10000,0x8000", "-o", output, "-listings", output, "-quiet"],
                       cwd=HERE, check=True)
        image = (pathlib.Path(output) / (name + ".bin")).read_bytes()
    (HERE / (name + ".bin")).write_bytes(image)


for program in sys.argv[1:] or sorted(path.stem for path in HERE.glob("*.asm")):
    assemble(program)
