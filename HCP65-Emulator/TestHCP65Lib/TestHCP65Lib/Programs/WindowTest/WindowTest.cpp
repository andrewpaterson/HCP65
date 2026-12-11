//wintest.exe, TestHCP65KernalWindow's program (TestHCP65KernalWindow.cpp): a WindowLib window on the HCP65's screen,
//through WinHCP65Lib.  The window is the whole screen: the theme's panel colour, a box of its accent colour, a box of
//a colour that isn't the theme's (direct colour) and the outline of a box.  It stays until the pointer is moved to
//the right of WINDOW_TEST_STOP_X, which the test does with the mouse, then exits with 0.  Another exit code is the
//WINDOW_TEST_* that went wrong.
#include "BaseLib/TypeNames.h"
#include "BaseLib/TypeConverter.h"
#include "BaseLib/GlobalMemory.h"
#include "BaseLib/GlobalMemoryAllocator.h"
#include "BaseLib/GlobalDataTypesIO.h"
#include "StandardLib/Objects.h"
#include "StandardLib/ClassDefines.h"
#include "WindowLib/Window.h"
#include "WindowLib/WindowTick.h"
#include "WindowLib/Canvas.h"
#include "WindowLib/CanvasDraw.h"
#include "WindowLib/JewelTheme.h"
#include "WinHCP65Lib/WinHCP65WindowFactory.h"
#include "WinHCP65Lib/WinHCP65Input.h"


#define WINDOW_TEST_STOP_X			250
#define WINDOW_TEST_NO_MOUSE		3
#define WINDOW_TEST_NO_KEYBOARD		4
#define WINDOW_TEST_NOT_SHOWN		5
#define WINDOW_TEST_NO_CLOCK		6


class CWindowTestDraw : public CCanvasDraw
{
CONSTRUCTABLE(CWindowTestDraw);
DESTRUCTABLE(CWindowTestDraw);
public:
	void	Init(void);
	void	Class(void) override;
	bool	Draw(Ptr<CCanvas> pCanvas) override;
};


class CWindowTestTick : public CWindowTick
{
CONSTRUCTABLE(CWindowTestTick);
DESTRUCTABLE(CWindowTestTick);
protected:
	CWinHCP65WindowFactory*	mpcFactory;
	int64					miTotal;

public:
	void	Init(CWinHCP65WindowFactory* pcFactory);
	void	Class(void) override;
	void	Tick(Ptr<CWindow> pWindow, int64 iUpdateTimeInMillieconds, int64 iTotalTimeInMillieconds) override;
	int64	GetTotal(void) const;
};


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWindowTestDraw::Init(void)
{
	PreInit();
	CCanvasDraw::Init();
	PostInit();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWindowTestDraw::Class(void)
{
	CCanvasDraw::Class();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CWindowTestDraw::Draw(Ptr<CCanvas> pCanvas)
{
	CInt32Rect	cRect;

	cRect.Init(0, 0, pCanvas->GetActualSize().x - 1, pCanvas->GetActualSize().y - 1);
	pCanvas->DrawBox(&cRect, true, CJewelTheme::GetDarkColour(TC_Panel));
	cRect.Init(20, 20, 119, 79);
	pCanvas->DrawBox(&cRect, true, CJewelTheme::GetDarkColour(TC_Accent));
	cRect.Init(200, 30, 259, 59);
	pCanvas->DrawBox(&cRect, true, Set32BitColour((uint8)255, (uint8)128, (uint8)0));
	cRect.Init(20, 150, 299, 219);
	pCanvas->DrawBox(&cRect, false, CJewelTheme::GetDarkColour(TC_BrightText));
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWindowTestTick::Init(CWinHCP65WindowFactory* pcFactory)
{
	PreInit();
	CWindowTick::Init();
	mpcFactory = pcFactory;
	miTotal = 0;
	PostInit();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWindowTestTick::Class(void)
{
	CWindowTick::Class();
	U_Pointer(mpcFactory);
	U_Int64(miTotal);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWindowTestTick::Tick(Ptr<CWindow> pWindow, int64 iUpdateTimeInMillieconds, int64 iTotalTimeInMillieconds)
{
	SInt32Vec2	sPointer;

	miTotal = iTotalTimeInMillieconds;
	mpcFactory->GetPointer(&sPointer);
	if (sPointer.x >= WINDOW_TEST_STOP_X)
	{
		pWindow->Stop();
	}
}


int64 CWindowTestTick::GetTotal(void) const { return miTotal; }


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static int WindowTestRun(CWinHCP65Input* pcInput)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CWindowTestTick>		pTick;
	Ptr<CWindowTestDraw>		pDraw;
	Ptr<CWindow>				pWindow;
	bool						bShown;
	int64						iTotal;

	pFactory = OMalloc<CWinHCP65WindowFactory>(&gcMemoryAllocator);
	ORoot()->Add(pFactory);
	pFactory->SetInput(pcInput);

	pTick = OMalloc<CWindowTestTick>(&pFactory);
	pDraw = OMalloc<CWindowTestDraw>();
	pWindow = OMalloc<CWindow>("Window Test", &pFactory, pTick, pDraw, CFT_RGB, CCO_RGB, CRGB_24bit, ARGB_None);
	ORoot()->Add(pWindow);
	bShown = pWindow->Show();
	iTotal = pTick->GetTotal();

	ORoot()->Remove(pWindow);
	pWindow = NULL;
	pDraw = NULL;
	pTick = NULL;
	ORoot()->Remove(pFactory);
	pFactory = NULL;
	if (!bShown)
	{
		return WINDOW_TEST_NOT_SHOWN;
	}
	return (iTotal > 0) ? 0 : WINDOW_TEST_NO_CLOCK;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	CWinHCP65Input	cInput;
	int				iResult;

	//The ports are opened before anything is written: the console takes the keyboard's when it is first used.
	cInput.Init();

	TypesInit();
	TypeConverterInit();
	MemoryInit();
	DataIOInit();
	ObjectsInit();
	gcObjects.DisableValidation();

	if (!cInput.HasMouse())
	{
		iResult = WINDOW_TEST_NO_MOUSE;
	}
	else if (!cInput.HasKeyboard())
	{
		iResult = WINDOW_TEST_NO_KEYBOARD;
	}
	else
	{
		iResult = WindowTestRun(&cInput);
	}

	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
	MemoryKill();
	TypeConverterKill();
	TypesKill();
	cInput.Kill();
	return iResult;
}

