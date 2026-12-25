#!/usr/bin/env python3
"""Assembles each test program here, <name>.asm, into the 64KB image a machine's test loads into its flash, <name>.bin,
and writes the device boards' ROM, Device ROM.bin, the SDRAM Board's microcode for its SRAMs, SDRAM Microcode 0.bin
to 2.bin, the Video Board's picture, the Video Picture files, and what is on a test's SD card, SD Card.bin.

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
CARD_CLOCKS_AT = 0xA000     #In SD Card Board Read's image and SD Card Board Write's.
CARD_BLOCK_END = 0xB300     #In SD Card Board Write's.
CARD_LET_GO = 0x80          #That many clocks with CMD let go; anything else is the GPIO register's value for one.
CARD_COMMANDS = {"SD Card Board Read": (17, 53), "SD Card Board Write": (24, 61)}   #The last, and the clocks after it.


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
    if name in CARD_COMMANDS:
        clocks = card_clocks(*CARD_COMMANDS[name])
        assert set(image[CARD_CLOCKS_AT:CARD_CLOCKS_AT + len(clocks)]) == {0xFF}, "the clocks' place isn't free"
        image[CARD_CLOCKS_AT:CARD_CLOCKS_AT + len(clocks)] = clocks
    if name == "SD Card Board Write":
        block = card_block()
        assert set(image[CARD_BLOCK_END - len(block):CARD_BLOCK_END]) == {0xFF}, "the block's place isn't free"
        image[CARD_BLOCK_END - len(block):CARD_BLOCK_END] = block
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


def card_command(index, argument, response):
    """A command's clocks, a bit a clock with CLK and CMD driven, and then those until the card's response is over."""
    command = bytes([0x40 | index]) + argument.to_bytes(4, "big")
    crc = 0
    for bit in range(40):
        crc = crc << 1 ^ (0x89 if (crc >> 6 ^ command[bit // 8] >> (7 - bit % 8)) & 1 else 0)
    command += bytes([crc << 1 & 0xFE | 1])
    clocks = bytearray(0x30 | (command[bit // 8] >> (7 - bit % 8) & 1) << 1 for bit in range(48))
    while response:
        clocks.append(CARD_LET_GO | min(response, 0x7F))
        response -= min(response, 0x7F)
    return clocks


def card_clocks(last, clocks_after):
    """The commands that take LogiCim's SD card from its power coming to the last, for its sector 1 on four data lines.
    Its responses are 48 bits, or 136 to CMD2, from 5 clocks after a command, and it's address 0x1234.  A command comes 8
    clocks after the response before it, and the block has 8 before it starts.  The clocks before the first command
    outlast the 200us that the board's 3.3V takes to come up."""
    clocks = bytearray([CARD_LET_GO | 127])
    for index, argument, response in ((0, 0, 8), (8, 0x1AA, 61), (55, 0, 61), (41, 0x40FF8000, 61), (2, 0, 149),
                                      (3, 0, 61), (7, 0x12340000, 61), (55, 0x12340000, 61), (6, 2, 61),
                                      (last, 1, clocks_after)):
        clocks += card_command(index, argument, response)
    return clocks + bytes(1)


def card_block():
    """A sector as the card takes it: a byte of idle lines, then as nybbles on them the start, the data, each line's CRC16
    and the end."""
    data = bytes((place * 7 ^ place >> 8 ^ 0x5A) & 0xFF for place in range(512))
    crcs = 0                #The four lines' interleaved are one CRC of the bytes.
    for byte in data:
        top = crcs >> 56 ^ byte
        crcs = (crcs << 8 & (1 << 64) - 1) ^ top ^ top << 20 ^ top << 48
    return bytes([0xFF]) + bytes.fromhex("0" + data.hex() + "%016x" % crcs + "F")


def card():
    """An SD card's first two sectors: zeros, and one whose bytes are their places in it, 3 more in its second half."""
    (HERE / "SD Card.bin").write_bytes(bytes(512) + bytes((place + (place >> 8) * 3) & 0xFF for place in range(512)))


device_rom()
microcode_lanes()
video_picture()
card()
for program in sys.argv[1:] or sorted(path.stem for path in HERE.glob("*.asm")):
    assemble(program)
