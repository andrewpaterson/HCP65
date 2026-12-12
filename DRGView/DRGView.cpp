//drgview.exe: a DRG scene file shown on the HCP65 (DRGViewPlan.txt Part G).  The scene's first instance's first mesh is
//drawn by Raster65Lib on the Coprocessor Board (r65geom.cop and r65pix.cop) into a WinHCP65Lib view the size of the
//screen, turning on a turntable and walking through its first animation, baked at start-up into DRG_VIEW_POSES poses.
//The cursor keys or the mouse dragged with its left button turn it, space pauses and resumes the walk, and Esc quits.
//
//With the argument DRG_VIEW_TEST it draws DRG_VIEW_TEST_FRAMES frames of DRG_VIEW_TEST_POSE at DRG_VIEW_TEST_ANGLE,
//still, and exits with 0; TestHCP65KernalDRGView checks the last.  Each stage puts its DRG_VIEW_STAGE_* value
//(KernalPutValue) as it starts, and each frame DRG_VIEW_STAGE_FRAME and its number, for the test to time them.  Another exit code is the
//DRG_VIEW_* that went wrong.
#include <string.h>
#include <stdlib.h>
#include "BaseLib/TypeNames.h"
#include "BaseLib/TypeConverter.h"
#include "BaseLib/GlobalMemory.h"
#include "BaseLib/GlobalMemoryAllocator.h"
#include "BaseLib/GlobalDataTypesIO.h"
#include "BaseLib/Memory32.h"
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
#include "WindowLib/FlowContainer.h"
#include "WindowLib/ComponentInput.h"
#include "WindowLib/WindowInputSource.h"
#include "InputLib/Input.h"
#include "HCP65User.h"
#include "WinHCP65Lib/WinHCP65WindowFactory.h"
#include "WinHCP65Lib/WinHCP65Input.h"
#include "WinHCP65Lib/WinHCP65View.h"
#include "Raster65Lib/Raster65Mesh.h"
#include "Raster65Lib/Raster65Host.h"


#define DRG_VIEW_SCENE				"\\GOOBER.DRG"
#define DRG_VIEW_GEOMETRY			"\\R65GEOM.COP"
#define DRG_VIEW_PIXELS				"\\R65PIX.COP"
#define DRG_VIEW_POSES				8			//My choice for now (DRGViewPlan Q10 (b)): the walk's poses, none blended.
#define DRG_VIEW_FIELD_OF_VIEW		0.9f		//Across the screen, in radians.
#define DRG_VIEW_TURN_KEY			0.1f		//Radians a frame a cursor key turns,
#define DRG_VIEW_TURN_MOUSE			0.02f		//and a pixel the mouse is dragged.

#define DRG_VIEW_TEST				0x4447		//The test's argument,
#define DRG_VIEW_TEST_FRAMES		2			//its frames,
#define DRG_VIEW_TEST_POSE			3			//its pose (3 of 8: 0.375 of the walk)
#define DRG_VIEW_TEST_ANGLE			0.35f		//and its angle.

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

#define DRG_VIEW_STAGE_READ			0x5101		//KernalPutValue's: reading the scene,
#define DRG_VIEW_STAGE_MAKE			0x5102		//making the mesh's tables,
#define DRG_VIEW_STAGE_BAKE			0x5103		//baking the poses,
#define DRG_VIEW_STAGE_COPROCESSORS	0x5104		//loading the coprocessors,
#define DRG_VIEW_STAGE_LOAD			0x5105		//giving them the mesh,
#define DRG_VIEW_STAGE_WINDOW		0x5106		//making the window,
#define DRG_VIEW_STAGE_FRAME		0x5200		//and each frame drawn, this and its number's low byte.


//////////////////////////////////////////////////////////////////////////
//
// The mesh, its poses and the coprocessors drawing it.
//
//////////////////////////////////////////////////////////////////////////
struct SDRGView
{
	CRaster65Mesh		cMesh;
	SRaster65BakedBone*	pasPoses;		//DRG_VIEW_POSES of the mesh's bones each.
	CRaster65Host		cHost;
	uint16				auiBones[RASTER65_MAX_BONES * RASTER65_BONE_WORDS];
	uint16				auiFlags[RASTER65_MAX_BONES * RASTER65_BONE_WORDS];
	uint8*				puiFrame;		//The view's two planes.
	float32				fDuration;		//The walk's, in seconds.
};


//////////////////////////////////////////////////////////////////////////
//
// The window's tick: a frame each, turned and walked as the keys and the
// mouse say.
//
//////////////////////////////////////////////////////////////////////////
class CDRGViewTick : public CWindowTick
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
	uint16					muiFrames;
	uint16					muiError;

public:
	void	Init(CWinHCP65WindowFactory* pcFactory, SDRGView* psView, bool bTest);
	void	Class(void) override;
	void	Tick(Ptr<CWindow> pWindow, int64 iUpdateTimeInMillieconds, int64 iTotalTimeInMillieconds) override;

	void	SetView(CWinHCP65View* pcView, CComponentInput* pcInput);

	uint16	GetError(void);
};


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
	muiFrames = 0;
	muiError = 0;
	PostInit();
}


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
	U_UInt16(muiFrames);
	U_UInt16(muiError);
}


uint16 CDRGViewTick::GetError(void) { return muiError; }


//The view drawn into and the input read, once the window has them; NULL stops the drawing.
void CDRGViewTick::SetView(CWinHCP65View* pcView, CComponentInput* pcInput)
{
	mpcView = pcView;
	mpcInput = pcInput;
}


void CDRGViewTick::Tick(Ptr<CWindow> pWindow, int64 iUpdateTimeInMillieconds, int64 iTotalTimeInMillieconds)
{
	SRaster65View	sView;
	SInt32Vec2		sPointer;
	uint16			uiPose;
	bool			bSpace;

	if ((mpcView == NULL) || (mpcInput == NULL))
	{
		return;
	}

	//The keys and the mouse.
	if (!mbTest)
	{
		if (mpcInput->IsSourceDown("Esc"))
		{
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
		bSpace = mpcInput->IsSourceDown("Space");
		if (bSpace && !mbSpace)
		{
			mbPaused = !mbPaused;
		}
		mbSpace = bSpace;
		mpcFactory->GetPointer(&sPointer);
		if (mpcInput->IsSourceDown("Button 1"))
		{
			if (mbDragging)
			{
				mfAngle += (float32)(sPointer.x - miPointerX) * DRG_VIEW_TURN_MOUSE;
			}
			mbDragging = true;
		}
		else
		{
			mbDragging = false;
		}
		miPointerX = sPointer.x;
		if (!mbPaused && (miLast >= 0))
		{
			mfWalk += (float32)(iTotalTimeInMillieconds - miLast) / 1000.0f;
		}
		miLast = iTotalTimeInMillieconds;
	}

	//The pose now, seen from the turntable's angle.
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
	Raster65MakeView(&sView, &mpsView->cMesh.msTurntable, mfAngle);
	Raster65BoneWords(&mpsView->pasPoses[uiPose * mpsView->cMesh.NumBones()], (uint16)mpsView->cMesh.NumBones(), &sView, mpsView->auiBones, mpsView->auiFlags);
	if (!mpsView->cHost.Draw(mpsView->auiBones, mpsView->auiFlags, mpsView->puiFrame))
	{
		DRGViewPutHostError(&mpsView->cHost);
		muiError = DRG_VIEW_NOT_DRAWN;
		pWindow->Stop();
		return;
	}
	mpcView->ShowFrame();
	KernalPutValue((uint16)(DRG_VIEW_STAGE_FRAME | (muiFrames & 0xFF)));
	muiFrames++;
	if (mbTest && (muiFrames >= DRG_VIEW_TEST_FRAMES))
	{
		pWindow->Stop();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The scene read, its mesh's tables made at the walk's start, and its
// poses baked: DRG_VIEW_POSES through its first animation, each at the
// key nearest its time, so nothing is blended (Raster65NearestKeyTime).
//
//////////////////////////////////////////////////////////////////////////
static int DRGViewMake(SDRGView* psView, const char* szScene)
{
	Ptr<CScene>				pScene;
	Ptr<CInstance>			pInstance;
	Ptr<CAnimationPlayer>	pPlayer;
	CInstanceMesh*			pcInstanceMesh;
	uint16					i;
	int						iResult;

	KernalPutValue(DRG_VIEW_STAGE_READ);
	pScene = OMalloc<CScene>();
	ORoot()->Add(pScene);
	if (!pScene->ReadFile(szScene))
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
	KernalPutValue(DRG_VIEW_STAGE_MAKE);
	if (!psView->cMesh.Make(pcInstanceMesh, DRG_VIEW_FIELD_OF_VIEW))
	{
		iResult = DRG_VIEW_NOT_MADE;
	}
	else
	{
		KernalPutValue(DRG_VIEW_STAGE_BAKE);
		psView->pasPoses = (SRaster65BakedBone*)malloc(sizeof(SRaster65BakedBone) * DRG_VIEW_POSES * psView->cMesh.NumBones());
		if (psView->pasPoses == NULL)
		{
			iResult = DRG_VIEW_NO_MEMORY;
		}
		for (i = 0; (i < DRG_VIEW_POSES) && (iResult == 0); i++)
		{
			if (pPlayer.IsNotNull())
			{
				pPlayer->SetTime(Raster65NearestKeyTime(&pScene->mapAnimations.Get(0), psView->fDuration * (float32)i / (float32)DRG_VIEW_POSES));
				pPlayer->Apply();
				pScene->UpdateConnections();
			}
			if (!Raster65BakeBones(pcInstanceMesh, &psView->cMesh, &psView->pasPoses[i * psView->cMesh.NumBones()]))
			{
				iResult = DRG_VIEW_NOT_BAKED;
			}
		}
	}

	pPlayer = NULL;
	pInstance = NULL;
	ORoot()->Remove(pScene);
	pScene = NULL;
	return iResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The window: the view the size of the screen, drawn into each tick.
//
//////////////////////////////////////////////////////////////////////////
static int DRGViewShow(SDRGView* psView, CWinHCP65Input* pcInput, bool bTest)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CDRGViewTick>			pTick;
	Ptr<CWindow>				pWindow;
	Ptr<CFlowContainer>			pFlow;
	Ptr<CWinHCP65View>			pView;
	Ptr<CInput>					pInput;
	Ptr<CWindowInputSource>		pSource;
	CComponentInput				cComponentInput;
	int							iResult;

	KernalPutValue(DRG_VIEW_STAGE_WINDOW);
	pFactory = OMalloc<CWinHCP65WindowFactory>(&gcMemoryAllocator);
	ORoot()->Add(pFactory);
	pFactory->SetInput(pcInput);
	pTick = OMalloc<CDRGViewTick>(&pFactory, psView, bTest);
	pWindow = OMalloc<CWindow>("DRGView", &pFactory, pTick, OMalloc<CClearCanvasDraw>(CJewelTheme::GetDarkColour(TC_Panel)), CFT_RGB, CCO_RGB, CRGB_24bit, ARGB_None);
	ORoot()->Add(pWindow);
	pFlow = OMalloc<CFlowContainer>(pWindow);
	pWindow->SetContainer(pFlow);
	pView = OMalloc<CWinHCP65View>(pWindow, &pFactory, RASTER65_WIDTH, RASTER65_HEIGHT);
	pFlow->AddComponent(pView);
	pWindow->Layout();

	iResult = 0;
	pInput = OMalloc<CInput>((CNativeInput*)NULL);
	if (!pInput->AddNativeInput(pcInput))
	{
		iResult = DRG_VIEW_NO_INPUT;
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
		pWindow->SetContinuous(true);		//Drawn as fast as the coprocessors go, not only on input.
		if (!pWindow->Show())
		{
			iResult = DRG_VIEW_NOT_SHOWN;
		}
		else
		{
			iResult = pTick->GetError();
		}
		pTick->SetView(NULL, NULL);
		pWindow->SetComponentInput(NULL);
		cComponentInput.Kill();
		pView->ClearFrame();
	}

	pSource = NULL;
	pInput = NULL;
	pView = NULL;
	pFlow = NULL;
	ORoot()->Remove(pWindow);
	pWindow = NULL;
	pTick = NULL;
	ORoot()->Remove(pFactory);
	pFactory = NULL;
	return iResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	CWinHCP65Input	cInput;
	SDRGView*		psView;
	int				iResult;
	bool			bTest;

	//The ports are opened before anything is written: the console takes the keyboard's when it is first used.
	cInput.Init();
	bTest = KernalGetArgument() == DRG_VIEW_TEST;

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
		psView->puiFrame = (uint8*)malloc32(RASTER65_FRAME_BYTES);
	}

	if ((psView == NULL) || (psView->puiFrame == NULL))
	{
		iResult = DRG_VIEW_NO_MEMORY;
	}
	else if (!cInput.HasMouse())
	{
		iResult = DRG_VIEW_NO_MOUSE;
	}
	else if (!cInput.HasKeyboard())
	{
		iResult = DRG_VIEW_NO_KEYBOARD;
	}
	else
	{
		iResult = DRGViewMake(psView, DRG_VIEW_SCENE);
		if (iResult == 0)
		{
			KernalPutValue(DRG_VIEW_STAGE_COPROCESSORS);
			if (!psView->cHost.Open(DRG_VIEW_GEOMETRY, DRG_VIEW_PIXELS, psView->cMesh.msTurntable.uiFocal))
			{
				DRGViewPutHostError(&psView->cHost);
				iResult = DRG_VIEW_NO_COPROCESSORS;
			}
			else
			{
				KernalPutValue(DRG_VIEW_STAGE_LOAD);
				if (!psView->cHost.Load(&psView->cMesh))
				{
					DRGViewPutHostError(&psView->cHost);
					iResult = DRG_VIEW_NOT_LOADED;
				}
				else
				{
					memset32(psView->puiFrame, 0, RASTER65_FRAME_BYTES);
					iResult = DRGViewShow(psView, &cInput, bTest);
				}
			}
		}
	}

	if (psView)
	{
		psView->cHost.Kill();
		psView->cMesh.Kill();
		if (psView->pasPoses)
		{
			free(psView->pasPoses);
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
