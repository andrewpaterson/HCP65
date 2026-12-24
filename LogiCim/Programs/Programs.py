#!/usr/bin/env python3
"""Assembles each test program here, <name>.asm, into the 64KB image a machine's test loads into its flash, <name>.bin,
and writes the device boards' ROM, Device ROM.bin.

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
                        "-load", "0", "-region", "0x0,0x10000,0x0", "-o", output, "-listings", output, "-quiet"],
                       cwd=HERE, check=True)
        image = (pathlib.Path(output) / (name + ".bin")).read_bytes()
    (HERE / (name + ".bin")).write_bytes(image)


def device_rom():
    """1KB of $FF but for the bytes Device ROM.inc reads: address 0 and each address with one line high, all different."""
    rom = bytearray([0xFF] * 0x400)
    for address, value in zip([0] + [1 << line for line in range(10)],
                              [0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0xFE, 0xFD, 0xFB]):
        rom[address] = value
    (HERE / "Device ROM.bin").write_bytes(rom)


device_rom()
for program in sys.argv[1:] or sorted(path.stem for path in HERE.glob("*.asm")):
    assemble(program)
