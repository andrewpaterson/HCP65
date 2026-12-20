# Windows on the HCP65

WinHCP65Lib is WindowLib's back end for the HCP65 itself: a program built for the W65C816 makes a
[`CWinHCP65WindowFactory`] and a [`CWinHCP65Input`] where a Windows program makes WinGdiLib's and a Linux one
X11Lib's, and its windows, components and dialogs are WindowLib's own, unchanged
([Backends](../../libraries/windowlib/backends.md)).  The picture is the Video Board's, 320 by 240 with direct
colour; the keys are the PS2 Board's, and the pointer is the kernal's ([The pointer](../screen.md#the-pointer)).  It
was built for the DRG viewer (`DRGView/DRGViewPlan.txt`, Part D).

## What it is built from

| Class | Does |
|---|---|
| [`CWinHCP65WindowFactory`] | Makes the windows, canvases and clipboard; keeps the windows in order, bottom first; presents them; asks the kernal where the pointer is. |
| [`CWinHCP65Window`] | A window: the first is the whole screen, one it owns (a dialog, a menu) its asked size, centred. |
| [`CWinHCP65Canvas`] | A canvas: an image of a byte a pixel, each an entry of the window palette, and everything drawn on it. |
| [`CWinHCP65Colours`] | A colour's entry in the window palette, and the entry of a partly covered pixel. |
| [`CWinHCP65Screen`] | The kernal's screen calls: the mode, the canvases' images, the blits, the flip and the kernal's pointer. |
| [`WinHCP65WriteTheme`], [`WinHCP65ReadJewelDarkTheme`] | A theme's images as a file made on the host and read on the machine. |
| [`CWinHCP65TextBlitter`] | The row blitter SupportLib's cel blitters draw text into a canvas with. |
| [`CWinHCP65View`] | A component that shows a frame something else draws: a 3D view, a picture. |
| [`WinHCP65WriteFont`], [`WinHCP65ReadFont`] | A font as one file made on the host and read on the machine. |
| [`CWinHCP65Input`] | The PS2 Board's keyboard port and the kernal's pointer as InputLib's standard keyboard and mouse. |
| [`CWinHCP65Keys`] | The keyboard's bytes as Windows raw input's keys. |
| [`CWinHCP65Clipboard`] | Text, kept by the factory: there is nothing outside the program to share it with. |

## Drawing

A canvas is an image of a byte a pixel, each an entry of the window palette (the user's ruling, 2026-12-11).  It
isn't the image WindowLib's other software back ends use, so nothing of SupportLib's draws on it directly:
[`CWinHCP65Canvas`] overrides every drawing call of [`CNativeCanvas`] and draws in entries.

- **A box or a pixel** is its colour's entry ([`CWinHCP65Colours::Index`]), written once and copied across its first
  row and down its rows by [`CWinHCP65Screen::Copy`], which hands a copy of 512 bytes or more to the Graphics Board
  and copies less itself.
- **An opaque canvas drawn onto another** is copied row by row the same way.
- **A cel** (a theme's image, an icon) is drawn from its image's pixels: a palette image's entries as they are, 0 not
  drawn; a colour image's pixels each as its colour's entry, its opacity how much of the pixel it covers
  ([`CWinHCP65Canvas::DrawPixels`]).  A sized cel takes the nearest pixel.
- **Maps** (all text) are blitted by SupportLib's cel blitters straight into the canvas
  ([`CWinHCP65Canvas::DrawMaps`]), through a destination of SupportLib's ([`CImageBlitterDestination`]) whose row
  blitter is WinHCP65Lib's ([`CWinHCP65TextBlitter`]): each pixel's colour becomes its entry, its opacity a coverage,
  put as the canvas puts a pixel.  The blitters are the factory's one cache's, so every canvas draws a font's cels
  with the same ones, each made once; the destination is pointed at the canvas's pixels before each blit.  The maps'
  viewport is 320 by 32, so a canvas is drawn a band at a time with the viewport moved to the band.  Maps with a cel
  the text blitter can't draw (not a byte of opacity and of each colour, red first) go round through the factory's
  scratch image in colours, each band then drawn as a cel is ([`CWinHCP65Canvas::DrawMapsInColours`]).

A transparent canvas (a label's, an icon's) has a second byte a pixel, its coverage: 0 where nothing is drawn, 255
where the entry is the whole pixel, between at a smooth edge.  An edge's colour depends on what is behind it, which
isn't known until the canvas is drawn on its parent, so the canvas keeps how much instead of which colour, and
[`CWinHCP65Canvas::Put`] chooses the entry then.  The coverage never reaches a window's canvas or the screen.

A canvas's pixels read back ([`CWinHCP65Canvas::ReadPixels`], for the redraw check and tests) are colours, as on
every other platform: a byte each of red, green and blue, each pixel's entry's colour in the window palette
([`CWinHCP65Colours::Colour`], an edge's worked out as the Video Board's driver loads it), and on a transparent canvas
a byte of opacity, its coverage (the user, 2026-12-12).

When a window presents, nothing is converted and no copy of the screen is kept.  The window's canvas is an image
the kernal has a handle to ([`CWinHCP65Canvas::GetScreenImage`]), in the window palette.
[`CWinHCP65WindowFactory::Show`] has the boards draw the area that changed from every window's canvas, the lowest
first, into the back buffer ([`CWinHCP65Screen::DrawImage`]), black first where the bottom window doesn't cover it,
then flips at the next vertical blank and waits for it.  The Video Board writes palette 0's number beside every
pixel.  The area drawn is what changed and what changed last time (the back buffer is two frames old).  The pointer
isn't drawn here: the kernal draws it in the frame shown, as the mouse moves, and puts it in each frame a flip shows,
so no frame the windows are drawn into has it ([The pointer is drawn](kernal.md#the-screen-and-sprites)).

### Colours

The Video Board's palette 0 is the window palette: entry 0 black, entries 1 to 63 the Jewel dark theme's colours in
[`EThemeColour`]'s order, entries 64 to 255 the edges of text.  [`CWinHCP65Colours`] is given the same colours in
the same order ([`CJewelTheme::GetDarkColour`]) and a colour that is exactly one of them is that entry, so a panel, a
border or a selection is the theme's colour to the bit.  Any other colour is the entry of the theme's colour nearest
it (the user's ruling): 63 comparisons, remembered for the last 64 such colours.  Two theme colours that are the
same are the first one's entry.  Entry 0 is never a colour's.  [`CWinHCP65Colours::Index`] keeps the last colour it
was asked for and its entry, the only such cache: a canvas's runs and a font's cels ask for the same colour again and
again.

An edge of text is a pair, a text colour on a background, and the palette has 32 of them
([`VIDEO_WINDOW_PAIRS`]), each with six entries between the background and the text.
[`CWinHCP65Colours::Edge`] gives the entry for a pixel so much covered by the one over the other; for a pair the
palette hasn't it is the text or the background, whichever is more of the pixel: hard edges (the user's ruling).

### The theme's images

Drawing the Jewel dark theme's images on the machine took 56 seconds, so they are made on the host and read from the
card (the user's ruling, 2026-12-11).  [`WinHCP65WriteTheme`] takes a theme made as WindowLib makes it everywhere and
writes every cel of its button sets, check boxes, scroll bars and images: their pixels packed into one picture of two
bytes a pixel, the window palette's entry of the pixel's colour and its coverage, then each cel's place in the
picture, its offsets and its alignment.  [`WinHCP65ReadJewelDarkTheme`] reads the picture into one image and makes
the cels over it, in a theme whose colours, sizes and menu styles WindowLib makes as always
([`CJewelTheme::SetColours`], [`CJewelTheme::SetMetrics`]); a canvas draws such a cel's entries as they are.  The
sets are given their cels through small subclasses here, so WindowLib isn't changed.  The file's layout is in
[`WinHCP65Lib/WinHCP65Theme.h`].

The ruling was a byte a pixel, each image against its own background.  The images keep coverage instead, as
transparent canvases do, so one image is right on any background.

### A view

A [`CWinHCP65View`] shows a frame the program draws itself (a 3D view's renderer): its pixels are the program's, in a
palette of its own or in direct colour (two planes, the indices then the palette numbers), and the kernal is given
a handle to them ([`CWinHCP65View::SetFrame`]).  The view has no pixels of its own.  When it is drawn it makes its
part of the window's canvas entry 0, which no colour is ([`CWinHCP65Canvas::DrawHole`]); what the window draws over
the view afterwards (the view's children, a menu) is entries again.  When the screen is drawn
([`CWinHCP65WindowFactory::ShowWindow`]) the frame is drawn first and the window's canvas over the view's rectangle
with entry 0 not drawn, so the frame shows where the window has drawn nothing; the rest of the window's part is drawn
with every entry, as a window with no view is (the user's ruling, DRGViewPlan D-4: a transparent blit only where
there is a view).  The canvas has a second handle for that, to the same pixels.

Most of a view has nothing over it, and a row of the canvas with nothing in it costs as much to draw as any other, or
more: a large program's window canvas can be in [low banks](../memory.md#low-banks), each row copied out by the kernal
first.  So the view keeps, for each [`WIN_HCP65_VIEW_BAND_ROWS`] rows, whether the canvas has anything there
([`CWinHCP65View::GetDrawnRows`]), and only those rows are drawn over the frame.  A present says where the window was
painted ([`CWinHCP65View::CanvasPainted`]), and only there is the canvas looked at again, the next time it is drawn.

[`CWinHCP65View::ShowFrame`] shows the view again after the program has changed its frame: the boards copy the
frame and the window over it, and nothing of the window is drawn again.  A program that says which part
of the frame it changed has only that drawn (DRGViewPlan K3), with what the last show drew, as the frame drawn in is
the one before the one shown ([`CWinHCP65Screen::Begin`]).  It is one rectangle.  A frame is shown from the
view's top left at its own size, over black if it is smaller.  There are [`WIN_HCP65_MAX_VIEWS`] views at most.

### The font

SupportLib's font is three files, two of them text and one a PNG, and took 26 seconds to read on the machine: the PNG
inflated and unfiltered, the glyphs and their cels parsed.  The host reads those and writes one file
([`WinHCP65WriteFont`]): the font's name and sizes, each glyph's key, step and place in the picture in binary, and
the picture's coverage, a byte a pixel.  [`WinHCP65ReadFont`] makes the same font from it through SupportLib's own
[`CFontDescription::PutGlyph`] and [`CFont`], its picture four bytes a pixel as SupportLib's reader makes it,
because SupportLib's blitters draw it.  The file is for the HCP65 only (the user's ruling, 2026-12-11); its layout is
in [`WinHCP65Lib/WinHCP65Font.h`].

The font is made in the colour it is given, which is the colour its text is drawn in: [`CWinHCP65TextBlitter`] takes
each pixel of the picture to the palette's nearest colour and its opacity as coverage, and the edge is smooth only if
that colour on the background is one of the palette's pairs ([`VIDEO_WINDOW_PAIRS`]).  A program gives its theme the
font in the theme's text colour, [`TC_Text`], as the Jewel theme has it on the PC, so the text is smooth on the panel,
the menu bar and a hovered row.  White is for a font SupportLib's [`CFontColours`] recolours.  The reader writes every
pixel's colour as it reads the coverage, so a colour costs nothing more.

## Input

[`CWinHCP65Input`] opens the PS2 Board's port 1 for the keyboard, reads the kernal's pointer events for the mouse
([`KernalScreenReadPointer`]), and reads both without waiting.  The kernal's console has port 1 when its keyboard is the PS2
Board's, and lends it with the screen: the factory opens the keyboard again when it has taken the screen
([`CWinHCP65Input::OpenKeyboard`]) and closes it before it gives the screen back.  [`CWinHCP65Keys::Byte`] turns the keyboard's scan code set 2
into the make code, flags and virtual key of a Windows raw input record: E0 and F0 prefixes, the shifts a keyboard
fakes around some keys (dropped) and Pause's eight bytes.  The records go to InputLib's devices as WinInputLib's
description of the standard keyboard and mouse reads them, so WindowLib's keys and chords are the ones it has on
Windows and Linux.

No XML is read on the machine.  [`WinHCP65DescribeDevices`] makes the two descriptions (their categories, formats,
sources and the keyboard's variables) from tables, `WinHCP65DeviceTables.h`, which `DeviceTables.py` writes from
WinInputLib's XML; [`CWinHCP65Input::AddDevicesTo`] calls it.  Reading the XML took 1,290M cycles (52 s); the tables
take 30M.

The mouse is the kernal's ([`KernalScreenStartPointer`]): it keeps the pointer's place, on the screen, and draws it
at every frame, however long the windows take.  The kernal starts it only for the program with the picture, so the
factory starts it ([`CWinHCP65Input::StartMouse`]) and shows it when it takes the screen, which a window does when it
is shown: [`CWinHCP65Input::HasMouse`] is false until then.

Each of the kernal's events has the pointer's place when it happened, and a click is taken there however late the
window reads it (the user, 2026-12-17, `Kernal/PointerPlan.txt` Q9).  WindowLib takes a button where its window's
pointer is when it dispatches it, after InputLib's update.  So the input is given out a piece at a time:

- An update is given the events up to the first that changed a button or turned the wheel, and those after it while
  the pointer stayed there ([`CWinHCP65Input::NextUpdate`]).
- As the factory reads the input ([`CWinHCP65WindowFactory::ReadInput`]), it puts the window on top's pointer where
  the last of those events was ([`CWinHCP65Input::GetUpdatePlace`]), or, with no mouse events, where the kernal has
  it ([`KernalScreenGetPointer`]).
- The rest of the events wait for the next pass, which doesn't wait ([`CWinHCP65Input::HasEvents`]).
- Movement alone isn't split: only where it ended matters to a window.

A click and a move away before the window reads them is two passes, so in DRGView, whose tick draws a scene's
frame, the move is taken a frame later.  A window waiting for events polls the keyboard and the kernal every timer
tick.

## Tested

- TestHCP65Lib's `TestWinHCP65`: the colours (a theme's entry, the nearest direct colour, the nearest entry, a pair's
  edges and a hard edge, the palette full, each entry's colour), the keys (pressed and let go, extended, faked shifts,
  Pause, what is no key's), and where clicks are taken (`TestWinHCP65ClickPlaces`: each update's events and the
  pointer's place for them, for clicks, moves away and a wheel turn that came before the window read them).
- Its kernal test `Window` (`TEST_HCP65_KERNAL_ONLY=Window`): `wintest.exe` shows a WindowLib window on the Window
  machine; the test reads the Video Board's frame (the panel and a box as the window palette's entries, a box of
  another colour as the nearest entry, an outline, the pointer), moves the mouse, sees the pointer where it went and the window again
  where it was, and moves it past the program's line, which ends the program.  `TEST_HCP65_WINDOW_FRAME` names a
  file for the frame.
- The kernal test's view scene (`wintest.exe` with its view argument): the frame is on the screen where the view is,
  every pixel of it and no more, with the window around it; the kernal's pointer is over the frame; and when the
  program changes the frame and shows it, the screen has the new one, where the pointer was too.
  `TEST_HCP65_WINDOW_VIEW_FRAME` names a file for the frame.
- The kernal test's lending scene: the program writes to the console first, so the console has the keyboard and
  the program can't open it; with the screen the keyboard is the program's, and after it the console's again.
- The kernal test's guard scene (`wintest.exe` with its guard argument, no window): the program takes the screen,
  opens the keyboard and gives the screen back holding it; the console's input is then the UART Board's, and once
  the program closes the keyboard the console's next read has it and the UART's port is free.  The Window machine
  has a UART Board for it, and its card the UART's driver and the console's font.
- `TestWinHCP65`'s theme test writes the Jewel dark theme and reads it back: every cel's size, offsets, alignment
  and pixels (each the made one's colour's entry and opacity), the sets' sizes and colours, and a file cut short or
  not a theme's refused.
- `TestWinHCP65`'s font test writes TestWindowLib's Inter 14 and reads it back: its name and sizes, every glyph by
  its key, the picture's opacity, and a file cut short or not a font's refused.
- `TestWinHCP65`'s read-back test draws on an opaque canvas and a transparent one and reads them back as colours: a
  theme's colour, a colour near the text's read as the text's, part of a canvas, and coverage as opacity.
- `TestWinHCP65`'s devices test reads WinInputLib's XML and compares the two descriptions it gives with the ones
  the tables make: their sources, values, tests, generics and variables.  It fails when the XML changes and
  `DeviceTables.py` hasn't been run.
- The Window test again with WindowLib's components: the program reads a font and the Jewel dark
  theme's images from the card (the test makes both files for it), and shows a label and a text field with the focus.  The test types A on the
  PS/2 keyboard and sees the character drawn, and that the label's and the field's text have smooth edges (pixels in the palette's edge
  entries); the program's exit code says the field holds it, so the key went from
  the scan code through InputLib and WindowLib's key map to the focused component.  `TEST_HCP65_TIMES` prints
  what each part of the start cost, and `TEST_HCP65_WINDOW_PROFILE` names a file for the emulator's profile of that
  scene alone (its lines and functions, and beside it `.tree`, the call tree).

## Measured

`wintest.exe`'s label and text field on the emulated machine (TestHCP65Lib Release x64, 2026-12-11; cycles to the
nearest two million, seconds at the board's 25 MHz):

| Part | Cycles | Seconds |
|---|---|---|
| The kernal's boot and the program's load (1.2 MB; 241M before the Window machine had a UART Board, whose driver is loaded at boot) | 252M | 10.1 |
| The font read (648M, 25.9 s, as SupportLib's three files with a colour PNG; now one file) | 44M | 1.8 |
| The Jewel dark theme made (1,404M, 56.2 s, when its images were drawn; now read from the card) | 32M | 1.3 |
| The label and the text field made and laid out | 36M | 1.4 |
| The keyboard and mouse described and made (from the tables; 1,290M, 51.6 s, when the XML was read) | 30M | 1.2 |
| WindowLib's standard chords made for them (636M, 25.4 s, while each comparison of two chords allocated) | 136M | 5.4 |
| The window first shown (76M, 3.0 s, when its canvas was colours converted as it was presented; 52M while text went through a scratch image) | 46M | 1.8 |
| A typed character drawn (60M, 2.4 s; 36M through the scratch image) | 32M | 1.3 |

The start is 23 seconds (576M cycles, the rows above the typed character), 10 of them the kernal's boot and the
program's load, and a key takes over a second to show: neither is usable yet.  Each new chord is compared with every
chord made before it (16,110 comparisons for 180 chords: [`CInputChords::FindMatchingChord`]); a comparison no longer
allocates.  Where the cycles go inside each part is only partly measured.  The profile of the same run (4,259M cycles
in all): the window's show with its repaints is 158M, of which three paints are 140M and the conversion to the
screen's pixels 40M for 230,496 pixels, about 173 cycles each (that profile is from before the canvases were entries,
and the conversion is gone); one of the theme's images, the eye, is 351M.

A window paints all of itself each time unless it is told to paint partially ([`CWindow::SetPartialRedraw`]; off by
default).  A window that changes only on input paints only when something changed, so it gains less than one that
paints on every pass.

DRGView's window, painted on every pass when it was continuous, took 32M cycles a frame with its menu bar and status
line painted all over again each time.  Painting partially, nothing of the window is drawn when only the view's frame
changed (the view is under the window's canvas), and a frame is 16M (14M since the HCP65's own sizes and font,
below).  Its kernal test checks each partial paint, once the menu is open, against painting all of the window
([`CWindow::SetVerifyRedraw`]): none differ.

DRGView's window is no longer continuous (HCP65's `Kernal/ThreadsPlan.txt` G1).  It asks for its next tick with
[`CWindow::RequestTick`], at once after a frame and every second while its loader's thread runs, so it waits for
input between.  Continuous, its frames took the same and its loader longer.

A second window, a dialog, is shown over the first as a window with an owner: the size it asks for, no bigger than
the screen, in its middle ([`CWinHCP65Window`]).  DRGView's File > Open shows WindowLib's [`CFileChooser`] so (its
kernal test reads the screen once the chooser has painted): 320 by 240, the whole screen, in the HCP65's sizes.
Making it and its first paint took 1,016M cycles (40 seconds at 25MHz), 69% of it StandardLib walking the chooser, built
before it is rooted, each time a pointer inside it was let go; with that walk skipped while the object is still held
([`CDistCalculator::IsStillHeld`], 2026-12-12) it was 400M (16 seconds), its next tick and closing 132M.  Built
attached, the chooser in a field of DRGView's tick (CommonLibraries' `RootedBuildPlan.txt`, WindowLib's
"What holds a component"), it is 378M and closing 78M; the window with its first frame went from 346M to 386M.

## Decisions

- **Canvases of palette entries, drawn by the back end** (the user's rulings, 2026-12-11; built the same day).
  D-1 was built over WindowLib's own canvases, colours converted to the screen's pixels at each present.  The
  canvases are now a byte a pixel and the boards draw them as they are.  It could have been done in SupportLib and
  WindowLib (a palette format, index row blitters, fonts coloured for a pair, each text component naming its
  background); it is done in the back end instead, behind [`CNativeCanvas`]'s calls, so no other platform's code
  changed.  Text was drawn twice at first, into a scratch image and then onto the canvas; since D-7 (the user,
  2026-12-12) SupportLib's blitters draw it straight in, through a destination SupportLib now has for this.
- **A transparent canvas keeps coverage, a second byte** (the user, 2026-12-11).  The other ways to a byte a pixel
  were hard edges on every label, each text component naming its background (a WindowLib change on every platform,
  wrong over anything else), or the parent's pixels copied into the label first (stale when the parent changes).
- **The pointer is the kernal's** (the user, 2026-12-17: "The kernal owns the pointer is the real solution";
  `Kernal/PointerPlan.txt` step 3).  It was an image the factory blitted over the back buffer at each show, so it
  moved only when the windows showed something, once a scene's frame in DRGView, and lagged a flip behind.  The
  kernal draws it in the frame shown at every vertical blank instead; the Video Board has no sprites.
- **One screen, 320 by 240.**  The first window is the screen; it can't be moved or sized.
- **The HCP65's own sizes and font** (the user, 2026-12-12, DRGViewPlan question (v)).  The theme's sizes are
  [`WinHCP65SetMetrics`]'s, not the Jewel's for a PC: a dialog or a file chooser opens the screen's size, and the gaps
  and insets are about half the Jewel's, for a font of about 15 pixels a line, Inter at 12 pixels (made from
  InterVariable.ttf by SupportLib's [`ReadTrueTypeFont`]).  The theme's images stay the Jewel's, its icons 16 pixels.
  DRGView's menu bar and status line went from 40 and 24 of the screen's rows to 28 and 16.  Both: a window is also
  never bigger than the screen, so a dialog sized for a PC still shows.

## Not done

- A window can't be dragged, and only the first can be full screen.
- A second window has been shown on the machine only as DRGView's file chooser, which the test closes itself; one
  driven by the keyboard and the mouse hasn't.  At 320 pixels the chooser's toolbar doesn't fit beside Look In and
  goes into its overflow chevron.
- A picture in direct colour drawn on a canvas (a canvas is the window palette's entries only: a
  [`CWinHCP65View`] shows one).  A view's frame in direct colour or a palette of its own hasn't been shown on the
  machine (the test's is the window palette's), nor a component over a view, nor a frame sized to its view.
- Where two smooth edges meet in a transparent canvas, the one that covers more of the pixel stays: they aren't
  mixed.
- No sound factory.
