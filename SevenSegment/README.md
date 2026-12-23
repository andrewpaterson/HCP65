# Seven segment decoders

Programmable logic that shows hex digits on 7-segment displays: the CUPL designs (`.PLD`) and the fuse files compiled
from them (`.jed`), for a 16V8 and a 22V10.  The dates are as each design's header writes them.

| Files | Are | From |
|---|---|---|
| `16V8/Hex7Seg.PLD` | Source | One digit.  Its header: Peter Murray, 8/6/2020, revision 02; updated to use pin 11 as an active low output enable. |
| `16V8/DUALHEX7SEG.PLD` | Source | Two digits, common cathode, for the ATF16V8.  Its header: WKLA, MCS, 08.08.2022, revision 01. |
| `22V10/DUALHEX7SEG.PLD` | Source | Two digits.  Its header: Doug Gabbard, DGE Projects, updated by Andrew Paterson, 16-Jul-16, revision 01. |
| `16V8/Hex7Seg.wcp` | Source | The WinCUPL II project that compiles `Hex7Seg.PLD` to `HEX7SEG.jed`, for the ATF16V8C. |
| `16V8/HEX7SEG.jed`, `16V8/7segDecoder.jed` | Generated | `Hex7Seg.PLD`, by CUPL 5.0a for the g16v8s, on 13 October and 9 September 2025.  The two hold the same fuses. |
| `22V10/DualHex7Seg.jed` | Generated | `22V10/DUALHEX7SEG.PLD`, by CUPL 5.0a for the g22v10, on 11 August 2022. |
