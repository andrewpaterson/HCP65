# DRGView

A DRG viewer for the HCP65, `drgview.exe`: a scene drawn by Raster65Lib on the Coprocessor Board and shown through
WindowLib (`DRGViewPlan.txt`).  `HCP65DRGView.sln` builds it with `hcp65build`; TestHCP65Lib's kernal test group
DRGView runs it on the emulated machine.  Its run configurations (`.run`) debug it on HCP65Emulator's DRGView machine
with `DRGView.hcp65card`'s card, which has the two coprocessor programs (Raster65Lib's `Programs`): a workspace with
their solutions builds all three.  Workspaces (`.hcp65workspace`) are your own and git-ignored, not tracked: make one
in the IDE with the three solutions.

| Files | Are | From |
|---|---|---|
| `DRGViewPlan.txt` | Source | |
| `DRGViewerFixes.txt` | Source | |
| `Scenes/GOOBER.DRG` | Generated | The small Goober a test and the cards use: a quarter of its faces, 256 pixel images, and his walk 2.5 times slower.  From this folder's parent with CommonLibraries' `Tools/DRGShrink` (Release x64): `DRGShrink --size 256 --triangles 1534 --time 2.5 ../CommonLibraries/Tests/TestSupportLib/TestSupportLib/Input/Scene/Goober.DRG DRGView/Scenes/GOOBER.DRG` |
