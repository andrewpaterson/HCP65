# Libraries

The common libraries, in dependency order.  Each library's design pages are written next to its code.

Before writing something a library might already have, read [Existing Facilities](facilities.md), an index of what
there is by what it does, and for a container [Collection Choice](baselib/choosing.md).

| Library | Is |
|---|---|
| [BaseLib](baselib/index.md) | The foundation: collections; strings; memory and its allocators; numbers; parsers and the markup tree; files; and the Codabase. |
| [StandardLib](standardlib/index.md) | The object system built on it: objects and pointers, roots, freeing, weak references, threads; and the text diff, deflate and PNG. |
| [WindowLib](windowlib/index.md) | The windowing toolkit: windows, components, layout, docking, the text area, input and its native backends. |
| [SupportLib](supportlib/index.md) | Images, drawing and fonts; sound and the MOD player; shapes, meshes and scenes; and unwrapping and virtual textures. |
| [SoundLib](soundlib/index.md) | A game's sounds and music: merging repeats, limits and priorities, groups, variation and cross-fades. |
| [ProceduralLib](procedurallib/index.md) | Isosurfaces (marching cubes, dual contouring, octrees) and procedural textures. |
| [GerberLib](gerberlib/index.md) | Gerber and Excellon files: parsing, writing, panels, SVG and rendering. |
| [MicroprocessorLib](microprocessorlib/index.md) | The processor simulators (the 65C64, the W65C816 and the W65C02, cycle by cycle and fast) and the logic simulation: timeline, voltages, traces, ports and chips. |
