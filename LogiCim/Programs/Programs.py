#!/usr/bin/env python3
"""Assembles each test program here, <name>.asm, into the 64KB image a machine's test loads into its flash, <name>.bin,
and writes the device boards' ROM, Device ROM.bin, the SDRAM Board's microcode for its SRAMs, SDRAM Microcode 0.bin
to 2.bin, and the Video Board's picture, the Video Picture files.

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
MICROCODE = HERE.parents[1] / "DeviceROM" / "Microcode" / "SDRAM Board.bin"
MICROCODE_AT = 0xA000       #In SDRAM Board Copy's image.
MICROCODE_PAGE = 0x100      #What of it that program loads.


def assemble(name):
    """The image alone is kept: the listings and the debug information go with the temporary folder."""
    with tempfile.TemporaryDirectory() as output:
        subprocess.run([str(BUILDER), "-I", str(LIBRARIES), "-program", "Test", "-dir", ".", name + ".asm",
                        "-nofloats", "-no-mathtables", "-image", name + ".bin", "-size", SIZE, "-limit", SIZE,
                        "-load", "0", "-region", "0x0,0x10000,0x0", "-o", output, "-listings", output, "-quiet"],
                       cwd=HERE, check=True)
        image = bytearray((pathlib.Path(output) / (name + ".bin")).read_bytes())
    if name == "SDRAM Board Copy":
        microcode = used_microcode()
        assert set(image[MICROCODE_AT:MICROCODE_AT + len(microcode)]) == {0xFF}, "the microcode's place isn't free"
        image[MICROCODE_AT:MICROCODE_AT + len(microcode)] = microcode
    (HERE / (name + ".bin")).write_bytes(image)


def device_rom():
    """1KB of $FF but for the bytes Device ROM.inc reads: address 0 and each address with one line high, all different."""
    rom = bytearray([0xFF] * 0x400)
    for address, value in zip([0] + [1 << line for line in range(10)],
                              [0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0xFE, 0xFD, 0xFB]):
        rom[address] = value
    (HERE / "Device ROM.bin").write_bytes(rom)


def used_microcode():
    """The microcode's pages from the first to the last state's.  Those after it are all IDLE's word."""
    microcode = MICROCODE.read_bytes()
    size = len(microcode)
    while microcode[size - MICROCODE_PAGE:size] == microcode[-MICROCODE_PAGE:]:
        size -= MICROCODE_PAGE
    return microcode[:size]


def microcode_lanes():
    """What each SRAM holds of the microcode, but for the page that SDRAM Board Copy loads."""
    microcode = bytearray(MICROCODE.read_bytes())
    microcode[:MICROCODE_PAGE] = bytes(MICROCODE_PAGE)
    for lane in range(3):
        (HERE / ("SDRAM Microcode %d.bin" % lane)).write_bytes(microcode[lane::4])


def video_picture():
    """What Video Board Picture's test puts in the Video Board's memories: 16 rows of 8 pixels, each a colour of its own.
    The rows' start addresses are 0x4000 into their SRAM, where the processor's window on it is."""
    colours = range(16 * 8)
    files = {"Pixels": colours,
             "Palette Numbers": [0] * len(colours),
             "Rows": [0] * 0x4000 + [byte for row in range(16) for byte in (row * 8, 0, 0, 0)],
             "Red": [(colour & 7) * 0x24 for colour in colours],
             "Green": [(colour >> 3 & 3) * 0x55 for colour in colours],
             "Blue": [(colour >> 5) * 0x55 for colour in colours]}
    for name, contents in files.items():
        (HERE / ("Video Picture %s.bin" % name)).write_bytes(bytes(contents))


device_rom()
microcode_lanes()
video_picture()
for program in sys.argv[1:] or sorted(path.stem for path in HERE.glob("*.asm")):
    assemble(program)
