# The Screen

The screen is the picture the computer shows.  It belongs to the kernal, which draws it on the
Video Board.  A program asks the kernal for it with the screen calls in `HCP65User.h`, and doesn't
open the Video Board itself.

## Text and pictures

The screen shows the [console](console.md)'s text until a program sets a mode.

- `KernalScreenSetMode(mode)` makes the picture the program's: 640x480, 800x600, 1024x768 or 320x240
  ([`KERNAL_SCREEN_320_240`]: 640x480's signal with each pixel shown as four).
- [`KernalScreenSetText()`] gives it back, and the console's text starts again, blank.
- The picture also goes back to the console when the program ends.
- The program's [palettes](#palettes) and [direct colour](#direct-colour) go back with it.

While a program has the picture, what is written to the console isn't shown.  The keyboard still
works, and is lent with the picture: the console closes the PS2 Board's port 1 when a program takes the
picture, so that program can open it and read the keys' codes (a key let go, held keys), and the console
takes it again the next time something is read from it, if no program has it open then
([`CKernalConsole::SetGraphics`]).  A program that gives the picture back still holding the keyboard leaves the
console's input on the UART Board's TTL port, if there is one, while it holds it; the console asks for the keyboard
again each time it is read or written, and once it has it lets the UART's port go, unless its output is there too
([`CKernalConsole::RetakeKeyboard`]).  Only one program has the picture at a time: another gets
[`KERNAL_DEVICE_IN_USE`], and a call that needs a mode before one is set gets [`KERNAL_DEVICE_NOT_OPEN`].

## The pointer

The pointer is the mouse in the PS2 Board's port 2, read by the kernal for the program with the
picture.  The kernal reads it as it moves, so nothing is lost while the program is busy drawing.

| Call | What |
|---|---|
| [`KernalScreenStartPointer()`] | Puts it in the middle of the picture, the first time, and starts the mouse if the kernal didn't at boot. |
| `KernalScreenGetPointer(&x, &y)` | Where it is in the picture. |
| `KernalScreenReadPointer(events, max, &read)` | Up to `max` of what the mouse did since the last read, oldest first, without waiting. |
| `KernalScreenShowPointer(show)` | Shows it, or hides it. |
| `KernalScreenSetPointerImage(image, x, y)` | Its image: one of the program's ([`KernalScreenAddImage`]), the pixel at (`x`, `y`) at the pointer's place; image 0 is the kernal's arrow. |

- The kernal starts the mouse at boot, if one is plugged into port 2 of MPU0's PS2 Board: it resets
  it, asks for its wheel and keeps port 2 from then on, so no program can open the port.  A program's
  start then doesn't wait for the mouse.
- Without a mouse at boot, [`KernalScreenStartPointer`] starts one plugged in since.  With nothing
  plugged in it gives up at once, [`KERNAL_DEVICE_FAILED`]; for something that isn't a mouse it can take
  up to two seconds.  [`KERNAL_DEVICE_IN_USE`] while a program has port 2 open, and
  [`KERNAL_DEVICE_NOT_FOUND`] without a PS2 Board on MPU0.  Once started, no program can open port 2.
- The pointer starts in the middle of the picture and moves a pixel for each of the mouse's counts.
  It stays in the picture, and stays where it is when the mode changes or the picture changes hands
  (or the nearest place, in a smaller mode).
- On Mainboard Full the pointer is MPU0's, as the picture is: a program on MPU1 or MPU2 uses it as one
  on MPU0 does, its calls carried to MPU0.  The mouse was started at boot, so its first start doesn't
  wait for it; only a mouse plugged in after boot is started then, and the other processors' calls to
  MPU0 wait while it answers.
- An event ([`SKernalPointerEvent`]) is how far the mouse moved, in its counts, down the screen for
  `iY`; the wheel's turns, towards the hand for more; the buttons after it; the buttons that went
  down and up ([`PS2_MOUSE_PACKET_LEFT`], `_RIGHT` and `_MIDDLE`); and the pointer's place when it
  happened, after its movement (`iPlaceX` and `iPlaceY`), so a click is taken where it was made
  however late it is read.
- The kernal keeps 16.  A movement with no change of the buttons is added to the last event if that
  had none either (its place then the last movement's), so the clicks come in order and the movement
  between them is added up.  When 16 are waiting, what comes is added to the last.
- Events wait while no program has the picture.  Those waiting when the picture goes back to the text,
  or when another program sets a mode, are dropped.
- The calls are the picture's: [`KERNAL_DEVICE_NOT_OPEN`] for a program without it, or before the
  pointer is started (but for [`KernalScreenSetPointerImage`]).

The kernal draws the pointer in the frame shown, at the vertical blanks, as it moves: a program
doesn't draw it, and never finds it in the frame it draws (it is put in the frame a flip shows, and
taken out again after).

- It is hidden until the program shows it, and hidden again, with the arrow its image, when the picture
  changes hands or goes back to text.
- An image is transparent and not direct colour, at most 16 by 16 ([`VIDEO_POINTER_MOST`]), and
  drawn with its palette, or palette 0 if it has none.  The kernal copies it.
- The kernal moves it in the blank, so its image must be one it can move in a blank of the mode: up
  to 16 by 16 in 640 by 480 and 320 by 240, 10 by 10 in 800 by 600 and 11 by 11 in 1024 by 768 at
  the board's 20MHz (the blank's cycles follow the processor's clock, which the kernal measures).
  [`KERNAL_DEVICE_BAD_ARGUMENT`] for one it can't (or a hot spot outside it), and a mode that can't
  move the image the program gave has the arrow again.
- A blank whose interrupt comes too late for a move is passed over, and the pointer moves at the
  next.  In 800 by 600 and 1024 by 768, whose blanks are short, that is more often.

## Drawing

The picture is two frames: one is shown while the other is drawn.

| Call | What |
|---|---|
| `KernalScreenGetSize(&width, &height)` | The mode's size. |
| `KernalScreenBlit(&blit)` | Draws an image: see [Blits](#blits). |
| `KernalScreenWrite(offset, source, length)` | Pixels into the frame being drawn.  The pixel at (x, y) is at y x width + x. |
| `KernalScreenRead(offset, dest, length)` | Pixels back from it. |
| [`KernalScreenFlip()`] | Shows the frame that was drawn, at the next vertical blank. |
| `KernalScreenWaitBlank(ticks)` | Waits for the next vertical blank. |
| `KernalScreenFill(x, y, width, height, pixel, direct)` | Makes a rectangle one pixel: see [Fills and copies](#fills-and-copies). |
| `KernalScreenRequestPalette(&palette)` | A palette of the program's own: see [Palettes](#palettes). |
| `KernalScreenReleasePalette(palette)` | Gives it back. |
| `KernalScreenSetColours(palette, record)` | A palette's colours from an SFT palette record (below): its colours at its indices, the rest left as they were.  The palette must be the program's. |
| `KernalScreenSetPalette(palette)` | The palette each pixel drawn from now on takes. |
| `KernalScreenWriteNumbers(offset, source, length)` | Palette numbers into the frame being drawn, one for each pixel, at the pixels' offsets. |
| `KernalScreenReadNumbers(offset, dest, length)` | Palette numbers back from it. |
| [`KernalScreenStartDirect()`], [`KernalScreenStopDirect()`] | Direct colour on and off: see [Direct colour](#direct-colour). |
| `KernalScreenAddImage(pixels, width, height, flags, palette, &image)` | A handle to an image in the program's memory: see [Images](#images). |
| `KernalScreenRemoveImage(image, &pixels)` | Takes the handle back, and says where the image is. |

A pixel is a byte, and beside it the number of its palette.  The colour it shows is that entry of that
palette, and there are 128 palettes.

The screen calls are one kernel call (COP 14) with a block of arguments ([Kernel Calls](kernel-calls.md)).
[Sprites](sprites.md) is how to draw a moving picture with them.

`sprites` in the shell (`HCP65/Sprites`) draws with them:

- a stage (`\SPRITES\STAGE.SFT`, an opaque 640 by 400, made an [image](#images));
- Maki standing on it (`\SPRITES\MAKI.SFT`, a container of her palette, which goes in a palette it
  asks for, and her transparent frames: standing and six walking, each way);
- letters blitted from the console's font;
- with a Graphics Board, Maki small above the stage too, facing each way:
  [scaled and mirrored blits](#scaled-and-mirrored-blits) of an image of her first frame;
- the flower at the stage's bottom right (`\SPRITES\FLOWER.SFT`, cut from the stage by
  `Images/MakeFlower.py`), in front of her: it is drawn again over her while she is across it.

The first SNES controller of an LCD and SNES Board walks her left and right.  Each frame it draws the
stage again only where she was in the frame being drawn: of each of her rows, from her first pixel to
her last (a blit with [`KERNAL_BLIT_SPANS`], below).  Then it draws her and flips the frames at the
vertical blank.

It draws a frame in about 12.5ms on the emulator's 20MHz processor, so she walks a step (3 pixels)
every frame, 60 a second.  Escape ends it.

## Palettes

The board's 128 palettes are the kernel's to give.

- Palette 0 ([`KERNAL_SCREEN_WINDOW_PALETTE`]) is the [window palette](#the-window-palette).  It is
  loaded at each mode.  Any program draws with it and none changes it.
- [`KernalScreenRequestPalette`] gives the program a palette of its own: the lowest free number, from
  1.  Only then can it change the palette's colours: [`KernalScreenSetColours`] is
  [`KERNAL_DEVICE_BAD_HANDLE`] for a palette the program doesn't hold.  When none is free the request
  is [`KERNAL_DEVICE_NO_HANDLES`].
- [`KernalScreenReleasePalette`] gives one back.  The pixels drawn with it stay on the screen, and
  change colour when the palette is given again: clearing them is the program's.
- Only the program with the picture holds palettes.  They all go back when it gives the picture back
  or ends: text's colours are the palettes, so nothing of them is left.

[`KernalScreenSetPalette`] sets the palette number each pixel drawn from then on takes;
[`KERNAL_SCREEN_NO_PALETTE`] leaves pixels the number they have.  [`KernalScreenWriteNumbers`] and
[`KernalScreenReadNumbers`] write and read the numbers themselves, whatever is set.

### The window palette

Palette 0 holds what windows and their components are drawn in, so that every program's windows
look alike and none spends a palette on them.  `HCP65VideoBoard.h` has its layout:

| Entries | What |
|---|---|
| 0 | Black. |
| 1 to 63 | A window theme's colours: WindowLib's [`EThemeColour`], in its order.  [`VIDEO_WINDOW_COLOUR`]`(TC_Panel)` is the panel colour's entry.  They are the Jewel dark theme's. |
| 64 to 255 | The colours of text's edges: six for each of 32 pairs of a text colour on a background. |

Text has smooth edges: a pixel half covered by a letter is a colour half way between the
background and the text.  A palette can't mix two colours, so the colours between are entries of
their own.  A pair has six, evenly spaced, nearest the background first:
[`VIDEO_WINDOW_EDGE`]`(pair, level)`, level 1 to 6.  With the background and the text themselves that
is eight levels to an edge.  [`VIDEO_WINDOW_PAIRS`] lists the pairs, chiefly text, bright text, dim
text and icons on the panel, the editor, the menu bar, a hovered row and a selection, and the success,
failure, warning and accent colours on the panel and the editor.  Text in a pair that isn't listed has hard
edges: a pixel is the text if the letter covers half of it or more, else the background
([`CWinHCP65Colours::Edge`]).

### Direct colour

With direct colour a pixel's palette number and index together are its colour, with no palette to
load: 28,672 colours.

- [`KernalScreenStartDirect`] fills palettes 16 ([`KERNAL_SCREEN_DIRECT_PALETTE`]) to 127 with a ramp
  of every colour of 32 reds, 32 greens and 28 blues.  It is [`KERNAL_DEVICE_IN_USE`] while a program
  holds one of those palettes: a held palette is never moved.
- A direct pixel is a word: red in bits 0 to 4, green in bits 5 to 9 and blue plus 4 in bits 10 to
  14.  [`KERNAL_SCREEN_PIXEL`]`(red, green, blue)` makes one from those levels and
  [`KERNAL_SCREEN_RGB`] from a colour's 0 to 255 each.  Its low byte is the pixel and its high byte
  the pixel's palette number.
- While it is on, [`KernalScreenRequestPalette`] gives only palettes 1 to 15.  A word under
  `KERNAL_SCREEN_PIXEL(0, 0, 0)` is still a palette's pixel, so both kinds are in one picture: a
  direct view with windows around it.
- [`KernalScreenStopDirect`] ends it.  It isn't a mode's: it stays through a change of mode, and ends
  with the picture.

A program draws direct pixels as two writes ([`KernalScreenWrite`] with no palette set, then
[`KernalScreenWriteNumbers`] at the same offset), as a [direct fill](#fills-and-copies), or as a
[direct colour image](#images).

Blue has fewer levels than red and green: 32 by 32 by 28 colours is what the 112 palettes hold.

## Blits

A blit draws an SFT image from the program's memory with its top left at an x and y, which can be
off the picture.

SFT is the image format CommonLibraries' SupportLib reads and writes (`SFTReader`, `SFTWriter`);
`HCP65SFT.h` has it for a program.  A file is a record: an image, a palette, or a container of
them.  Every record starts with the same four bytes: the magic number `SF`, the layout's version
([`SFT_VERSION`], 1) and its type.  A record of another version isn't read, and isn't drawn.

- **Opaque** images are a width and height, then their rows.
- **Transparent** images are a width and height, then one byte codes: 1 to 127 draws that many
  pixels, which follow; `$80` + *n* - 1 skips *n* pixels across (up to 64); `$C0` + *n* - 1 moves
  *n* rows down (up to 32); `$E0` + *n* - 1 is a mixed run of *n* pixels (up to 32), which follow,
  of which those that are 0 aren't drawn; 0 ends the image.  What isn't drawn stays as it was, so
  they are for sprites, pointers and glyphs.  A mixed run is a run with short gaps in it, which a
  blitter draws as one copy that leaves a colour out; the console's font has one for each row of a
  glyph.
- **Palettes** are a first index and a count of colours (1 to 256, none past index 255), a hash,
  then that many reds, greens and blues.  Most palettes are smaller than 256: several small ones
  can share one of the board's palettes at different indices.  The hash is FNV-1a of the first
  index, the count and the colours ([`SFTPaletteHash`]): palettes with the same hash are very likely
  the same, so images that use them can share one of the board's palettes.
- **Containers** hold many records in one file.  A palette is the palette of the images after it,
  up to the next.  [`SFTContainedImage`] finds an image by its number (palettes aren't counted) and
  [`SFTContainedPalette`] its palette.

`PNGToSFT` (CommonLibraries' `Tools/PNGToSFT`) makes a container from pictures on the computer
the HCP65 is programmed from (PNG, BMP and the others SupportLib reads): one palette for all of
them, then each picture as an image.  The palette is the pictures' own colours if there are few
enough, else as many as `--colours` allows (256, or 255 when a picture has transparent pixels),
chosen by median cut: the colours are split at the middle of the channel they spread over most
until there are enough, each palette colour the mean of its share, and each pixel is the nearest.
There is no dithering.  A pixel less than half opaque is transparent, which is index 0, so the
colours are from index 1 then; `--merge` is the widest gap a transparent image's runs are joined
across.

```text
PNGToSFT --merge 8 MAKI.SFT MakiStand.png MakiWalk.png
```

What the blit takes ([`SKernalBlit`]):

| Field | What |
|---|---|
| `uiImage`, `uiSize` | The image and how many bytes it is.  No more than that is read. |
| `iX`, `iY` | Where its top left goes.  What is off the picture isn't drawn. |
| `uiFlags` | [`KERNAL_BLIT_CLIP`] draws only inside the clip rectangle; [`KERNAL_BLIT_SPANS`] as well draws an opaque image only inside a span of each of its rows. |
| `iClipLeft` to `iClipBottom` | The clip rectangle, up to but not including its right and bottom. |
| `uiSpans` | With [`KERNAL_BLIT_SPANS`], two words for each row of the clip rectangle from its top: the first pixel across it drawn and the one just past the last (the same for none). |

The spans are how a sprite's old place is drawn again from a picture: of each of its rows, only from
its first pixel to its last, one copy a row rather than the sprite's whole rectangle.

An SFT pixel is an index into its palette.  An image with no palette before it has pixels that are
colours, with red in bits 0 to 2, green in bits 3 to 5 and blue in bits 6 and 7: [`SFTColours`] makes
the palette record that shows them as they are.

What isn't an image, or is cut short, is [`KERNAL_DEVICE_BAD_ARGUMENT`].

The Video Board's driver draws a blit as copies in main memory, one for each run of the image's
pixels inside the clip rectangle.  With a Blitter Board in the computer (its driver is
`\OS\Drivers\BLITTER.DRV`) the longer copies are the board's: it copies a byte in two processor
cycles, and leaves a mixed run's transparent pixels out itself, but its registers take time to
write, so the processor makes the copies under 15 pixels (9 of a mixed run).  Without a board the
processor makes them all, and what is drawn is the same.  Without a board a transparent image that
is all on the picture and in one bank of the program's memory, and spans, are drawn by the driver's
assembly (`VideoBoardBlit.asm`), a run or a row of 8 pixels or more with one `MVN`.

The console's text uses the board the same way: the processor draws a glyph's runs, which are
short (the board would draw one of eight pixels or more), and the board clears a row, or the
screen, a line at a time from a line of zeros the driver keeps in main memory.

## Images

An image is a picture of a width by a height of pixels, a byte each, a row after another, in the
program's own memory.  The program gives the kernel a handle to it ([`KernalScreenAddImage`]) and
blits it by the handle: [`KERNAL_BLIT_IMAGE`] in the blit's flags, the handle in `uiImage`.  Its rows
are flat, which is what the boards copy from: a row inside the clip rectangle is one copy.  Clipping
and spans are as for an SFT image.

[`SFTImageMake`] (`HCP65SFT.h`) makes one from an SFT image: it allocates the image's bytes, unpacks
the SFT into them and gives the kernel the handle.  The program can free the SFT then, and blits
from the image from then on.  [`SFTImageFree`] takes the handle back and frees the image.

| Flag | What |
|---|---|
| [`KERNAL_IMAGE_TRANSPARENT`] | Its pixels that are 0 aren't drawn (an SFT's transparent image's undrawn pixels are 0). |
| [`KERNAL_IMAGE_DIRECT`] | A [direct colour](#direct-colour) image: two planes, its pixels' low bytes and then, a width by a height later, their high bytes.  It is drawn whatever palette is set.  It can't be transparent, scaled or mirrored ([`KERNAL_DEVICE_BAD_ARGUMENT`]). |

An image has the palette its pixels are drawn with, or [`KERNAL_SCREEN_NO_PALETTE`] for the one set
by [`KernalScreenSetPalette`], which a blit of an image with its own palette puts back after it.

The image stays the program's memory: the kernel only keeps where it is, its size, its flags and its
palette.  It is found again at each blit, so its rows can cross from one of the program's banks to
the next, which needn't be next to it in main memory: such a row is a copy from each.  If the
program frees or changes the memory while it has the handle, what is drawn is whatever is there; if
the program no longer has the bank, the blit is [`KERNAL_DEVICE_BAD_ARGUMENT`].

There are [`KERNAL_SCREEN_MAX_IMAGES`] (64) handles for all the programs together; the next is
[`KERNAL_DEVICE_NO_HANDLES`].  A program can have images without having the picture, and its handles
go when it ends.  A handle that has been taken back, or is another program's, is
[`KERNAL_DEVICE_BAD_HANDLE`]: each handle is the entry's number and a count of the times it has been
used, so an old handle doesn't reach a newer image.

Without a Blitter Board a transparent image is slower than the same picture as an SFT: each of its
rows is a copy that looks at every byte, where the SFT's runs copy only what is drawn.  On the
emulator Maki's 84 by 182 frame takes about 455,000 cycles as an image and 144,000 as an SFT, so
`sprites` draws her frames as SFTs.  With a Blitter Board a row of an image is one of the board's
copies, where an SFT's row is one for each of its runs.  An opaque picture costs the same either
way.

## Scaled and mirrored blits

An image can be drawn at another size: [`KERNAL_BLIT_SCALED`] in the blit's flags, and the size in
`uiWidth` (1 to 27648) and `uiHeight` (1 to 32767).  Each pixel drawn is the image's nearest one: pixel *d*
of *n* drawn from *s* is (2*d* + 1) × *s* / 2*n*, rounded down, across and down.  So twice the size
draws each pixel twice, half the size every other one.  [`KERNAL_BLIT_MIRROR_X`] draws the image right
to left and [`KERNAL_BLIT_MIRROR_Y`] bottom to top, scaled or not.  Clipping is as for any blit;
spans aren't used.  A transparent image's 0s aren't drawn.

They are the [Graphics Board](#the-graphics-board)'s: without one (or its driver) the blit is
[`KERNAL_DEVICE_NOT_FOUND`].  On Mainboard Full it may be any processor's, and with more than one they
share the rows.  Each drawn row inside the clip rectangle is one copy, from the image row
nearest it, through the board's offsets for the drawn width.  The driver writes the offsets only
when the image's width, the drawn width or the mirroring changes, so a sprite drawn many times at
one size costs the table once.  (Drawn wider than 1,024 it has offsets only for the pixels inside the
clip rectangle, and they change as it moves.)  A row of the image that crosses from one of the program's banks to
the next is two copies.  An SFT can't be scaled ([`KERNAL_DEVICE_BAD_ARGUMENT`]): make it an
[image](#images) first.

On the emulator a scaled blit costs about 15,000 processor cycles, the kernel call itself
included, and about 300 more for each row drawn, plus the board's two cycles for each pixel (the
processor waits for it): the rows in each bank of the image are drawn by one assembly loop, which
sets only each row's source and destination.  A row that crosses a bank costs about 3,000.

## Fills and copies

`KernalScreenFill(x, y, width, height, pixel, direct)` makes a rectangle of the picture one pixel.
What is off the picture isn't drawn.  Without `direct` the pixel's low byte is drawn, with the
palette set.  With it both bytes are: a [direct pixel](#direct-colour), whatever palette is set.

A program that draws in a buffer of its own, and blits that, has the same help for its buffer:

- `KernalScreenCopyMemory(dest, source, length)` copies bytes of the program's memory.  The two
  mustn't overlap.
- `KernalScreenFillMemory(dest, value, length)` makes them one value.

Memory the program hasn't, or that is in its [low banks](memory.md#low-banks), which the boards
can't reach, is [`KERNAL_DEVICE_BAD_ARGUMENT`].

They are blits ([`KERNAL_BLIT_FILL`], [`KERNAL_BLIT_DIRECT`], [`KERNAL_BLIT_MEMORY`]), and the boards'
work when there is one:

| | Graphics Board | Blitter Board only | Neither |
|---|---|---|---|
| A fill | The board's: every byte is read from one source byte, through offsets that are all 0. | The board copies a line of the value. | The processor copies a line of the value. |
| A copy | The board's, as a [plain copy](#the-graphics-board) (the Blitter Board's, if both are there). | The board's. | The processor's. |

One of a fill's copies is at most 1,024 bytes; rows of the picture's whole width are filled as one
run.

On Mainboard Full each processor can have one of these boards, and they are the whole computer's, whichever
processor the program runs on.  A copy, a fill or an image is cut into jobs of at most 2,048 bytes, each row
counted as 80 bytes more, and every job but the last is given to a processor whose board is free; MPU0's board,
when it has one, makes the last ([`KernalShareRows`]).  So one of more than about 2,048 bytes is shared, and one
that fits in a job is MPU0's.  A plain copy of 512 bytes or more is shared as well when the drawing has more copies after it,
and a shorter one is always MPU0's, as giving it away takes as long ([`KERNAL_COPY_SHARE_LEAST`]).  With three
boards a whole picture is drawn in about three fifths of the time.  There is nothing for a program to do.

## The Video Board's driver

The kernel draws through the Video Board's driver (`\OS\Drivers\VIDEO.DRV`, `HCP65/Drivers/VideoBoard`),
and `HCP65VideoBoard.h` has its units and controls for a program that opens the board itself.

- The driver, not the kernel, keeps who holds each palette, loads the window palette at each mode
  and direct colour's ramp when it starts, and frees every palette when text starts or the board is
  turned off.  The kernel's part is to pass the screen's calls on with the program's number.  The
  kernel's image has no room for the table; the driver is loaded from the card and has its own.
- 320x240 is 640x480's signal with the board's shift pattern showing each pixel twice and each row
  at two lines of the row table.  Text has the first three modes only.
- A direct colour image is two flat blits: its first plane to the pixels with the board's palette
  write off, its second to the palette numbers.

`vidtest` (`HCP65/VideoTest`) checks the driver's controls and the screen's calls, and
TestHCP65Lib's kernal tests run it with neither copying board (`Video`) and with both (`Blitter`).
The `LowBanks` test's program, `LowBanksTest`, draws images with a Graphics Board alone.

## The Blitter Board

The board copies bytes from one place in main memory to another, as the main bus's master: a read
then a write for each, two processor cycles a byte.  The processor mustn't touch main memory until
the copy is done.  Its registers, from `$400` in its slot:

| Offset | Write | Read |
|---|---|---|
| 0 | Flags: bit 0 transparency, bit 6 enable, bit 7 interrupt enable | Flags: bits 0 to 5, bit 6 enable, bit 7 interrupt pending |
| 1 | Clear interrupt | |
| 2 | Transparent colour | Transparent colour |
| 4, 5, 6 | Destination address: low, high, bank | |
| 7 | Start | |
| 8, 9, 10 | Source address: low, high, bank | |
| 12, 13 | Count start: low, high | The count: low, high (the high byte is kept as the low is read) |
| 14, 15 | Count stop: low, high | |

Start loads the count with its start and copies bytes, stepping the count and both addresses, until
the count is its stop: stop less start bytes.  The addresses are left just past the last byte.  With
transparency on, a byte that is the transparent colour is read but not written.  The bytes go in
order, lowest first.

The emulator's board is the board as it is meant to work; the schematic as drawn has faults.

## The Graphics Board

The Graphics Board is a Blitter Board whose source bytes needn't be in order, for drawing a sprite
stretched, shrunk or backwards.  The destination steps a byte at a time as the Blitter Board's does,
but each byte is read from the source address plus an offset, which the board looks up by the count
in a table the processor has written.  The offsets 0, 0, 1, 1, 2, 2... draw a row twice as wide;
0, 2, 4... half as wide; 7, 6, 5... backwards.  A table is for a scale, not for a sprite: the source
address is set to each row's first byte, and as the count has a start, several tables can be kept
at once.

Its registers are the Blitter Board's, at the same offsets, with these differences:

- The source address (8, 9, 10) can be read as well as written.  A copy doesn't change it, and a
  reset doesn't clear it.
- The count is 15 bits: bit 15 of its start and stop is ignored, and it wraps from 32767 to 0.

The offsets are 16 bits and unsigned, so a byte is read from at most 65535 past the source address.
They are device RAM: the low byte of the offset for count *n* is at `$08000` + *n* in the board's
slot and its high byte at `$10000` + *n*.  The processor has them while no copy is under way.

The board's driver, `GRAPHICS.DRV`, enables it for the kernel, and the Video Board's driver draws
[scaled and mirrored blits](#scaled-and-mirrored-blits) with it.

With no Blitter Board in the computer the Graphics Board makes the plain copies too: a blit's runs,
a glyph's, and the clearing of a row of text.  Its driver writes the first offsets once, and nothing
writes them again:

| Counts | Offsets | For |
|---|---|---|
| 0 to 4095 | 0, 1, 2... | A plain copy: with these the board is a Blitter Board. |
| 4096 to 5119 | All 0 | A [fill](#fills-and-copies): every byte read is the source's first. |
| 5120 to 6143 | The kernel's, as the Video Board's driver asks | Scaled and mirrored blits. |
| 6144 to 32767 | Not used | |

The driver gives the kernel the board as its blitter as well, so the kernel's copy, which writes a
Blitter Board's registers and leaves the count's start at 0, needs to know nothing of it.  A copy
that starts its count elsewhere (a scaled blit, a fill) puts the start back to 0 after it.  A plain
copy is at most 4,096 bytes.  A Blitter Board, when there is one, is the kernel's blitter instead.

As the Blitter Board's, the emulator's Graphics Board is the board as it is meant to work.
