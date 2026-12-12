# DRGView

A DRG viewer for the HCP65, `drgview.exe`: a scene drawn by Raster65Lib on the Coprocessor Board and shown through
WindowLib (`DRGViewPlan.txt`).  `HCP65DRGView.sln` builds it with `hcp65build`; TestHCP65Lib's kernal test group
DRGView runs it on the emulated machine.

| Files | Are | From |
|---|---|---|
| `DRGViewPlan.txt` | Source | |
| `Scenes/GOOBER.DRG` | Generated | The small Goober a test and the cards use: a quarter of its faces and 256 pixel images.  From this folder's parent with CommonLibraries' `Tools/DRGShrink` (Release x64): `DRGShrink --size 256 --triangles 1534 ../CommonLibraries/Tests/TestSupportLib/TestSupportLib/Input/Scene/Goober.DRG DRGView/Scenes/GOOBER.DRG` |
