//drgview.exe: a DRG scene file shown on the HCP65 (DRGViewPlan.txt Part G).  The scene's first instance's first mesh is
//drawn by Raster65Lib on the Coprocessor Board (r65geom.cop and r65pix.cop) into a WinHCP65Lib view the size of the
//screen, turning on a turntable and walking through its first animation, baked at start-up into DRG_VIEW_POSES poses.
//The cursor keys or the mouse dragged with its left button turn it, space pauses and resumes the walk, and Esc quits.
//
//Its command line is the scene to show, DRG_VIEW_SCENE if it names none, and DRG_VIEW_TEST anywhere on it
//(DRGViewPlan G2d: drgview.exe "\My Scenes\WALK.DRG" -test, its quotes Libc65's).  With DRG_VIEW_TEST it draws DRG_VIEW_TEST_FRAMES frames of DRG_VIEW_TEST_POSE at DRG_VIEW_TEST_ANGLE,
//still, opens the scene again from File > Open's chooser, draws DRG_VIEW_TEST_AGAIN_FRAMES of it and exits with 0;
//TestHCP65KernalDRGView checks the frames.  Each stage puts its DRG_VIEW_STAGE_* value (KernalPutValue) as it starts,
//and each frame DRG_VIEW_STAGE_FRAME and its number, for the test to time them.  Another exit code is the DRG_VIEW_*
//that went wrong.
//
//A scene loads on a thread of its own (Kernal/ThreadsPlan.txt G1), the first once the window is up and the others
//as File > Open chooses them: the loader reads it, makes its mesh's tables and bakes its poses, then the window's
//thread loads the coprocessors and gives them the mesh.  Meanwhile the window draws no frames and ticks only now and
//then, showing the stage in its status line and how far it all has got in a bar in the middle of the view, so the
//loader has the processor.  The program is built with
//the HCP65's threads define (HCP65DRGView.vcxproj), so the object system and Libc65 lock.
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "BaseLib/TypeNames.h"
#include "BaseLib/TypeConverter.h"
#include "BaseLib/GlobalMemory.h"
#include "BaseLib/GlobalMemoryAllocator.h"
#include "BaseLib/GlobalDataTypesIO.h"
#include "BaseLib/Memory32.h"
#include "BaseLib/Atomic.h"
#include "BaseLib/ThreadRole.h"
#include "BaseLib/WorkProgress.h"
#include "StandardLib/Objects.h"
#include "StandardLib/ClassDefines.h"
#include "SupportLib/AnimationPlayer.h"
#include "SupportLib/ImageChannel.h"
#include "SupportLib/Instance.h"
#include "SupportLib/Scene.h"
#include "WindowLib/Window.h"
#include "WindowLib/WindowTick.h"
#include "WindowLib/JewelTheme.h"
#include "WindowLib/ClearCanvasDraw.h"
#include "WindowLib/Canvas.h"
#include "WindowLib/FillContainer.h"
#include "WindowLib/GridContainer.h"
#include "WindowLib/Label.h"
#include "WindowLib/MenuBar.h"
#include "WindowLib/MenuContainer.h"
#include "WindowLib/MenuItem.h"
#include "WindowLib/StatusBar.h"
#include "WindowLib/ProgressBar.h"
#include "WindowLib/WindowTheme.h"
#include "WindowLib/ComponentInput.h"
#include "WindowLib/WindowInputSource.h"
#include "WindowLib/FileChooser.h"
#include "InputLib/Input.h"
#include "HCP65User.h"
#include "WinHCP65Lib/WinHCP65WindowFactory.h"
#include "WinHCP65Lib/WinHCP65Input.h"
#include "WinHCP65Lib/WinHCP65View.h"
#include "WinHCP65Lib/WinHCP65Font.h"
#include "WinHCP65Lib/WinHCP65Theme.h"
#include "Raster65Lib/Raster65Mesh.h"
#include "DRGView.h"
#include "Raster65Lib/Raster65Host.h"


#define DRG_VIEW_SCENE				"\\GOOBER.DRG"		//The scene shown when the command line names none.
#define DRG_VIEW_GEOMETRY			"\\R65GEOM.COP"
#define DRG_VIEW_PIXELS				"\\R65PIX.COP"
#define DRG_VIEW_FONT				"\\OS\\Fonts\\Inter12.font65"		//The menus', the status line's and the chooser's font, the HCP65's own (WinHCP65Font.h), read in the theme's text colour
#define DRG_VIEW_THEME				"\\OS\\Themes\\JewelDark.theme"		//and the Jewel dark theme's images (WinHCP65Theme.h).
#define DRG_VIEW_RATE_NAME			"Frames a second"
#define DRG_VIEW_RATE_NAME_WIDTH	96			//The status line's fields for that and for the rate, in pixels: two, so that a new
#define DRG_VIEW_RATE_WIDTH			26			//rate lays out and draws its few characters only,
#define DRG_VIEW_RATE_MILLISECONDS	5000		//and how long it counts frames for.
#define DRG_VIEW_FIELD_OF_VIEW		0.9f		//Across the screen, in radians.
#define DRG_VIEW_TURN_KEY			0.1f		//Radians a frame a cursor key turns,
#define DRG_VIEW_TURN_MOUSE			0.02f		//and a pixel the mouse is dragged.
#define DRG_VIEW_PATH				256			//The longest scene's path kept, with its 0.
#define DRG_VIEW_LOADING_MILLISECONDS	1000	//How often the window ticks while the loader runs, to show its stage.

//How much of a load is done as each stage ends, of WORK_PROGRESS_WHOLE: the small Goober's cycles (raster.md).
#define DRG_VIEW_LOAD_READ			3600
#define DRG_VIEW_LOAD_MADE			6300
#define DRG_VIEW_LOAD_BAKED			8900
#define DRG_VIEW_LOAD_FREED			9400
#define DRG_VIEW_LOAD_COPROCESSORS	9750

#define DRG_VIEW_LOADER_STACK		KERNAL_THREAD_STACK_SIZE	//The loader's stack (Kernal/ThreadsPlan.txt A4: 16KB, the default).

//The scene loads on the window's thread, in StartLoad, with DRG_VIEW_LOAD_HERE defined (above this, or in the
//project's definitions) and in a build without threads, where the object system can't lock: the window neither ticks
//nor paints until it has loaded.  ThreadsPlan Q18 measured the loader's stages so in both builds, to tell the threads
//build's own cost from the loader's thread's.
#if !defined(__HCP65_THREADS__) && !defined(DRG_VIEW_LOAD_HERE)
#define DRG_VIEW_LOAD_HERE
#endif

#define DRG_VIEW_CHOOSER_SHOWN_TICK	2
#define DRG_VIEW_CHOOSER_CLOSE_TICK	3


THREAD_NAME(DRGViewLoader);


//////////////////////////////////////////////////////////////////////////
//
// The mesh, its poses and the coprocessors drawing it.  The mesh, the
// poses and the walk's length are the loader's while it runs (the window
// leaves them alone, drawing nothing), and the window's once it has
// ended; the loader is handed the scene's file, and says its stage and
// its result.
//
//////////////////////////////////////////////////////////////////////////
struct SDRGView
{
	CRaster65Mesh		cMesh;
	SRaster65BakedBone*	pasPoses;		//DRG_VIEW_POSES of the mesh's bones each.
	CRaster65Host		cHost;
	uint16				auiBones[RASTER65_MAX_BONES * RASTER65_BONE_WORDS];
	uint16				auiFlags[RASTER65_MAX_BONES * RASTER65_BONE_WORDS];
	uint16*				puiWords;		//Each pose's bone words and then its flags, kept once made; NULL if there wasn't the memory.
	uint16				uiWordsMade;	//A bit for each pose whose words are made,
	float32				fWordsAngle;	//seen from this angle.
	uint8*				puiFrame;		//The view's two planes.
	float32				fDuration;		//The walk's, in seconds.
	char				szScene[DRG_VIEW_PATH];		//The scene's file, as the command line named it or the chooser chose it.
	uint16				uiStage;		//The loader's DRG_VIEW_STAGE_* (AtomicStoreShort), 0 before its first,
	uint16				uiProgress;		//how far the load has got, of WORK_PROGRESS_WHOLE (CWorkProgress's),
	uint16				uiStop;			//set by the window to stop it at its next stage,
	int					iLoaded;		//and what it ended with, 0 or a DRG_VIEW_*: read once it has ended.
};


//File > Open's Files of Type.
static SFileChooserType	gasDRGViewTypes[] =
{
	{ "DRG Files (*.drg)", "drg" },
	{ "All Files", NULL },
};


//////////////////////////////////////////////////////////////////////////
//
// The window's tick: a frame each, turned and walked as the keys and the
// mouse say, and the menus' Open, Pause and Quit.  Open shows the file
// chooser (DRGViewPlan G2d), posted to the window as a dialog must be, and
// loads the file chosen; in test mode the tick watches the chooser (the
// dialog look's watcher) to say when it has painted and to choose the
// scene again.  The keys and a drag turn him only while no menu is open, a
// drag only from the view between the menu bar and the status line.  The
// status line's rate is the frames drawn in the last
// DRG_VIEW_RATE_MILLISECONDS or more.
//
// The tick starts the loads (Kernal/ThreadsPlan.txt G1): the first scene's
// at the first tick, once the window is up.  While the loader runs the
// tick asks for the next only after DRG_VIEW_LOADING_MILLISECONDS, shows
// the loader's stage in the status line in place of the file's name and
// its progress in a bar in the middle of the view, and when it has ended
// loads the coprocessors, a stage a tick so that each is seen before it is
// done.  While a scene is shown it
// asks for the next tick straight away, drawing as fast as the
// coprocessors go; with none (a load that failed) it ticks on input only.
//
// The host works while the coprocessors do, and they all run together
// (DRGViewPlan J1, K1): a tick starts a frame from the keys and the mouse,
// and shows the one started two ticks before while the coprocessors draw
// the two after it (CRaster65Host::NextFrame).  So what the keys and the
// mouse say is seen two ticks later, and a scene's first two ticks show
// nothing.
//
//////////////////////////////////////////////////////////////////////////
class CDRGViewTick : public CWindowTick, public CDialogWatcher
{
CONSTRUCTABLE(CDRGViewTick);
DESTRUCTABLE(CDRGViewTick);
protected:
	CWinHCP65WindowFactory*	mpcFactory;
	SDRGView*				mpsView;
	CWinHCP65View*			mpcView;
	CComponentInput*		mpcInput;
	float32					mfAngle;
	float32					mfWalk;			//Seconds into the walk.
	int64					miLast;
	int32					miPointerX;
	bool					mbDragging;
	bool					mbPaused;
	bool					mbSpace;
	bool					mbTest;
	bool					mbButton;		//The left button was down last tick.
	bool					mbQuit;			//Quit was clicked.
	uint16*					mpuiBones;		//The next frame's bone words and flags (MakeBones): the view's, or its pose's.
	uint16*					mpuiFlags;
	uint16					muiFrames;
	uint16					muiError;
	CMenuBar*				mpcBar;
	CMenuItem*				mpcOpen;
	CMenuItem*				mpcPause;
	CMenuItem*				mpcQuit;
	CWindow*				mpcWindow;		//The window, the theme and the font the chooser is shown with (the look's dim font: its text is the theme's).
	CWindowTheme*			mpcTheme;
	CFont*					mpcFont;
	CDialog*				mpcWatched;		//The test's chooser while it is shown, and its ticks.
	uint16					muiDialogTicks;
	bool					mbChooserPosted;
	CComponent*				mpcMiddle;		//The view's part between the bars, where a drag turns him.
	CLabel*					mpcRateName;
	CLabel*					mpcRate;
	int64					miRateStart;	//When the frames in muiRateFrames began, -1 before the first.
	uint16					muiRateFrames;
	Ptr<CFileChooser>		mpChooser;		//The chooser while it is shown: made held, so it is built attached and freed by letting go once.
	CLabel*					mpcName;		//The status line's file name field, the loader's stage while it runs.
	uint16					muiThread;		//The loader's thread while it runs.
	uint16					muiShownStage;	//The load's stage the status line shows.
	Ptr<CProgressBar>		mpProgress;		//The bar in the middle while a scene loads.
	int64					miProgressShown;	//When the loader's stage and progress were last shown, -1 before they are.
	uint16					muiLoadTicks;	//The ticks while the loader has run (to 255).
	uint16					muiSceneFrames;	//The frames drawn of the scene shown.
	bool					mbStarted;		//The first scene's load has been started.
	bool					mbLoading;		//A scene is loading: the loader is running, or has ended and the coprocessors are loaded.
	bool					mbShowing;		//A scene is on the coprocessors, drawn each tick.
	bool					mbShown;		//A scene has been shown: a load failing after that doesn't end the program.
	bool					mbAgain;		//The test's chooser has opened the scene again.

public:
	void	Init(CWinHCP65WindowFactory* pcFactory, SDRGView* psView, bool bTest);
	void	Class(void) override;
	void	Tick(Ptr<CWindow> pWindow, int64 iUpdateTimeInMillieconds, int64 iTotalTimeInMillieconds) override;

	void	SetView(CWinHCP65View* pcView, CComponentInput* pcInput);
	void	SetBars(CMenuBar* pcBar, CMenuItem* pcOpen, CMenuItem* pcPause, CMenuItem* pcQuit, CComponent* pcMiddle, CLabel* pcName, CLabel* pcRateName, CLabel* pcRate);
	void	SetLook(CWindow* pcWindow, CWindowTheme* pcTheme, CFont* pcFont);
	void	MenuItemClicked(CMenuItem* pcItem);
	void	ShowChooser(void);
	void	WatchDialog(Ptr<CDialog> pDialog) override;
	void	StopWatchingDialog(void) override;
	void	DialogTick(void);

	uint16	GetError(void);
	void	StartLoad(const char* szScene);
	THREAD_WAITS(DRGViewLoader);
	void	StopLoad(void);

protected:
	bool	InMiddle(SInt32Vec2* psPointer);
	void	MakeBones(void);
	void	CountFrame(int64 iTotalTimeInMillieconds);
	uint32	TickLoad(int64 iTotalTimeInMillieconds);
	bool	IsLoaderDone(int* piResult);
	void	ShowStage(uint16 uiStage);
	void	ShowProgress(void);
	void	HideProgress(void);
	int		LoadCoprocessors(void);
	int		LoadMesh(void);
	void	FreeScene(void);
	void	LoadFailed(int iResult);
	void	ShowName(void);
	void	SetStatus(const char* szText);
};


//////////////////////////////////////////////////////////////////////////
//
// What a DRG_VIEW_STAGE_* is doing, for the console and the status line.
//
//////////////////////////////////////////////////////////////////////////
static const char* DRGViewDoing(uint16 uiStage)
{
	switch (uiStage)
	{
	case DRG_VIEW_STAGE_READ:
		return "Reading the scene";
	case DRG_VIEW_STAGE_MAKE:
		return "Making the mesh's tables";
	case DRG_VIEW_STAGE_BAKE:
		return "Baking the walk's poses";
	case DRG_VIEW_STAGE_COPROCESSORS:
		return "Loading the coprocessors";
	case DRG_VIEW_STAGE_LOAD:
		return "Giving them the mesh";
	case DRG_VIEW_STAGE_WINDOW:
		return "Making the window";
	default:
		return "";
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A stage begun (DRGViewPlan G4): its DRG_VIEW_STAGE_* put (KernalPutValue)
// for the test to time, and what it is doing written to the console, which
// shows until the window takes the screen (and goes to the UART with
// "console uart").
//
//////////////////////////////////////////////////////////////////////////
static void DRGViewStage(uint16 uiStage)
{
	KernalPutValue(uiStage);
	printf("%s\n", DRGViewDoing(uiStage));
	fflush(stdout);
}


//////////////////////////////////////////////////////////////////////////
//
// Puts (KernalPutValue) why the coprocessors failed: Raster65Host's
// RASTER65_HOST_* error in the high byte and the call's result, a
// KERNAL_DEVICE_* or COPROCESSOR_*, in the low.
//
//////////////////////////////////////////////////////////////////////////
static void DRGViewPutHostError(CRaster65Host* pcHost)
{
	KernalPutValue((uint16)((pcHost->GetError() << 8) | (pcHost->GetResult() & 0xFF)));
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::Init(CWinHCP65WindowFactory* pcFactory, SDRGView* psView, bool bTest)
{
	PreInit();
	CWindowTick::Init();
	mpcFactory = pcFactory;
	mpsView = psView;
	mpcView = NULL;
	mpcInput = NULL;
	mfAngle = bTest ? DRG_VIEW_TEST_ANGLE : 0.0f;
	mfWalk = 0.0f;
	miLast = -1;
	miPointerX = 0;
	mbDragging = false;
	mbPaused = false;
	mbSpace = false;
	mbTest = bTest;
	mbButton = false;
	mbQuit = false;
	mpuiBones = NULL;
	mpuiFlags = NULL;
	muiFrames = 0;
	muiError = 0;
	mpcBar = NULL;
	mpcOpen = NULL;
	mpcPause = NULL;
	mpcQuit = NULL;
	mpcWindow = NULL;
	mpcTheme = NULL;
	mpcFont = NULL;
	mpcWatched = NULL;
	muiDialogTicks = 0;
	mbChooserPosted = false;
	mpcMiddle = NULL;
	mpcRateName = NULL;
	mpcRate = NULL;
	miRateStart = -1;
	muiRateFrames = 0;
	mpcName = NULL;
	muiThread = 0;
	muiShownStage = 0;
	miProgressShown = -1;
	muiLoadTicks = 0;
	muiSceneFrames = 0;
	mbStarted = false;
	mbLoading = false;
	mbShowing = false;
	mbShown = false;
	mbAgain = false;
	PostInit();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::Class(void)
{
	CWindowTick::Class();
	U_Pointer(mpcFactory);
	U_Pointer(mpsView);
	U_Pointer(mpcView);
	U_Pointer(mpcInput);
	U_Float32(mfAngle);
	U_Float32(mfWalk);
	U_Int64(miLast);
	U_Int32(miPointerX);
	U_Bool(mbDragging);
	U_Bool(mbPaused);
	U_Bool(mbSpace);
	U_Bool(mbTest);
	U_Bool(mbButton);
	U_Bool(mbQuit);
	U_Pointer(mpuiBones);
	U_Pointer(mpuiFlags);
	U_UInt16(muiFrames);
	U_UInt16(muiError);
	U_Pointer(mpcBar);
	U_Pointer(mpcOpen);
	U_Pointer(mpcPause);
	U_Pointer(mpcQuit);
	U_Pointer(mpcWindow);
	U_Pointer(mpcTheme);
	U_Pointer(mpcFont);
	U_Pointer(mpcWatched);
	U_UInt16(muiDialogTicks);
	U_Bool(mbChooserPosted);
	U_Pointer(mpcMiddle);
	U_Pointer(mpcRateName);
	U_Pointer(mpcRate);
	U_Int64(miRateStart);
	U_UInt16(muiRateFrames);
	M_Pointer(mpChooser);
	U_Pointer(mpcName);
	U_UInt16(muiThread);
	U_UInt16(muiShownStage);
	M_Pointer(mpProgress);
	U_Int64(miProgressShown);
	U_UInt16(muiLoadTicks);
	U_UInt16(muiSceneFrames);
	U_Bool(mbStarted);
	U_Bool(mbLoading);
	U_Bool(mbShowing);
	U_Bool(mbShown);
	U_Bool(mbAgain);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint16 CDRGViewTick::GetError(void)
{
	return muiError;
}


//////////////////////////////////////////////////////////////////////////
//
// The view drawn into and the input read, once the window has them; NULL
// stops the drawing.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::SetView(CWinHCP65View* pcView, CComponentInput* pcInput)
{
	mpcView = pcView;
	mpcInput = pcInput;
}


//////////////////////////////////////////////////////////////////////////
//
// The menu bar and its items, the view's part between the bars and the
// status line's name and rate fields; NULLs before they go.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::SetBars(CMenuBar* pcBar, CMenuItem* pcOpen, CMenuItem* pcPause, CMenuItem* pcQuit, CComponent* pcMiddle, CLabel* pcName, CLabel* pcRateName, CLabel* pcRate)
{
	mpcBar = pcBar;
	mpcOpen = pcOpen;
	mpcPause = pcPause;
	mpcQuit = pcQuit;
	mpcMiddle = pcMiddle;
	mpcName = pcName;
	mpcRateName = pcRateName;
	mpcRate = pcRate;
}


//////////////////////////////////////////////////////////////////////////
//
// The window the chooser is shown over, with the theme and the font;
// NULLs before they go.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::SetLook(CWindow* pcWindow, CWindowTheme* pcTheme, CFont* pcFont)
{
	mpcWindow = pcWindow;
	mpcTheme = pcTheme;
	mpcFont = pcFont;
}


//////////////////////////////////////////////////////////////////////////
//
// The menu bar's item click event: Open shows the chooser at the next
// tick, Pause pauses or resumes the walk, Quit ends it at the next tick.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::MenuItemClicked(CMenuItem* pcItem)
{
	if ((pcItem == mpcOpen) && mpcWindow)
	{
		mpcWindow->Post(this, &CDRGViewTick::ShowChooser);
	}
	else if (pcItem == mpcPause)
	{
		mbPaused = !mbPaused;
	}
	else if (pcItem == mpcQuit)
	{
		mbQuit = true;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// File > Open: WindowLib's file chooser over the window, from the scene's
// folder, its DRG files listed; the file chosen loads (DRGViewPlan G2's
// question (iv), Kernal/ThreadsPlan.txt G1), the loading one stopped
// first.  In test mode the tick watches it and chooses the scene shown
// again; were nothing chosen, the window would stop.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::ShowChooser(void)
{
	SDialogLook			sLook;
	CChars				szChosen;
	bool				bChosen;

	if ((mpcWindow == NULL) || (mpcTheme == NULL))
	{
		return;
	}
	if (mbTest)
	{
		KernalPutValue(DRG_VIEW_CHOOSER_OPENING);
	}
	sLook.Init(mpcTheme, mpcFont);
	sLook.pcWatcher = mbTest ? this : NULL;
	OMallocHeld<CFileChooser>(mpChooser, Ptr<CWindow>(mpcWindow), &sLook, "Open", false, mpsView->szScene, gasDRGViewTypes, sizeof(gasDRGViewTypes) / sizeof(SFileChooserType), mpcTheme->GetImage(TI_Folder), mpcTheme->GetImage(TI_File));
	bChosen = mpChooser->Show();
	szChosen.Init(bChosen ? mpChooser->GetChosen() : "");
	mpChooser = NULL;
	sLook.Kill();
	if (mbTest)
	{
		KernalPutValue(DRG_VIEW_CHOOSER_CLOSED);
	}
	if (bChosen)
	{
		mbAgain = mbTest;
		StartLoad(szChosen.Text());
	}
	else if (mbTest)
	{
		mpcWindow->Stop();
	}
	szChosen.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The test's chooser about to be shown: its ticks are counted.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::WatchDialog(Ptr<CDialog> pDialog)
{
	mpcWatched = &pDialog;
	muiDialogTicks = 0;
	pDialog->SetTicker(this, &CDRGViewTick::DialogTick);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::StopWatchingDialog(void)
{
	if (mpcWatched)
	{
		mpcWatched->ClearTicker();
		mpcWatched = NULL;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A tick of the test's chooser: by its second it has painted, and at its
// third Open is clicked, its File Name the scene shown.  Were that refused
// it would be closed as Cancel at the next.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::DialogTick(void)
{
	muiDialogTicks++;
	if (muiDialogTicks == DRG_VIEW_CHOOSER_SHOWN_TICK)
	{
		KernalPutValue(DRG_VIEW_CHOOSER_SHOWN);
	}
	else if ((muiDialogTicks == DRG_VIEW_CHOOSER_CLOSE_TICK) && mpcWatched)
	{
		mpcWatched->OKClicked();
	}
	else if ((muiDialogTicks > DRG_VIEW_CHOOSER_CLOSE_TICK) && mpcWatched)
	{
		mpcWatched->Close("Cancel");
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CDRGViewTick::InMiddle(SInt32Vec2* psPointer)
{
	SInt32Vec2	sPosition;
	SInt32Vec2	sSize;

	if (mpcMiddle == NULL)
	{
		return true;
	}
	sPosition = mpcMiddle->GetPosition();
	sSize = mpcMiddle->GetActualSize();
	return (psPointer->x >= sPosition.x) && (psPointer->x < sPosition.x + sSize.x) && (psPointer->y >= sPosition.y) && (psPointer->y < sPosition.y + sSize.y);
}


//////////////////////////////////////////////////////////////////////////
//
// The bone words of the pose now, seen from the turntable's angle.  They
// depend on nothing else, so each pose's are kept, until he is turned
// (DRGViewPlan J3); without the memory for that they are made each time.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::MakeBones(void)
{
	SRaster65View	sView;
	uint16			uiPose;
	uint16			uiWords;

	if (mbTest)
	{
		uiPose = DRG_VIEW_TEST_POSE;
	}
	else
	{
		while (mfWalk >= mpsView->fDuration)
		{
			mfWalk -= mpsView->fDuration;
		}
		uiPose = (uint16)(mfWalk * DRG_VIEW_POSES / mpsView->fDuration);
		if (uiPose >= DRG_VIEW_POSES)
		{
			uiPose = 0;
		}
	}
	mpuiBones = mpsView->auiBones;
	mpuiFlags = mpsView->auiFlags;
	if (mpsView->puiWords)
	{
		if (mpsView->fWordsAngle != mfAngle)
		{
			mpsView->fWordsAngle = mfAngle;
			mpsView->uiWordsMade = 0;
		}
		uiWords = (uint16)(mpsView->cMesh.NumBones() * RASTER65_BONE_WORDS);
		mpuiBones = &mpsView->puiWords[(uint32)uiPose * 2 * uiWords];
		mpuiFlags = &mpuiBones[uiWords];
		if (mpsView->uiWordsMade & (1 << uiPose))
		{
			return;
		}
		mpsView->uiWordsMade |= (uint16)(1 << uiPose);
	}
	Raster65MakeView(&sView, &mpsView->cMesh.msTurntable, mfAngle);
	Raster65BoneWords(&mpsView->pasPoses[uiPose * mpsView->cMesh.NumBones()], (uint16)mpsView->cMesh.NumBones(), &sView, mpuiBones, mpuiFlags);
}


//////////////////////////////////////////////////////////////////////////
//
// A frame drawn: once DRG_VIEW_RATE_MILLISECONDS or more have gone since
// the count began, the status line shows the rate, to a tenth.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::CountFrame(int64 iTotalTimeInMillieconds)
{
	char	szRate[32];
	uint32	uiTenths;
	uint32	uiMilliseconds;

	if (miRateStart < 0)
	{
		miRateStart = iTotalTimeInMillieconds;
		muiRateFrames = 0;
		return;
	}
	muiRateFrames++;
	uiMilliseconds = (uint32)(iTotalTimeInMillieconds - miRateStart);
	if ((uiMilliseconds < DRG_VIEW_RATE_MILLISECONDS) || (mpcRate == NULL))
	{
		return;
	}
	uiTenths = ((uint32)muiRateFrames * 10000 + uiMilliseconds / 2) / uiMilliseconds;
	snprintf(szRate, sizeof(szRate), "%lu.%lu", (unsigned long)(uiTenths / 10), (unsigned long)(uiTenths % 10));
	mpcRateName->SetText(DRG_VIEW_RATE_NAME);
	mpcRate->SetText(szRate);
	miRateStart = iTotalTimeInMillieconds;
	muiRateFrames = 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::Tick(Ptr<CWindow> pWindow, int64 iUpdateTimeInMillieconds, int64 iTotalTimeInMillieconds)
{
	SInt32Vec2		sPointer;
	bool			bShow;
	CInt32Rect		cChanged;
	bool			bSpace;
	bool			bButton;
	bool			bMenu;
	uint32			uiWait;

	if ((mpcView == NULL) || (mpcInput == NULL))
	{
		return;
	}
	if (!mbStarted)
	{
		//The first scene loads once the window is up: the window's first pass has painted it.
		mbStarted = true;
		StartLoad(NULL);
	}
	if (mbQuit)
	{
		StopLoad();
		pWindow->Stop();
		return;
	}
	bMenu = (mpcBar != NULL) && mpcBar->GetOpenItem().IsNotNull();

	//The keys and the mouse: while a menu is open they are the menu's.
	if (!mbTest)
	{
		bSpace = mpcInput->IsSourceDown("Space");
		if (!bMenu)
		{
			if (mpcInput->IsSourceDown("Escape"))
			{
				StopLoad();
				pWindow->Stop();
				return;
			}
			if (mpcInput->IsSourceDown("Cursor Left"))
			{
				mfAngle -= DRG_VIEW_TURN_KEY;
			}
			if (mpcInput->IsSourceDown("Cursor Right"))
			{
				mfAngle += DRG_VIEW_TURN_KEY;
			}
			if (bSpace && !mbSpace)
			{
				mbPaused = !mbPaused;
			}
		}
		mbSpace = bSpace;
		mpcFactory->GetPointer(&sPointer);
		bButton = mpcInput->IsSourceDown("Button 1");
		if (bButton && mbDragging)
		{
			mfAngle += (float32)(sPointer.x - miPointerX) * DRG_VIEW_TURN_MOUSE;
		}
		else if (bButton && !mbButton)
		{
			mbDragging = !bMenu && InMiddle(&sPointer);
		}
		else if (!bButton)
		{
			mbDragging = false;
		}
		mbButton = bButton;
		miPointerX = sPointer.x;
		if (!mbPaused && (miLast >= 0))
		{
			mfWalk += (float32)(iTotalTimeInMillieconds - miLast) / 1000.0f;
		}
		miLast = iTotalTimeInMillieconds;
	}

	//While the loader runs, a tick now and then shows its stage; the loader has the processor between.  The
	//coprocessors' stages, on this thread, follow straight away.  With no scene the window ticks on input only.
	uiWait = 0;
	if (mbLoading)
	{
		uiWait = TickLoad(iTotalTimeInMillieconds);
	}
	if (mbLoading)
	{
		pWindow->RequestTick(uiWait);
		return;
	}
	if (!mbShowing)
	{
		return;
	}

	//The test's third frame is drawn with the View menu open over it.
	if (mbTest && (muiFrames == 2) && (mpcBar != NULL) && (mpcBar->NumMenus() > 1))
	{
		mpcBar->OpenMenu(mpcBar->GetItem(1), false);

		//From here each partial paint is checked against drawing all of the window: the frames' cycles after the
		//second include the checks.
		pWindow->SetVerifyRedraw(true);
	}

	MakeBones();
	if (!mpsView->cHost.NextFrame(mpuiBones, mpuiFlags, mpsView->puiFrame, &bShow, &cChanged))
	{
		DRGViewPutHostError(&mpsView->cHost);
		muiError = DRG_VIEW_NOT_DRAWN;
		pWindow->Stop();
		return;
	}
	if (!bShow)
	{
		pWindow->RequestTick(0);
		return;
	}
	mpcView->ShowFrame(&cChanged);
	CountFrame(iTotalTimeInMillieconds);
	KernalPutValue((uint16)(DRG_VIEW_STAGE_FRAME | (muiFrames & 0xFF)));
	muiFrames++;
	muiSceneFrames++;
	if (mbTest && (muiFrames >= DRG_VIEW_TEST_FRAMES) && !mbChooserPosted)
	{
		//Then File > Open's chooser, which opens the scene again.
		mbChooserPosted = true;
		pWindow->Post(this, &CDRGViewTick::ShowChooser);
	}
	else if (mbAgain && (muiSceneFrames >= DRG_VIEW_TEST_AGAIN_FRAMES))
	{
		pWindow->Stop();
		return;
	}

	//The next frame straight away: drawn as fast as the coprocessors go.
	pWindow->RequestTick(0);
}


//////////////////////////////////////////////////////////////////////////
//
// A stage of the loader's begun: put and written (DRGViewStage), and said
// to the window, for its status line.
//
//////////////////////////////////////////////////////////////////////////
static void DRGViewLoaderStage(SDRGView* psView, uint16 uiStage)
{
	AtomicStoreShort(&psView->uiStage, uiStage);
	DRGViewStage(uiStage);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the window has asked the loader to stop.
//
//////////////////////////////////////////////////////////////////////////
static bool DRGViewStopAsked(SDRGView* psView)
{
	return AtomicLoadShort(&psView->uiStop) != 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The loader's work: the scene read, its mesh's tables made at the walk's
// start, and its poses baked: DRG_VIEW_POSES through its first animation,
// each at the key nearest its time, so nothing is blended
// (Raster65NearestKeyTime).  DRG_VIEW_STOPPED if the window asked it to
// stop, between two stages or two poses.  How far it has got is told in
// the view's uiProgress as it goes.
//
//////////////////////////////////////////////////////////////////////////
static int DRGViewMake(SDRGView* psView)
{
	Ptr<CScene>				pScene;
	Ptr<CInstance>			pInstance;
	Ptr<CAnimationPlayer>	pPlayer;
	CInstanceMesh*			pcInstanceMesh;
	CWorkProgress			cLoad;
	CWorkProgress			cPart;
	uint16					i;
	int						iResult;

	cLoad.Init(&psView->uiProgress);
	DRGViewLoaderStage(psView, DRG_VIEW_STAGE_READ);
	pScene = OMallocHeldByRoot<CScene>();
	cPart.Init(&cLoad, 0, DRG_VIEW_LOAD_READ);
	if (!pScene->ReadFile(psView->szScene, &cPart))
	{
		ORoot()->Remove(pScene);
		return DRG_VIEW_NOT_READ;
	}
	if ((pScene->mapInstances.NumElements() == 0) || (pScene->mapInstances.Get(0)->mapMeshes.NumElements() == 0))
	{
		ORoot()->Remove(pScene);
		return DRG_VIEW_NO_MESH;
	}
	pInstance = pScene->mapInstances.Get(0);
	pcInstanceMesh = &pInstance->mapMeshes.Get(0);
	psView->fDuration = 1.0f;
	if (pScene->mapAnimations.NumElements() > 0)
	{
		pPlayer = OMalloc<CAnimationPlayer>(pScene->mapAnimations.Get(0), pInstance, true);
		psView->fDuration = (float32)pScene->mapAnimations.Get(0)->GetDuration();
		if (psView->fDuration <= 0.0f)
		{
			psView->fDuration = 1.0f;
		}
		pPlayer->SetTime(0.0f);
		pPlayer->Apply();
		pScene->UpdateConnections();
	}

	iResult = 0;
	if (DRGViewStopAsked(psView))
	{
		iResult = DRG_VIEW_STOPPED;
	}
	else
	{
		DRGViewLoaderStage(psView, DRG_VIEW_STAGE_MAKE);
		cPart.Init(&cLoad, DRG_VIEW_LOAD_READ, DRG_VIEW_LOAD_MADE);
		if (!psView->cMesh.Make(pcInstanceMesh, DRG_VIEW_FIELD_OF_VIEW, &cPart))
		{
			iResult = DRG_VIEW_NOT_MADE;
		}
	}
	if (iResult == 0)
	{
		DRGViewLoaderStage(psView, DRG_VIEW_STAGE_BAKE);
		cPart.Init(&cLoad, DRG_VIEW_LOAD_MADE, DRG_VIEW_LOAD_BAKED);
		psView->pasPoses = (SRaster65BakedBone*)malloc(sizeof(SRaster65BakedBone) * DRG_VIEW_POSES * psView->cMesh.NumBones());
		if (psView->pasPoses == NULL)
		{
			iResult = DRG_VIEW_NO_MEMORY;
		}
		for (i = 0; (i < DRG_VIEW_POSES) && (iResult == 0); i++)
		{
			if (DRGViewStopAsked(psView))
			{
				iResult = DRG_VIEW_STOPPED;
				break;
			}
			cPart.Step(2 * i, 2 * DRG_VIEW_POSES);
			if (pPlayer.IsNotNull())
			{
				pPlayer->SetTime(Raster65NearestKeyTime(&pScene->mapAnimations.Get(0), psView->fDuration * (float32)i / (float32)DRG_VIEW_POSES));
				pPlayer->Apply();
				pScene->UpdateConnections();
			}
			cPart.Step(2 * i + 1, 2 * DRG_VIEW_POSES);
			if (!Raster65BakeBones(pcInstanceMesh, &psView->cMesh, &psView->pasPoses[i * psView->cMesh.NumBones()]))
			{
				iResult = DRG_VIEW_NOT_BAKED;
			}
		}
	}

	//Freeing the scene takes a few seconds too.
	cPart.Init(&cLoad, DRG_VIEW_LOAD_BAKED, DRG_VIEW_LOAD_FREED);
	pPlayer = NULL;
	pInstance = NULL;
	ORoot()->Remove(pScene);
	pScene = NULL;
	return iResult;
}


#if !defined(DRG_VIEW_LOAD_HERE)
//////////////////////////////////////////////////////////////////////////
//
// The loader's thread (Kernal/ThreadsPlan.txt G1): the scene read, made
// and baked into the view in an object system of its own
// (ObjectsWorkerInit), which goes as the thread ends (ObjectsThreadKill).
// What it leaves, the mesh's tables and the poses, is plain memory, so
// nothing is adopted.  Its result is the view's iLoaded.
//
//////////////////////////////////////////////////////////////////////////
static void* DRGViewLoader(void* pvView)
{
	SDRGView*	psView;

	psView = (SDRGView*)pvView;
	if (!ObjectsWorkerInit())
	{
		psView->iLoaded = DRG_VIEW_NO_THREAD;
		return NULL;
	}
	psView->iLoaded = DRGViewMake(psView);
	ObjectsThreadKill();
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The loader's thread started, fEntry(psView) on its own stack; its ID in
// *puiThread.  KernalStartThread's result.
//
//////////////////////////////////////////////////////////////////////////
THREAD_RUNS(DRGViewLoader);
static uint16 DRGViewStartLoader(KernalThreadEntry fEntry, SDRGView* psView, uint16* puiThread)
{
	return KernalStartThread(fEntry, psView, DRG_VIEW_LOADER_STACK, puiThread);
}
#endif // !DRG_VIEW_LOAD_HERE


//////////////////////////////////////////////////////////////////////////
//
// A scene loading (Kernal/ThreadsPlan.txt G1): szScene, or the view's own
// if NULL.  The scene loading is stopped and the one shown freed first, so
// only one is ever in memory.  The status line shows the load's stage and
// the bar how far it has got until the scene is shown.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::StartLoad(const char* szScene)
{
#if !defined(DRG_VIEW_LOAD_HERE)
	uint16	uiResult;
#endif

	StopLoad();
	FreeScene();
	if (szScene)
	{
		strncpy(mpsView->szScene, szScene, DRG_VIEW_PATH - 1);
		mpsView->szScene[DRG_VIEW_PATH - 1] = '\0';
	}
	mpsView->uiStage = 0;
	mpsView->uiProgress = 0;
	mpsView->uiStop = 0;
	mpsView->iLoaded = 0;
	muiShownStage = 0;
	miProgressShown = -1;
	muiLoadTicks = 0;
	miRateStart = -1;
	if (mpcRate)
	{
		mpcRateName->SetText("");
		mpcRate->SetText("");
	}
	ShowName();
	ShowProgress();

#if defined(DRG_VIEW_LOAD_HERE)
	mpsView->iLoaded = DRGViewMake(mpsView);
	mbLoading = true;
#else
	//The object system locks while the loader runs, as its thread uses objects too, and only then: locked, every
	//pointer the window's tick and paint move takes the lock.
	if (!ObjectsLocking(true))
	{
		LoadFailed(DRG_VIEW_NO_THREAD);
		return;
	}
	uiResult = DRGViewStartLoader(DRGViewLoader, mpsView, &muiThread);
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		ObjectsLocking(false);
		LoadFailed(DRG_VIEW_NO_THREAD);
		return;
	}
	mbLoading = true;
#endif
}


//////////////////////////////////////////////////////////////////////////
//
// The loader, if it is still running, asked to stop at its next stage, and
// waited for: the window paints nothing until it has.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::StopLoad(void)
{
#if !defined(DRG_VIEW_LOAD_HERE)
	void*	pvResult;
#endif

	if (!mbLoading)
	{
		return;
	}
#if !defined(DRG_VIEW_LOAD_HERE)
	if (muiShownStage < DRG_VIEW_STAGE_COPROCESSORS)
	{
		AtomicStoreShort(&mpsView->uiStop, 1);
		KernalWaitForThread(muiThread, KERNAL_WAIT_FOREVER, &pvResult);
		ObjectsLocking(false);
	}
#endif
	mbLoading = false;
	HideProgress();
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the loader's thread has ended, with what it ended with in
// *piResult, 0 or a DRG_VIEW_*.
//
//////////////////////////////////////////////////////////////////////////
bool CDRGViewTick::IsLoaderDone(int* piResult)
{
#if !defined(DRG_VIEW_LOAD_HERE)
	void*	pvResult;
	uint16	uiResult;

	uiResult = KernalWaitForThread(muiThread, 0, &pvResult);
	if (uiResult == KERNAL_RESULT_RUNNING)
	{
		return false;
	}
	ObjectsLocking(false);
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		*piResult = DRG_VIEW_NO_THREAD;
		return true;
	}
#endif
	*piResult = mpsView->iLoaded;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A tick while a scene loads: the loader's stage and progress shown, and
// once it has ended the coprocessors loaded and then given the mesh, each
// in the tick after the one that showed it, and the scene shown from the
// next tick.  The ticks the loader ran for are put then
// (DRG_VIEW_LOAD_TICKS), for the test: the value stays while the first
// frame is drawn.  Returns the milliseconds to the next tick, if the scene
// is still loading.
//
// The window ticks after each paint too, and there the loader's progress
// has moved already: shown then, it would be painted without a rest, taking
// the loader's processor, so it is shown only once its time has come.
//
//////////////////////////////////////////////////////////////////////////
uint32 CDRGViewTick::TickLoad(int64 iTotalTimeInMillieconds)
{
	int64	iSince;
	uint16	uiNext;
	int		iResult;

	if (muiShownStage == DRG_VIEW_STAGE_LOAD)
	{
		iResult = LoadMesh();
		uiNext = 0;
	}
	else if (muiShownStage == DRG_VIEW_STAGE_COPROCESSORS)
	{
		iResult = LoadCoprocessors();
		mpsView->uiProgress = DRG_VIEW_LOAD_COPROCESSORS;
		uiNext = DRG_VIEW_STAGE_LOAD;
	}
	else
	{
		if (muiLoadTicks < 0xFF)
		{
			muiLoadTicks++;
		}
		if (!IsLoaderDone(&iResult))
		{
			iSince = iTotalTimeInMillieconds - miProgressShown;
			if ((miProgressShown >= 0) && (iSince < DRG_VIEW_LOADING_MILLISECONDS))
			{
				return (uint32)(DRG_VIEW_LOADING_MILLISECONDS - iSince);
			}
			miProgressShown = iTotalTimeInMillieconds;
			ShowStage(AtomicLoadShort(&mpsView->uiStage));
			return DRG_VIEW_LOADING_MILLISECONDS;
		}
		uiNext = DRG_VIEW_STAGE_COPROCESSORS;
	}

	if (iResult != 0)
	{
		mbLoading = false;
		LoadFailed(iResult);
		return 0;
	}
	if (uiNext != 0)
	{
		ShowStage(uiNext);
		return 0;
	}

	mbLoading = false;
	HideProgress();
	KernalPutValue((uint16)(DRG_VIEW_LOAD_TICKS | muiLoadTicks));
	mbShowing = true;
	mbShown = true;
	muiSceneFrames = 0;
	mfWalk = 0.0f;
	miLast = -1;
	ShowName();
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The load's stage in the status line, and how far it has got in the bar.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::ShowStage(uint16 uiStage)
{
	if (uiStage != muiShownStage)
	{
		muiShownStage = uiStage;
		SetStatus(DRGViewDoing(uiStage));
	}
	if (mpProgress.IsNotNull())
	{
		mpProgress->SetProgress(AtomicLoadShort(&mpsView->uiProgress), WORK_PROGRESS_WHOLE);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The bar, empty, in the middle of the view; and the bar gone.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::ShowProgress(void)
{
	if ((mpcMiddle == NULL) || (mpcWindow == NULL) || mpProgress.IsNotNull())
	{
		return;
	}
	OMallocHeld<CProgressBar>(mpProgress, Ptr<CWindow>(mpcWindow), mpcTheme->GetColour(TC_Separator), mpcTheme->GetColour(TC_Accent), DRG_VIEW_PROGRESS_HEIGHT);
	mpProgress->SetDesiredSize(DRG_VIEW_PROGRESS_WIDTH, DRG_VIEW_PROGRESS_HEIGHT);
	mpProgress->SetAlignment(CSH_Center, CSV_Center);
	mpcMiddle->AddComponent(mpProgress);
}


void CDRGViewTick::HideProgress(void)
{
	if (mpProgress.IsNull())
	{
		return;
	}
	if (mpcMiddle)
	{
		mpcMiddle->RemoveComponent(mpProgress);
	}
	mpProgress = NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The coprocessors' programs loaded, on the window's thread, with the
// loaded mesh's focal length.  0 or the DRG_VIEW_* that went wrong,
// Raster65Host's error put.
//
//////////////////////////////////////////////////////////////////////////
int CDRGViewTick::LoadCoprocessors(void)
{
	DRGViewStage(DRG_VIEW_STAGE_COPROCESSORS);
	if (!mpsView->cHost.Open(DRG_VIEW_GEOMETRY, DRG_VIEW_PIXELS, mpsView->cMesh.msTurntable.uiFocal))
	{
		DRGViewPutHostError(&mpsView->cHost);
		return DRG_VIEW_NO_COPROCESSORS;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The loaded mesh given to the coprocessors, on the window's thread.  0 or
// DRG_VIEW_NOT_LOADED, Raster65Host's error put.
//
//////////////////////////////////////////////////////////////////////////
int CDRGViewTick::LoadMesh(void)
{
	DRGViewStage(DRG_VIEW_STAGE_LOAD);
	if (!mpsView->cHost.Load(&mpsView->cMesh))
	{
		DRGViewPutHostError(&mpsView->cHost);
		return DRG_VIEW_NOT_LOADED;
	}
	memset32(mpsView->puiFrame, 0, RASTER65_FRAME_BYTES);

	//The loader has given back what it read the scene into, so now there is room for this.
	mpsView->uiWordsMade = 0;
	mpsView->puiWords = (uint16*)malloc32((uint32)DRG_VIEW_POSES * 2 * mpsView->cMesh.NumBones() * RASTER65_BONE_WORDS * sizeof(uint16));
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The scene shown, its mesh's tables and poses, freed: none is drawn.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::FreeScene(void)
{
	mbShowing = false;
	//The coprocessors are stopped if they are drawing, and kept for the next scene (LoadCoprocessors opens the host again);
	//their buffers are freed, so its load has their room.
	mpsView->cHost.Unload();
	mpsView->cMesh.Kill();
	mpsView->cMesh.Init();
	if (mpsView->pasPoses)
	{
		free(mpsView->pasPoses);
		mpsView->pasPoses = NULL;
	}
	if (mpsView->puiWords)
	{
		free(mpsView->puiWords);
		mpsView->puiWords = NULL;
	}
	mpsView->fDuration = 1.0f;
}


//////////////////////////////////////////////////////////////////////////
//
// A load that failed: the first scene's ends the program (its exit code
// iResult), a later one's leaves the window showing none.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::LoadFailed(int iResult)
{
	FreeScene();
	HideProgress();
	if (!mbShown)
	{
		muiError = (uint16)iResult;
		if (mpcWindow)
		{
			mpcWindow->Stop();
		}
		return;
	}
	SetStatus("The scene couldn't be opened");
}


//////////////////////////////////////////////////////////////////////////
//
// The status line's name field: the scene's file's name, without its
// folder.
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::ShowName(void)
{
	const char*	szName;
	const char*	szSlash;

	//After the last folder, whichever separator it has: the command line's path has '\\', the chooser's '/'.
	szName = strrchr(mpsView->szScene, '\\');
	szSlash = strrchr(mpsView->szScene, '/');
	if (szSlash && (!szName || (szSlash > szName)))
	{
		szName = szSlash;
	}
	SetStatus(szName ? &szName[1] : mpsView->szScene);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CDRGViewTick::SetStatus(const char* szText)
{
	if (mpcName)
	{
		mpcName->SetText(szText);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The window: the view the size of the screen, drawn into each tick, and
// over its top and bottom the menu bar (File: Open, Quit; View: Pause) and
// the status line (the file's name, the frames a second), in the font and
// the Jewel dark theme read from the card.  The view's part between them
// is left clear, so the frame shows there; a menu opened is drawn over it.
// The status line is on a panel of its own, as it draws no background.
// The scenes load from its tick, the first once it is up.  0, or the
// DRG_VIEW_* that went wrong.
//
//////////////////////////////////////////////////////////////////////////
static int DRGViewShow(SDRGView* psView, CWinHCP65Input* pcInput, bool bTest)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CDRGViewTick>			pTick;
	Ptr<CWindow>				pWindow;
	Ptr<CFont>					pFont;
	Ptr<CWindowTheme>			pTheme;
	Ptr<CFillContainer>			pFill;
	Ptr<CWinHCP65View>			pView;
	Ptr<CGridContainer>			pGrid;
	Ptr<CMenuContainer>			pFileMenu;
	Ptr<CMenuContainer>			pViewMenu;
	Ptr<CMenuItem>				pOpen;
	Ptr<CMenuItem>				pQuit;
	Ptr<CMenuItem>				pPause;
	Ptr<CMenuBar>				pBar;
	Ptr<CFillContainer>			pMiddle;
	Ptr<CFillContainer>			pStatusPanel;
	Ptr<CCanvas>				pStatusBack;
	Ptr<CStatusBar>				pStatus;
	Ptr<CLabel>					pName;
	Ptr<CLabel>					pRateName;
	Ptr<CLabel>					pRate;
	Ptr<CInput>					pInput;
	Ptr<CWindowInputSource>		pSource;
	CComponentInput				cComponentInput;
	int							iResult;
	size						uiMismatches;

	//The HCP65 draws text in its font's colour, and its edges are smooth only on the backgrounds the window palette pairs
	//with that colour: TC_Text's are the panel, the menu bar and a hovered row, as the Jewel theme has it on the PC.
	DRGViewStage(DRG_VIEW_STAGE_WINDOW);
	pFont = WinHCP65ReadFont(DRG_VIEW_FONT, CJewelTheme::GetDarkColour(TC_Text));
	if (pFont.IsNull())
	{
		return DRG_VIEW_NO_FONT;
	}
	pTheme = WinHCP65ReadJewelDarkTheme(DRG_VIEW_THEME, pFont);
	if (pTheme.IsNull())
	{
		pFont = NULL;
		return DRG_VIEW_NO_THEME;
	}

	pFactory = OMallocHeldByRoot<CWinHCP65WindowFactory>(&gcMemoryAllocator);
	pFactory->SetInput(pcInput);
	pTick = OMalloc<CDRGViewTick>(&pFactory, psView, bTest);
	pWindow = OMallocHeldByRoot<CWindow>("DRGView", &pFactory, pTick, OMalloc<CClearCanvasDraw>(CJewelTheme::GetDarkColour(TC_Panel)), CFT_RGB, CCO_RGB, CRGB_24bit, ARGB_None);
	//The window keeps the theme, so it stays near the root while the components that use it are placed.
	pWindow->HoldTheme(pTheme);
	pFill = OMalloc<CFillContainer>(pWindow);
	pWindow->SetContainer(pFill);
	pView = OMalloc<CWinHCP65View>(pWindow, &pFactory, RASTER65_WIDTH, RASTER65_HEIGHT);
	pFill->AddComponent(pView);

	pBar = OMalloc<CMenuBar>(pWindow, pTheme);
	pFileMenu = pBar->CreateMenu("File");
	pOpen = pFileMenu->AddItem("Open...");
	pFileMenu->AddSeparator();
	pQuit = pFileMenu->AddItem("Quit");
	pViewMenu = pBar->CreateMenu("View");
	pPause = pViewMenu->AddItem("Pause");
	pBar->SetAlignment(CSH_Stretch, CSV_Stretch);

	pStatus = OMalloc<CStatusBar>(pWindow, pTheme, pFont);
	pName = pStatus->AddField(-1);
	pStatus->AddSeparator();
	pRateName = pStatus->AddField(DRG_VIEW_RATE_NAME_WIDTH);
	pRate = pStatus->AddField(DRG_VIEW_RATE_WIDTH);
	pStatus->SetAlignment(CSH_Stretch, CSV_Stretch);
	pStatusBack = OMalloc<CCanvas>(pWindow, OMalloc<CClearCanvasDraw>(pTheme->GetColour(TC_Panel)));
	pStatusBack->SetAlignment(CSH_Stretch, CSV_Stretch);
	pStatusPanel = OMalloc<CFillContainer>(pWindow);
	pStatusPanel->AddComponent(pStatusBack);
	pStatusPanel->AddComponent(pStatus);
	pStatusPanel->SetAlignment(CSH_Stretch, CSV_Stretch);

	pMiddle = OMalloc<CFillContainer>(pWindow);
	pGrid = OMalloc<CGridContainer>(pWindow);
	pGrid->SetAlignment(CSH_Stretch, CSV_Stretch);
	pGrid->AddComponent(pBar, 0, 0, 1, 1, 1, 0);
	pGrid->AddComponent(pMiddle, 0, 1, 1, 1, 1, 1);
	pGrid->AddComponent(pStatusPanel, 0, 2, 1, 1, 1, 0);
	pFill->AddComponent(pGrid);
	pWindow->Layout();

	iResult = 0;
	pInput = OMalloc<CInput>((CNativeInput*)NULL);
	if (!pInput->AddNativeInput(pcInput))
	{
		iResult = DRG_VIEW_NO_INPUT;
	}
	else if (pFactory->StartScreen() && !pcInput->HasMouse())
	{
		//The kernal's pointer is started when the factory takes the screen (a window does when it is shown).
		iResult = DRG_VIEW_NO_MOUSE;
	}
	else if (!pView->SetFrame(psView->puiFrame, RASTER65_WIDTH, RASTER65_HEIGHT, true, 0))
	{
		iResult = DRG_VIEW_NO_VIEW;
	}
	else
	{
		pSource = OMalloc<CWindowInputSource>(pInput);
		cComponentInput.Init(&pSource, &pWindow);
		cComponentInput.AddKeyboards();
		cComponentInput.AddMice();
		pWindow->SetComponentInput(&cComponentInput);
		pTick->SetView(&pView, &cComponentInput);
		pTick->SetBars(&pBar, &pOpen, &pPause, &pQuit, &pMiddle, &pName, &pRateName, &pRate);
		pTick->SetLook(&pWindow, &pTheme, &pFont);
		pBar->GetItemClickEvent()->Add(&pTick, &CDRGViewTick::MenuItemClicked);
		//Not continuous: the tick asks for the next, straight away while it draws frames and now and then while a scene
		//loads (so the loader has the processor).  The bars are painted only when they change: the view is under the
		//window's canvas.
		pWindow->SetPartialRedraw(true);
		if (!pWindow->Show())
		{
			iResult = DRG_VIEW_NOT_SHOWN;
		}
		else
		{
			iResult = pTick->GetError();
		}
		pTick->StopLoad();
		if (bTest && (iResult == 0))
		{
			uiMismatches = CWindow::GetTotalRedrawMismatches();
			KernalPutValue((uint16)(DRG_VIEW_REDRAW_CHECKED | ((uiMismatches > 0xFF) ? 0xFF : uiMismatches)));
		}
		pBar->GetItemClickEvent()->Remove(&pTick);
		pWindow->CancelPosted(&pTick);
		pTick->SetLook(NULL, NULL, NULL);
		pTick->SetBars(NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
		pTick->SetView(NULL, NULL);
		pWindow->SetComponentInput(NULL);
		cComponentInput.Kill();
		pView->ClearFrame();
	}

	pSource = NULL;
	pInput = NULL;
	pRate = NULL;
	pRateName = NULL;
	pName = NULL;
	pStatus = NULL;
	pStatusBack = NULL;
	pStatusPanel = NULL;
	pMiddle = NULL;
	pBar = NULL;
	pPause = NULL;
	pQuit = NULL;
	pOpen = NULL;
	pViewMenu = NULL;
	pFileMenu = NULL;
	pGrid = NULL;
	pView = NULL;
	pFill = NULL;
	ORoot()->Remove(pWindow);
	pWindow = NULL;
	pTick = NULL;
	ORoot()->Remove(pFactory);
	pFactory = NULL;
	pTheme = NULL;
	pFont = NULL;
	return iResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The command line: DRG_VIEW_TEST anywhere on it, and the first other
// word the scene's file (DRG_VIEW_SCENE without one).
//
//////////////////////////////////////////////////////////////////////////
static void DRGViewArguments(int argc, char** argv, const char** pszScene, bool* pbTest)
{
	int		i;

	*pszScene = NULL;
	*pbTest = false;
	for (i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], DRG_VIEW_TEST) == 0)
		{
			*pbTest = true;
		}
		else if (*pszScene == NULL)
		{
			*pszScene = argv[i];
		}
	}
	if (*pszScene == NULL)
	{
		*pszScene = DRG_VIEW_SCENE;
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(int argc, char** argv)
{
	CWinHCP65Input	cInput;
	SDRGView*		psView;
	int				iResult;
	bool			bTest;
	const char*		szScene;

	//The keyboard's port is opened before anything is written: the console takes it when it is first used.
	cInput.Init();
	DRGViewArguments(argc, argv, &szScene, &bTest);

	TypesInit();
	TypeConverterInit();
	MemoryInit();
	DataIOInit();
	ObjectsInit();
	gcObjects.DisableValidation();
	ImageChannelDescriptorInit();

	psView = (SDRGView*)malloc(sizeof(SDRGView));
	if (psView)
	{
		psView->cMesh.Init();
		psView->cHost.Init();
		psView->pasPoses = NULL;
		psView->puiWords = NULL;
		psView->uiWordsMade = 0;
		psView->fWordsAngle = 0.0f;
		psView->fDuration = 1.0f;
		strncpy(psView->szScene, szScene, DRG_VIEW_PATH - 1);
		psView->szScene[DRG_VIEW_PATH - 1] = '\0';
		psView->uiStage = 0;
		psView->uiStop = 0;
		psView->iLoaded = 0;
		psView->puiFrame = (uint8*)malloc32(RASTER65_FRAME_BYTES);
	}

	if ((psView == NULL) || (psView->puiFrame == NULL))
	{
		iResult = DRG_VIEW_NO_MEMORY;
	}
	else if (!cInput.HasKeyboard())
	{
		iResult = DRG_VIEW_NO_KEYBOARD;
	}
	else
	{
		memset32(psView->puiFrame, 0, RASTER65_FRAME_BYTES);
		iResult = DRGViewShow(psView, &cInput, bTest);
	}

	if (psView)
	{
		psView->cHost.Kill();
		psView->cMesh.Kill();
		if (psView->pasPoses)
		{
			free(psView->pasPoses);
		}
		if (psView->puiWords)
		{
			free(psView->puiWords);
		}
		if (psView->puiFrame)
		{
			free(psView->puiFrame);
		}
		free(psView);
	}

	ImageChannelDescriptorKill();
	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
	MemoryKill();
	TypeConverterKill();
	TypesKill();
	cInput.Kill();
	return iResult;
}
