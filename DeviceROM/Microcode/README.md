# Microcode

The SDRAM Board's microcode: what its sequencer does in each clock of a copy, as the 16KB image that goes in the board's
Device ROM and is loaded into its Microcode Memory.  `Kicad/Computer/SDRAM/SDRAMBoardPlan.txt` describes the sequencer.

| Files | Are | From |
|---|---|---|
| `SDRAM Board.txt` | Source | The microcode, a state a line; its first lines say how to read it. |
| `Microcode.py` | Source | Assembles the microcode, and checks it on a model of the board and its SDRAMs (`python3 Microcode.py`, or with `-check` to write nothing). |
| `SDRAM Board.bin` | Generated | The image, by `Microcode.py` from `SDRAM Board.txt`.  Kept here so LogiCim's test programs build without a step before them (`LogiCim/Programs/Programs.py`). |
