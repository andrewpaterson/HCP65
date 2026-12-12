# Raster65Lib

Draws a skinned, textured mesh on the HCP65's Coprocessor Board: the host makes the tables from a scene, a geometry
coprocessor turns the vertices and sorts the triangles into bands, and pixel coprocessors fill the bands
(`../../DRGView/DRGViewPlan.txt` Part F; the design page is `Docs/hcp65/design/raster.md`).

| Files | Are | From |
|---|---|---|
| `Raster65Band.asm` | Generated | From this folder: `python3 Raster65Band.py` (its input is the script itself; run it after changing `Raster65Band.py` or the band's arithmetic in `Raster65Band.cpp`) |
