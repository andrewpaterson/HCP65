#include "StandardLib/Objects.h"
#include "WindowLib/ClearCanvasDraw.h"
#include "WindowLib/JewelTheme.h"
#include "TesterWindowTick.h"
#include "TesterApp.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTesterApp::Init(void)
{
	PreInit();
	PostInit();
}


//////////////////////////////////////////////////////////////////////////
//
// The window.
// Call it once the app is in the root, so that what is made here is
// built under the root rather than as an unrooted graph.
//
//////////////////////////////////////////////////////////////////////////
bool CTesterApp::Setup(CNativeWindowFactory* pcNativeFactory)
{
	Ptr<CClearCanvasDraw>	pBackground;

	//The window is in the theme's panel colour; it has no widgets yet.
	pBackground = OTMalloc<CClearCanvasDraw>(0);
	OTMallocHeld<CWindow>(mpWindow, "HCP65 Board Tester", pcNativeFactory, OTMalloc<CTesterWindowTick>(), pBackground, CFT_RGBX, CCO_BGR, CRGB_24bit, ARGB_8bit);

	//Only what changed is drawn.  HCP65_TESTER_VERIFY_REDRAW checks every partial paint against drawing all of the
	//window and logs where they differ.
	mpWindow->SetPartialRedraw(true);
	mpWindow->SetVerifyRedraw(getenv("HCP65_TESTER_VERIFY_REDRAW") != NULL);
	pBackground->SetColour(CJewelTheme::CreateDarkTheme(mpWindow, Ptr<CFont>())->GetColour(TC_Panel));
	mpWindow->SetWindowSize(1280, 800);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTesterApp::Class(void)
{
	Transient();  //The UI is built by code: never saved.
	M_Pointer(mpWindow);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CTesterApp::Free(void)
{
}


//////////////////////////////////////////////////////////////////////////
//
// Shows the window until it is closed.
//
//////////////////////////////////////////////////////////////////////////
bool CTesterApp::Run(void)
{
	mpWindow->Show();
	return true;
}

