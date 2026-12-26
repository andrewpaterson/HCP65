# Drawing a Mesh on the Coprocessors

Raster65Lib draws a skinned, textured, lit mesh at 320 by 240 in direct colour on the Coprocessor Board's four
W65C816s.  It was built for the DRG viewer, to show the small Goober walking, and is the start of a general renderer.
The host makes the tables from a scene; a geometry coprocessor turns the vertices, divides the rows the mesh covers
into bands and sorts the triangles among them; pixel coprocessors fill the bands.

## What it is built from

| Part | Does | Where it runs |
|---|---|---|
| [`CRaster65Mesh`] | Makes a mesh's tables from an instance's mesh: its vertices as bytes from their bones, its triangles, its texture, and the turntable that fits it on the screen. | The host, once. |
| [`Raster65BakeBones`] | A pose's bones, baked: each bone's turn, the same as matrix bytes with its scale in, and where it puts its centre. | The host, for each pose. |
| [`Raster65MakeView`], [`Raster65BoneWords`] | The eye and the light for the turntable's angle; a pose's bones turned for it into the vertex stage's words, in whole numbers. | The host, each frame. |
| [`Raster65Geometry`], [`Raster65GeometryAssembly`] | The vertex stage: every vertex skinned, lit and projected into [`SRaster65Vertex`]. | The geometry coprocessor. |
| [`Raster65Bin`], [`Raster65BinAssembly`] | The rows the mesh covers divided into bands with as much drawing in each, and the triangles that face the eye into the list of each band they have rows in. | The geometry coprocessor. |
| [`Raster65FindClear`], [`Raster65ClearBand`], [`Raster65ClearBandAssembly`] | What of the band's tables must be cleared, and that cleared. | A pixel coprocessor. |
| [`Raster65Band`], [`Raster65BandAssembly`] | A band's triangles set up and filled: depth, texture and light. | A pixel coprocessor. |
| [`SRaster65GeometryJob`], [`SRaster65PixelJob`] | The two programs' job blocks, which the host and the coprocessors share. | Both. |
| [`CRaster65Host`] | The host's side of the board: loads the two programs, writes a mesh's tables into them, and draws a frame from a pose's bone words. | The host, on the HCP65. |

Each stage is written in C, the reference, and in W65C816 assembly too: the assembly gives the same bytes as the C.
The C runs on the PC as well ([`CRaster65Mesh::Load`] puts the tables where it reads them), to make the frames the
tests compare.  `Raster65Band.asm` is written by `Raster65Band.py`, which unrolls
the spans; `Raster65Geometry.asm`, `Raster65Bin.asm` and `Raster65Clear.asm` are by hand.

## Split between the coprocessors

Geometry coprocessors hold the meshes and write the screen's triangles by band; pixel coprocessors hold the textures
and fill.  Each coprocessor has its own 1MB, so a table is where the stage that reads it runs: the geometry program
has the mesh's items, vertices and bones; the pixel program has the texture and the light tables; both have the
screen's vertices, the triangles and the bands' lists, which the host copies from one to the other.  The programs are
resident (HCP65/Coprocessor's job loop): `Raster65GeometryMain.cpp` and `Raster65PixelsMain.cpp`, built as
`r65geom.cop` and `r65pix.cop` by the projects in Raster65Lib's `Programs`.  Their first job makes the tables they make themselves (the
depth reciprocals; the reciprocals and the light tables) and points the job block at the tables the host writes, so
the host finds them without the programs' symbols.

The rows the mesh covers are a band for each pixel coprocessor ([Bin](#bin)).  A pixel program draws its
band into a band of colours and depths, cleared first, and leaves the colours for the host as the two planes of a WinHCP65Lib view's frame
([`CWinHCP65View::SetFrame`]): the pixels' low bytes, the indices, and their high bytes, the palette numbers.  The band
writes both bytes as it draws a pixel, which costs the busiest band about 0.13M cycles; splitting a band of colour
words afterwards, in C, cost 2.1M.

## Vertex stage

A vertex's position is kept as three bytes from the centre of each bone that moves it (an item), so a bone's matrix
is nine bytes and each product is one read of the maths tables' `MathMult`: there is no multiply on the W65C816 to
call.  A bone's items are kept together (a run), so the stage turns every item by its bone first, then makes each
vertex from its heaviest bone's item and the others' weighted towards theirs.  A byte b is kept as b + 128 (the
table's unsigned operand), and each sum is corrected for it; a matrix byte of 128 or more is a flag that chooses the
signed half of the table.

The stage's rules:

- **Weights** are bytes adding up to 256, the remainder going to the heaviest; another bone's weight is at most 127.
  A vertex with no weights gets a bone of its own that leaves it where it was bound.
- **A bone's box**: its items' step is its half size over 127, but no larger than lets its matrix bytes stay bytes,
  so an item is never clamped (the small Goober clamps none).
- **The light** is from the vertex's heaviest bone's turn of its normal, plus an ambient of 64 of 256, at most 247.
- **Projection** is by a table of 4,096 depth reciprocals for the focal length, made on the coprocessor.
- **The turntable** turns about the middle of the posed bounds, which fit nine tenths of the screen however the mesh
  is turned; the farthest point is 24,000 view units away, so every depth fits 16 bits.

## Bin

A triangle is drawn only when every corner is on the screen and between 256 and 32,767 view units away, and it faces
the eye (its area, with y down, is negative).  There is no clipping: a triangle with a corner off the screen is left
out.

The bin also divides the rows with something in them, from the first drawn triangle's to the last's, into three bands,
one for each pixel coprocessor, with about as much drawing in each ([`SRaster65Bands`]).  Nothing is cleared, read back
or shown above or below them, and it gives the columns covered too, for what is cleared and shown.  It adds up
what each row costs to draw: clearing it, and for each triangle in it a row's own cost and an even share of the
triangle's pixels, which are its area, with its set-up charged to its first row.  A triangle that crosses from one band
into the next is set up in both, so a band costs its rows and the set-ups of those that cross into it: the middle band
has two such edges and the others one.  A band ends at the edge of a row nearest to where it costs as much as each of
those after it would.  A band has at most [`RASTER65_BAND_ROWS`] rows, as its depths are reached with 16 bit offsets;
when that decides the last band's, the first two share what is left.

The costs ([`RASTER65_COST_TRIANGLE`] and the others) are the band assembly's, about 64 cycles a unit, whatever the
mesh.  They are from the cycles of 288 bands (2026-12-16): 64 of Goober's poses and angles, and 32 screens of
triangles made at random, 5 to 225 pixels across, half of them crowded to the top.  They are 2% out for Goober's and 9%
for the others'.  Fitted to Goober's alone a cleared strip came out at nearly twice what it costs, and the others' were
17% out.

The bands' rules:

- **This frame's triangles say where the edges go**, not the last frame's cycles, so the PC's C puts them in the same
  places and every byte can still be compared.  A triangle's values at a band's first row are worked out there and not
  stepped to, so an edge elsewhere would change a few pixels.
- **One band a coprocessor**, not smaller ones handed out as coprocessors come free: each edge has the triangles that
  cross it set up once more (858 set-ups of the test's pose's triangles with three bands), and each
  band handed out is a stop, a copy and a start of the host's.

The assembly (`Raster65Bin.asm`) takes 1.02M cycles where the C takes 2.77M, about a quarter of the geometry's time.
It looks at each vertex once, not at each triangle's corners, and keeps the positions in a bank of tables of its own.
Which way a triangle faces, and its area, is the difference of two products of its edges: for half of those that face
away the edges' signs alone say it, and for nearly all the rest each product is of two bytes, one word read from the
maths tables.  One pass over the triangles drawn makes the three lists.  The geometry program has a job that runs the bin
alone ([`RASTER65_GEOMETRY_BIN`]), which the test gives triangles made at random, small, large and over the screen's
edges, and the most a mesh may have.

## Band

A band's depths and colours are cleared before it is drawn, 1,280 bytes for a whole row, so only what must be is:
its depths in the columns the mesh covers, and its colours there and where the coprocessor's last band was
([`SRaster65Clear`]).  Its colours were black when the program started, so they are black everywhere else, and the
host can read whole rows.  It is done in strips of 16 columns, whose stores `Raster65Clear.asm` writes out: 3 cycles a
byte, and a fifth more for the rows, where the C's [`memset`] is about 4.

The long edge (top to bottom) carries x, depth, UV and light down the rows, and a span is drawn from it towards the
other edge, so the steps across are the same whichever side it is.  A step is one multiply by a reciprocal; the long
edge's values level with the middle corner are found with an 8 bit fraction.  A pixel nearer than the band's depth
there takes the texel at its UV, lit by the light tables: a level (0 to 31) by a texel's 5 bit channel gives the
channel lit, already in its place in a direct colour pixel (red in bits 0 to 4, green 5 to 9, blue in 28 levels plus 4
in 10 to 14).  The texture is three 64KB planes, so a texel's address is its v's whole part then its u's.

## Measured

TestRaster65 (TestHCP65Lib, Release x64, 2026-12-18) draws the small Goober (1,532 triangles, 1,346 vertices, 67
bones, cooked without tangents as no bumps are drawn) at a step of his walk on the emulated board, the geometry on
coprocessor 0 and the bands on 1 to 3, and compares every byte with the C on the PC:

| Job | Assembly | C |
|---|---|---|
| The geometry (vertex stage and bin) | 3.71M cycles | 11.45M |
| The bin alone | 1.02M | 2.77M |
| Rows 47 to 91 (328 triangles) | 3.45M | 5.50M |
| Rows 92 to 131 (264 triangles) | 3.30M | 5.47M |
| Rows 132 to 199 (279 triangles) | 3.24M | 5.13M |
| The reciprocals; the pixel tables (once) | 2.51M; 5.86M (C) | |

With four bands of 60 rows (2026-12-16, the small Goober DRGShrink made before edge collapse kept a face of every
part) the busiest was 5.45M cycles and the others 0.88M, 3.72M and 0.74M.  At 40MHz the longest job is the geometry,
93 ms, and the longest band 86 ms: about 11 frames a second before the host's copying.

## On the HCP65

[`CRaster65Host`] drives the board through HCP65/User's [`CCoprocessor`].  [`CRaster65Host::Open`] has four
coprocessors allocated ([`CCoprocessor::Allocate`]: whichever are free, or none), loads the geometry program onto the
first and the pixel program onto the other three and runs their first jobs side by side; [`CRaster65Host::Load`]
writes a mesh's tables where those jobs said.  [`CRaster65Host::Unload`] gives up a mesh and frees its buffers but
keeps the coprocessors, so no other program can take them between two meshes; [`CRaster65Host::Close`] gives them
back.  A frame is a call of
[`CRaster65Host::NextFrame`], and three frames are under way at a time, so that all four coprocessors run while the
host works.  Each call is given the bone words of frame N + 2 and gives back the pixels of frame N:

1. It waits for frame N + 1's geometry, which the last call started, and reads its screen's vertices, its bands and
   their lists into the host's memory.
2. It writes frame N + 2's bone words and starts its geometry.
3. For each pixel coprocessor in turn it waits for its band of frame N, reads its two planes into the view's frame,
   writes it N + 1's screen and its own band's list, and starts it.  The others still draw while one's pixels are
   read.

The frame is what the last call left, so only its rows that this one's bands don't cover are cleared
([`CRaster65Host::NextFrame`] takes the same frame each time), and the call says which rectangle has changed: what the
two cover, which the view is shown again in ([`CWinHCP65View::ShowFrame`]).  The bands' rows are read whole: a board
copies a row of a plane, 320 bytes, in 640 cycles, about what finding the part of each row the mesh covers would
cost.

A coprocessor is stopped between jobs, so the host reads and writes its memory then.  DRGView's tick makes the bone
words from the keys and the mouse, calls NextFrame and shows the frame it gave; a scene's first two ticks have none to
show.  What the keys and the mouse say is seen three ticks later.  It was two when the geometry and the bands took
turns, but a tick is half as long now, so it is seen no later.

DRGView (`DRGView/DRGView.cpp`) is the program that uses it.  TestHCP65Lib's kernal test group DRGView runs it on an
emulated machine with the Coprocessor Board, reading the small Goober from the card, and checks that the frame on the
screen shows the pixels the PC's C draws for the same pose: 10,973 of them, 2 different (the test allows 1 in 50; none
were before the poses were baked at their keys).  The poses are baked at the key nearest each one's time
([`Raster65NearestKeyTime`]), where a track's matrix is the key itself, so nothing is decomposed or blended.  The
Coprocessor Board is private memory in a memory socket, so it takes one of the four 4MB windows; with the Video Board taking another,
the machine has two Memory Boards, 8MB of main memory.

The scene is loaded on a thread of its own.  The window is made first.  While the loader reads the scene, makes the
mesh's tables and bakes the poses, the window ticks once a second and its status line shows the stage (DRGView.cpp's
TickLoad); the window's thread then loads the coprocessors.

A bar in the middle of the view shows how far it has all got.  The reader, the mesh's tables and the baking tell it
through a [`CWorkProgress`].  Each stage, and each part of one, has the share of the whole that it took of the small
Goober's load, so the bar keeps time with it: 36%, 61% and 89% are shown at 35%, 59% and 90% of the cycles.  It
stands still longest, 162M cycles, where the loader frees the scene and the coprocessors are loaded.  Another
scene's parts take other shares, so its bar is less even, but it only ever grows.  The test opens the scene a second
time from File > Open's chooser, and checks the bar and the status line while it loads and the frame after.

Memory is tight.  The first load's heap peaks at about 4.1MB, with a bank or so of main memory to spare, and opening
the scene again at about 4.6MB, as the window keeps about 100KB more by then (its chooser's and frames' state).
Freeing the scene shown (DRGView.cpp's FreeScene) unloads the coprocessor host too ([`CRaster65Host::Unload`]: the
mesh is given up and the buffers freed, the coprocessors stopped but kept), or the second load ran out.
[`CRaster65Mesh::Make`] fails, saying so, if there isn't the memory for the texture's three 64KB planes, or if the mesh
is too big: it draws no more than 4,096 vertices or triangles, and one of more than 4,374 of either isn't even cooked, as
its arrays would pass 64KB ([`CCookedMesh::Cook`]).  The window then shows no scene.  The kernal test checks its partial paints ([`CWindow::SetVerifyRedraw`]) while the second scene
loads, which takes a copy of the window's pixels, 225KB, and an eighth of another.

Measured on the emulator (Release x64, 2026-12-15, with the bar; the host at 25MHz, to the nearest 2M cycles):

| Stage | Cycles | Seconds |
|---|---|---|
| From reset to the program's start | 327M | 13.1 |
| The window (with its menu bar and status line), before the scene | 388M | 15.5 |
| Reading the scene (the loader's thread) | 788M | 31.5 |
| The mesh's tables ([`CRaster65Mesh::Make`]) | 498M | 19.9 |
| Eight poses baked | 628M | 25.1 |
| The two programs loaded and their tables made | 112M | 4.5 |
| The mesh's tables written to the coprocessors and the first frame | 50M | 2.0 |
| A frame | 16M | 0.64 |

The bar costs about 250M cycles of a load, 10 s: each second the window paints it, walking all its components to do
it.  It was 730M until the loader's progress was shown only when its second had come (the window ticks after each
paint too, where the progress had moved again), and the walk made no [`Ptr`] for each component (WindowLib's drawing
page).

The stages measured three ways, before the bar, in millions of cycles, each before and after Libc65 had a 32 bit
atomic load and store of its own: as DRGView is built, with the threads define and the loader's thread; with the
threads define and the scene loaded on the window's thread (DRGView.cpp's `DRG_VIEW_LOAD_HERE`); and without threads,
where it loads on the window's thread too:

| Stage | The loader's thread | The window's thread | No threads |
|---|---|---|---|
| The window | 448, 388 | 438, 380 | 358 |
| Reading the scene | 806, 720 | 580, 558 | 542 |
| The mesh's tables | 488, 462 | 378, 372 | 372 |
| Eight poses baked | 600, 528 | 414, 384 | 374 |
| File > Open's chooser made and painted | 462, 386 | 462, 388 | 356 |

The threads build's own cost was mostly every pointer to an object read atomically through Libc65's general routine
(its arguments in a block, copied a byte at a time): about a tenth of the program's cycles.  With a load of its own
(the interrupts held off between its two words, `__AtomicLoad32Word`) the threads build costs 0 to 9% over one
without threads.

The loader's thread costs 23 to 36% more again:

- The loader's own pointer moves are no part of it: its objects are in an object system of its own, and every one
  of its 55,558 locked pointer moves took the way for those, as with the locking off.
- It is the window.  While the loader runs, the window lays out and paints each stage in the status line, and its
  61,000 pointer moves meanwhile take the reader's way (the locking on), about 150M cycles more than with the
  locking off.
- The window's ticks are little of it (56 a second apart, against 106 every half second, took 4M to 6M less a
  stage).

The loader's stages took 534M, 368M and 372M on 2026-12-12, on the window's thread before the window was made, with
no threads.  Opened a second time, the stages took 856M, 528M and 594M before the bar, and take 1,096M, 754M and
1,038M with it.  By then the test checks every partial paint by drawing all of the window again.  The status line's
paints while it loads, which the window's thread doesn't make, are about 250M of what the stages take more than
there (552M, 372M, 384M).

Before the coprocessors were overlapped and evenly loaded, frames came at about 1.6 a second, measured with the test's
partial paints checked (1.8 on 2026-12-12; 1.4 before the menu bar and the status line, 0.8 with them until the window
painted only what changed, 1.6 in the Jewel's sizes and Inter 14 before the HCP65's own).

Where a frame goes on the host, the kernal's part too, shown as a person sees it (no partial paints checked): 20
frames, an instruction at a time (TestHCP65Lib's `TEST_HCP65_DRGVIEW_FRAMES=<report>`, Release x64, 2026-12-16).  A
frame is 2.61M cycles, 0.10 s, 9.6 a second, with him walking and not being turned:

| Part | Cycles | Seconds |
|---|---|---|
| Waiting for the coprocessors: the bands 0.42M, the geometry 0.22M | 0.63M | 0.025 |
| Copying to and from the coprocessors, and their starts | 0.70M | 0.028 |
| Showing the part of the frame that changed: its image and the window's canvas over it drawn on the Video Board, and the flip | 0.72M | 0.029 |
| The view and the bone words | 0.11M | 0.005 |
| The rest: the window's pass, the input, and the status line's rate laid out every 5 s | 0.44M | 0.018 |

The same report has what each coprocessor does in a frame, in the host's cycles:

| Coprocessor | Working | Done, until the host sees it | Stopped, while its memory is read and written |
|---|---|---|---|
| 0, the geometry | 2.38M | 0.09M | 0.13M |
| 1, the first band | 2.35M | 0.05M | 0.20M |
| 2, the second | 2.34M | 0.09M | 0.18M |
| 3, the third | 2.35M | 0.04M | 0.22M |

All four are at work nearly all the time, so a shorter frame needs both the geometry and the bands shorter, or less
time stopped.  The host's own work is 1.97M, so it could be longer without making a frame longer.

The pointer moving costs a frame next to nothing.  With the mouse moved round an octagon about the middle of the view,
two moves a frame, a frame shown takes 2.72M cycles, 1.14 times a still one, and that is the status line's rate, laid
out again every 5 s, falling in those frames; between its updates a moving frame costs what a still one does (the
DRGView group's moving-mouse test, 2026-12-19).  It was 1.93 times before the window's input, hover and paints were
made cheap.  `TEST_HCP65_DRGVIEW_FRAMES_MOUSE=scene` profiles moves like these, and `bar` moves between File and View,
so the hovered button changes at each move; those reports count from one of the window's ticks to the next, so their
cycles are a tick's.

What made it so, from 12.87M cycles, 0.51 s, 1.9 a second:

| Change | A frame after it |
|---|---|
| The host works while the coprocessors do | 8.34M |
| The window's canvas is drawn over the frame only in the rows that have something | 8.13M (showing 1.31M, from 2.59M) |
| A bone's matrix baked with its scale in, and the light turned once a frame | 8.15M (the bone words 0.65M, from 1.31M) |
| Each pose's bone words kept until he is turned | 8.17M (0.10M) |
| The next frame's geometry runs while the bands are drawn, and the frame before is shown | 4.21M (waiting 0.29M, from 3.99M) |
| The drawing shared evenly, and only its own band's list written to each coprocessor | 3.84M (waiting 0.10M, copying 1.89M from 2.10M) |
| The Graphics Board makes COPROC.DRV's copies, at 2 cycles a byte, not the processor, at 7 | 3.36M (copying 0.79M; waiting 0.59M) |
| Only the rows he covers cleared and read, and only his rectangle shown | 3.36M (showing 0.68M, from 1.42M; waiting 1.46M) |
| The bin in assembly | 2.73M (waiting 0.75M) |
| Only his columns of a band cleared, and the bands shared by the triangles' areas and crossings | 2.61M (waiting 0.63M) |

The last but two made no frame shorter: the host waited for the geometry instead.  Nor did the third and fourth, as
the bone words were already made while the bands were drawn.  While he is turned the words are made each frame.

## Not done

- The stars (particles), bumps, transparency and clipping at the near plane are not drawn.
