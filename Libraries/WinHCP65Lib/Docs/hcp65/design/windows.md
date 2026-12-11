# Windows on the HCP65

WinHCP65Lib is WindowLib's back end for the HCP65 itself: a program built for the W65C816 makes a
[`CWinHCP65WindowFactory`] and a [`CWinHCP65Input`] where a Windows program makes WinGdiLib's and a Linux one
X11Lib's, and its windows, components and dialogs are WindowLib's own, unchanged
([Backends](../../libraries/windowlib/backends.md)).  The picture is the Video Board's, 320 by 240 with direct
colour; the keys and the pointer are the PS2 Board's.  It was built for the DRG viewer (`DRGView/DRGViewPlan.txt`,
Part D).

## What it is built from

| Class | Does |
|---|---|
| [`CWinHCP65WindowFactory`] | Makes the windows, canvases and clipboard; keeps the windows in order, bottom first; composes and presents them; owns the pointer. |
| [`CWinHCP65Window`] | A window: the first is the whole screen, one it owns (a dialog, a menu) its asked size, centred. |
| [`CWinHCP65Canvas`] | A canvas, an image in WindowLib's own format, with the boxes, pixels and copies drawn straight into its bytes. |
| [`CWinHCP65Colours`] | A colour's pixel on the Video Board. |
| [`CWinHCP65Screen`] | The kernal's screen calls: the mode, the screen's two planes as an image, the pointer's image, the blit and the flip. |
| [`CWinHCP65Input`] | The PS2 Board's two ports as InputLib's standard keyboard and mouse. |
| [`CWinHCP65Keys`] | The keyboard's bytes as Windows raw input's keys. |
| [`CWinHCP65Clipboard`] | Text, kept by the factory: there is nothing outside the program to share it with. |

## Drawing

A canvas is the image WindowLib's other software back ends use, so SupportLib's text, cels and maps are drawn into
it by the code that draws them everywhere else, and a transparent canvas (a label, an icon) is blended onto the one
under it as it is on the reference screen.  What the back end adds is speed where WinRefLib has none: a box is one
pixel made by SupportLib (so that the bytes are right whatever the format) and then copied, across its first row
and down its rows, by [`CWinHCP65Screen::Copy`], which hands a copy of 512 bytes or more to the Graphics Board and
copies less itself.  An opaque canvas drawn onto another is copied row by row the same way.

Nothing is converted as it is drawn.  When a window presents, [`CWinHCP65WindowFactory::Present`] converts the
area that changed, from the window's canvas into the screen's two planes: the indices and the palette numbers, which
the program holds as one direct image ([`KERNAL_IMAGE_DIRECT`]).  [`CWinHCP65Colours::Convert`] does a row at a
time and remembers the last colour, so a run of one colour is looked up once.  Windows above the one that presented
are converted over it where they cover the area, so a dialog stays on top of what changes under it.
[`CWinHCP65Screen::Show`] then blits the area from the image to the back buffer with the pointer's image over it,
flips at the next vertical blank, and waits for it.  The area shown is what changed, what changed last time (the
back buffer is two frames old) and where the pointer was and is.

### Colours

The Video Board's palette 0 is the window palette: entry 0 black, entries 1 to 63 the Jewel dark theme's colours in
[`EThemeColour`]'s order.  [`CWinHCP65Colours`] is given the same colours in the same order
([`CJewelTheme::GetDarkColour`]) and a colour that is exactly one of them becomes that entry, so a panel, a border
or a selection is the theme's colour to the bit.  Any other colour, the edge of a character or a pixel of a picture,
becomes the nearest direct colour ([`CWinHCP65Colours::Pixel`]), five bits of red and green and 28 levels of blue.
Two theme colours that are the same are the first one's entry.

## Input

[`CWinHCP65Input`] opens the PS2 Board's port 1 for the keyboard and port 2 for the mouse
([`PS2MouseStart`]) and reads both without waiting.  [`CWinHCP65Keys::Byte`] turns the keyboard's scan code set 2
into the make code, flags and virtual key of a Windows raw input record: E0 and F0 prefixes, the shifts a keyboard
fakes around some keys (dropped) and Pause's eight bytes.  The records go to InputLib's devices as WinInputLib's
description of the standard keyboard and mouse reads them, so WindowLib's keys and chords are the ones it has on
Windows and Linux.

No XML is read on the machine.  [`WinHCP65DescribeDevices`] makes the two descriptions (their categories, formats,
sources and the keyboard's variables) from tables, `WinHCP65DeviceTables.h`, which `DeviceTables.py` writes from
WinInputLib's XML; [`CWinHCP65Input::AddDevicesTo`] calls it.  Reading the XML took 1,290M cycles (52 s); the tables
take 30M.

The mouse sends movement, not a place: the factory adds it to the pointer, keeps the pointer on the screen and
tells the window on top.  A window waiting for events polls the ports every timer tick.

## Tested

- TestHCP65Lib's `TestWinHCP65`: the colours (a theme's entry, the nearest direct colour, a row converted, the
  palette full) and the keys (pressed and let go, extended, faked shifts, Pause, what is no key's).
- Its kernal test `Window` (`TEST_HCP65_KERNAL_ONLY=Window`): `wintest.exe` shows a WindowLib window on the Window
  machine; the test reads the Video Board's frame (the panel and a box as the window palette's entries, a box in
  direct colour, an outline, the pointer), moves the mouse, sees the pointer where it went and the window again
  where it was, and moves it past the program's line, which ends the program.  `TEST_HCP65_WINDOW_FRAME` names a
  file for the frame.
- `TestWinHCP65`'s devices test reads WinInputLib's XML and compares the two descriptions it gives with the ones
  the tables make: their sources, values, tests, generics and variables.  It fails when the XML changes and
  `DeviceTables.py` hasn't been run.
- The Window test again with WindowLib's components: the program reads a font from the card, makes the Jewel dark
  theme, and shows a label and a text field with the focus.  The test types A on the
  PS/2 keyboard and sees the character drawn; the program's exit code says the field holds it, so the key went from
  the scan code through InputLib and WindowLib's key map to the focused component.  `TEST_HCP65_TIMES` prints
  what each part of the start cost, and `TEST_HCP65_WINDOW_PROFILE` names a file for the emulator's profile of that
  scene alone (its lines and functions, and beside it `.tree`, the call tree).

## Measured

`wintest.exe`'s label and text field on the emulated machine (TestHCP65Lib Release x64, 2026-12-11; cycles to the
nearest two million, seconds at the board's 25 MHz):

| Part | Cycles | Seconds |
|---|---|---|
| The kernal's boot and the program's load (1.2 MB) | 241M | 9.7 |
| The font read (TestWindowLib's Inter 14, a colour PNG) | 648M | 25.9 |
| The Jewel dark theme made (its images drawn) | 1,404M | 56.2 |
| The label and the text field made and laid out | 36M | 1.4 |
| The keyboard and mouse described and made (from the tables; 1,290M, 51.6 s, when the XML was read) | 30M | 1.2 |
| WindowLib's standard chords made for them (636M, 25.4 s, while each comparison of two chords allocated) | 136M | 5.4 |
| The window first shown | 76M | 3.0 |
| A typed character drawn | 60M | 2.4 |

The start is a minute and forty seconds and a key takes over two seconds to show: neither is usable yet.  Each new
chord is compared with every chord made before it (16,110 comparisons for 180 chords:
[`CInputChords::FindMatchingChord`]); a comparison no longer allocates.  Where the
cycles go inside each part is only partly measured.  The profile of the same run (4,259M cycles in all): the window's
show with its repaints is 158M, of which three paints are 140M and the conversion to the screen's pixels 40M for
230,496 pixels, about 173 cycles each; one of the theme's images, the eye, is 351M.

## Decisions

- **WindowLib's canvases, converted at present** (2026-12-11).  The other way is a canvas of Video Board pixels,
  with WindowLib and SupportLib drawing palette entries: no conversion, half the memory, but every drawer of text,
  cels and blends would need a second form.  This way nothing above the back end changes.  What it costs is the
  conversion of each changed pixel and three or four bytes a pixel for each window's canvas; whether that is too
  much is for measurements of real windows to say (DRGViewPlan D-5).  Ruled since (the user, 2026-12-11) and not
  yet built: the canvases become a byte a pixel, an index of the window palette, blitted with palette 0 set so the
  Video Board writes the palette numbers itself, and blitted transparent over a 3D view's rectangle (DRGViewPlan
  D-2 and D-4).
- **The pointer is an image blitted over the picture, not a hardware sprite.**  The Video Board has none.  It is
  drawn after the window's area into the back buffer, so the window's canvas never holds it.
- **One screen, 320 by 240.**  The first window is the screen; it can't be moved or sized.

## Not done

- With the kernal's console on the PS2 keyboard, port 1 is the console's and the keys can't be read; they can when
  the console is the UART's (DRGViewPlan's questions).
- A window can't be dragged, and only the first can be full screen.
- A second window (a dialog, a menu) hasn't been shown on the machine.
- The window palette's text edge ramps (entries 64 to 255) aren't used: a character's edges are direct colour.
- No sound factory.
