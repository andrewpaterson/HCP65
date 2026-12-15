#ifndef __DRG_VIEW_H__
#define __DRG_VIEW_H__


//What drgview.exe and its kernal test (TestHCP65Lib's TestHCP65KernalDRGView.cpp) both know: its test argument and
//the frame it draws, its exit codes and the values it puts as it goes (DRGView.cpp's comment at its top).


#define DRG_VIEW_POSES				8			//My choice for now (DRGViewPlan Q10 (b)): the walk's poses, none blended.

#define DRG_VIEW_TEST				"-test"		//The test's argument, anywhere on the command line,
#define DRG_VIEW_TEST_FRAMES		5			//its frames (the View menu opened before the third), then File > Open's chooser
#define DRG_VIEW_TEST_AGAIN_FRAMES	3			//opening the scene again, and these frames of it once it has loaded,
#define DRG_VIEW_TEST_POSE			3			//its pose (3 of 8: 0.375 of the walk)
#define DRG_VIEW_TEST_ANGLE			0.35f		//and its angle.

#define DRG_VIEW_PROGRESS_WIDTH		200			//The bar in the middle of the view while a scene loads, how far it has got, in pixels.
#define DRG_VIEW_PROGRESS_HEIGHT	8

#define DRG_VIEW_NO_MOUSE			3
#define DRG_VIEW_NO_KEYBOARD		4
#define DRG_VIEW_NOT_SHOWN			5
#define DRG_VIEW_NOT_READ			6
#define DRG_VIEW_NO_MESH			7
#define DRG_VIEW_NOT_MADE			8
#define DRG_VIEW_NOT_BAKED			9
#define DRG_VIEW_NO_COPROCESSORS	10			//Raster65Host's error and result are put first (DRGViewPutHostError),
#define DRG_VIEW_NOT_LOADED			11
#define DRG_VIEW_NOT_DRAWN			12			//and here too.
#define DRG_VIEW_NO_VIEW			13
#define DRG_VIEW_NO_INPUT			14
#define DRG_VIEW_NO_MEMORY			15			//The view or its frame couldn't be allocated.
#define DRG_VIEW_NO_FONT			16			//DRG_VIEW_FONT couldn't be read,
#define DRG_VIEW_NO_THEME			17			//nor DRG_VIEW_THEME.
#define DRG_VIEW_NO_THREAD			18			//The loader's thread couldn't be started, or the object system can't lock.
#define DRG_VIEW_STOPPED			19			//Not an exit code: a load stopped as it was asked to (Esc, Quit, File > Open).

#define DRG_VIEW_STAGE_READ			0x5101		//KernalPutValue's, each scene loaded: reading it (the loader's thread),
#define DRG_VIEW_STAGE_MAKE			0x5102		//making the mesh's tables (the loader's),
#define DRG_VIEW_STAGE_BAKE			0x5103		//baking the poses (the loader's),
#define DRG_VIEW_STAGE_COPROCESSORS	0x5104		//loading the coprocessors (the window's thread from here),
#define DRG_VIEW_STAGE_LOAD			0x5105		//giving them the mesh;
#define DRG_VIEW_STAGE_WINDOW		0x5106		//making the window, once, before the first scene loads;
#define DRG_VIEW_STAGE_FRAME		0x5200		//each frame drawn, this and its number's low byte (numbered from the first);
#define DRG_VIEW_LOAD_TICKS			0x5500		//each scene loaded, once the coprocessors have it: this and the window's ticks while the loader ran (to 255);
#define DRG_VIEW_REDRAW_CHECKED		0x5300		//the test's partial paints checked, this and how many differed (to 255);
#define DRG_VIEW_CHOOSER_OPENING	0x5401		//File > Open's chooser being made (the test opens it after its frames),
#define DRG_VIEW_CHOOSER_SHOWN		0x5402		//painted (its second tick: a window paints after its tick),
#define DRG_VIEW_CHOOSER_CLOSED		0x5403		//and closed (the test's at its third tick, as Open: the scene loads again).


#endif // __DRG_VIEW_H__

