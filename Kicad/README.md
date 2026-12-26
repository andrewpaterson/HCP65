# Kicad

The HCP65's circuit boards, drawn in KiCad 8, and the libraries they are drawn with.  The schematics are a source
of the website's hardware pages (`HCP65-Emulator/HCP65Lib/Docs/hcp65`): what a page says about a board is made from
or checked against its schematic (`Website/DocsPlan.txt` I).

| Folder | Has |
|---|---|
| `Computer` | The computer's boards, by what they do: Main, Memory, Audio, Video, the device boards, and `Component Boards`, the small boards the others are built from. |
| `Boards` | Blank boards (`Blank`) and pin boards (`Pins`) of each size of socket, to start a board from. |
| `Pico`, `Programmers`, `Tester`, `Speed`, `Keypad` | Test, programming and other boards beside the computer. |
| `X65C64` | The 65C64 drawn as a part: its schematic and board. |
| `Old` | Boards no longer built, kept to look back at. |
| `Symbols`, `HCP65_Parts.pretty` | The symbol libraries (one a maker, and `HCP65.kicad_sym`, a symbol a board) and the footprints of the boards and sockets. |
| `SamacSys_Parts.pretty`, `SamacSys_Parts.3dshapes` | Footprints and 3D models of bought parts. |

A board's symbol in `Symbols/HCP65.kicad_sym` names the board's own schematic in its `Schematic` field, as
`${_658_COMPUTER_}/Kicad/Computer/Audio/Audio Clock/Audio Clock.kicad_sch` (`_658_COMPUTER_` is this repository's
folder, one of KiCad's path variables): LogiCim's import follows it to make each board drawn on a board from its own
schematic, each to a LogiCim file of its own in [`LogiCim`](../LogiCim/README.md).  A schematic drawn before its symbols had the field still imports, as the library is asked; KiCad's rule
check says such a symbol doesn't match its library's until the schematic's symbols are updated from the library.

The import joins a board symbol's pins to the board's connector pins.  A board with one connector of the symbol's
pin count is joined pin for pin.  A board with a pin header down each side is joined as a DIP is numbered,
anticlockwise from the top left of where its two headers are drawn on its own sheet, so draw them side by side, the
left one with pin 1 at the top.  A board that is neither has a `Pinout` field on its symbol: the connector pins in
the order of the symbol's pins, as `J4 8-1, J2 1, J3 24-1, J1 1, J5 15-1`.  `W65C816_Debug_Instruction`,
`W65C816_Debug_Display` and `Board_Presence` have one, each worked out from the board's PCB.

A board's `<board> Faults.txt` (and `Symbols/Symbol Faults.txt`) lists what a review found wrong with it.
`PCBs to re-route.txt` is a list to tick off: the boards whose schematic was changed after their PCB was routed.  Export
from a copy of a project, not the project itself: `kicad-cli` rewrites the `.kicad_prl` beside every schematic it
reads.

| Files | Are | From |
|---|---|---|
| `**/*.kicad_sch`, `**/*.kicad_pcb`, `**/*.kicad_pro`, `*.kicad_wks`, `**/*.round-tracks-config`, `**/*.par`, `**/*.frb`, `**/sym-lib-table`, `Old/**/*.sch`, `Old/**/*.pro`, `Old/**/*.dcm` | Source | Drawn in KiCad 8 (`Old`'s `.sch`, `.pro` and `.dcm` in KiCad 5); the round tracks plugin's settings and Freerouting's files. |
| `**/*.txt` | Source | Notes: each review's faults, pin lists, and the plans for boards not finished (`Computer/SDRAM/SDRAMBoardPlan.txt`). |
| `Symbols/*.kicad_sym`, `HCP65_Parts.pretty/*.kicad_mod` | Source | Drawn and kept here (the makers' symbols were begun from SamacSys's, and corrected as `Symbols/Symbol Faults.txt` says; `HCP65_PJ-102AH` is KiCad 10's `BarrelJack_CUI_PJ-102AH_Horizontal`, renamed, and `HCP65_CP_Elec_6.3x5.8`, `HCP65_D_SMA`, `HCP65_L_Coilcraft_XAL4030-682` (its `L_Coilcraft_XAL4030-XXX`), `HCP65_L_Coilcraft_XAL7030-103`, `HCP65_TO-252-2` and `HCP65_TSOT-23-6` are KiCad 10's of those names). |
| `SamacSys_Parts.pretty/*.kicad_mod`, `SamacSys_Parts.3dshapes/*` | Third-party | SamacSys's Component Search Engine: each part's footprint and 3D model as its Library Loader downloaded it (but `C_1210`, which is `C_0805` drawn here with a 1210's pads). |
| `SamacSys_Parts.3dshapes/{BarrelJack_Horizontal,C_0402_1005Metric,C_Radial_D6.3mm_H7.0mm_P2.50mm,CP_Elec_6.3x5.8,CP_Radial_D4.0mm_P2.00mm,CP_Radial_D8.0mm_P3.80mm,D_SMA,L_Coilcraft_XAL4030-XXX,L_Coilcraft_XAL7030-103,LED_D5.0mm,LQFP-44_10x10mm_P0.8mm,PinHeader_1x04_P2.54mm_Vertical,PinHeader_1x06_P2.54mm_Vertical,R_2512_6332Metric,R_Axial_DIN0204_L3.6mm_D1.6mm_P5.08mm_Horizontal,R_Axial_DIN0207_L6.3mm_D2.5mm_P7.62mm_Horizontal,R_Axial_DIN0309_L9.0mm_D3.2mm_P12.70mm_Horizontal,SW_DIP_SPSTx01_Slide_6.7x4.1mm_W8.61mm_P2.54mm_LowProfile,SW_DIP_SPSTx03_Slide_KingTek_DSHP03TS_W7.62mm_P1.27mm,SW_DIP_SPSTx06_Slide_KingTek_DSHP06TS_W7.62mm_P1.27mm,TO-220-3_Horizontal_TabDown,TO-252-2,TSOT-23-6}.step` | Third-party | The KiCad Libraries' 3D models (kicad-packages3D 10.0.7), copied so that an update cannot move them; [CC-BY-SA 4.0 with KiCad's exception for designs](https://www.kicad.org/libraries/license/). |
| `**/*.g[bt][losp]`, `**/*.gm1`, `**/*.gbr`, `**/*.gbrjob`, `**/*.drl` | Generated | A board's Gerber and drill files, plotted from its `.kicad_pcb` by KiCad 8's Pcbnew (File, Fabrication Outputs: Gerbers, then Drill Files; `kicad-cli pcb export gerbers` and `kicad-cli pcb export drill` make the same) into a folder named for the board beside it. |
| `Boards/**/*.wrl`, `Computer/**/*.wrl`, `Old/**/*.wrl`, `Pico/**/*.wrl`, `Tester/**/*.wrl` | Generated | A board's 3D model, exported from its `.kicad_pcb` by Pcbnew (File, Export, VRML; `kicad-cli pcb export vrml --units tenths --user-origin 0x0mm`).  The emulator's board scene needs a computer board's in the PCB's own coordinates: without `--user-origin`, `kicad-cli` puts the board's middle at the origin, and the board stands beside its socket. |
| `Old/**/*.step` | Generated | A board's 3D model, exported from its `.kicad_pcb` by Pcbnew (File, Export, STEP; `kicad-cli pcb export step`). |
| `**/*.cad` | Generated | A board in GenCAD, exported from its `.kicad_pcb` by Pcbnew (File, Export, GenCAD). |
| `Old/**/*.net` | Generated | A schematic's netlist, exported by Eeschema (File, Export, Netlist; `kicad-cli sch export netlist`). |
| `Keypad/Fabrication/*.7z` | Generated | The Keypad's Gerber and drill files beside it, packed to send to the board maker. |
