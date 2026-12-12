//wintest.exe, TestHCP65KernalWindow's program (TestHCP65KernalWindow.cpp): a WindowLib window on the HCP65's screen,
//through WinHCP65Lib.  The window is the whole screen: the theme's panel colour, a box of its accent colour, a box of
//a colour that isn't the theme's (drawn as the palette's nearest) and the outline of a box.  It stays until the
//pointer is moved to the right of WINDOW_TEST_STOP_X, which the test does with the mouse, then exits with 0.  Another
//exit code is the WINDOW_TEST_* that went wrong.
//
//With the argument WINDOW_TEST_TEXT the window is WindowLib's components instead: a label and a text field, with
//the card's font (WinHCP65Font.h), the Jewel dark theme with its images read from the card (WinHCP65Theme.h), and the keyboard and mouse as InputLib's devices (the card's descriptions).  The field has the
//focus; the test types a key into it, and the program exits with 0 if the field's text is then WINDOW_TEST_TYPED.
//
//With the argument WINDOW_TEST_VIEW the window has a view (WinHCP65View.h) of a frame the program fills with one
//entry of the window palette, WINDOW_TEST_FRAME_FIRST; when the pointer is moved to the right of
//WINDOW_TEST_CHANGE_X the program fills the frame with WINDOW_TEST_FRAME_SECOND and shows it.
//
//With the argument WINDOW_TEST_LEND the program writes to the console first, which takes the keyboard, so the
//program can't open it; the window is the boxes', and the keyboard must be the program's while it has the screen
//(the console lends it) and the console's again after.
//
//With the argument WINDOW_TEST_GUARD the program takes the screen, opens the keyboard and gives the screen back still
//holding it: the console's input falls back to the UART Board's TTL port, and once the program closes the keyboard
//the console's next read takes it again and lets the UART's port go.  No window is made.
//
//With the argument WINDOW_TEST_FILES the program reads the files TestHCP65KernalWindow made to be hard to read
//(HCP65CleanupPlan1 W1 and W2): a font of WINDOW_TEST_MANY_GLYPHS glyphs, more than 64KB of them, which must be read
//whole, and the Jewel dark theme's file with 70,000 bytes more, which must be refused.  No window is made.
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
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
#include "WindowLib/WindowTheme.h"
#include "WindowLib/ClearCanvasDraw.h"
#include "WindowLib/FlowContainer.h"
#include "WindowLib/Label.h"
#include "WindowLib/TextField.h"
#include "WindowLib/Focus.h"
#include "WindowLib/ComponentInput.h"
#include "WindowLib/WindowInputSource.h"
#include "InputLib/Input.h"
#include "HCP65User.h"
#include "HCP65PS2Board.h"
#include "HCP65UARTBoard.h"
#include "WinHCP65Lib/WinHCP65WindowFactory.h"
#include "WinHCP65Lib/WinHCP65Font.h"
#include "WinHCP65Lib/WinHCP65Input.h"
#include "WinHCP65Lib/WinHCP65Theme.h"
#include "WinHCP65Lib/WinHCP65View.h"


#define WINDOW_TEST_STOP_X			250
#define WINDOW_TEST_NO_MOUSE		3
#define WINDOW_TEST_NO_KEYBOARD		4
#define WINDOW_TEST_NOT_SHOWN		5
#define WINDOW_TEST_NO_CLOCK		6
#define WINDOW_TEST_NO_FONT			7
#define WINDOW_TEST_NO_INPUT		8
#define WINDOW_TEST_NOT_TYPED		9
#define WINDOW_TEST_NO_THEME		10
#define WINDOW_TEST_NO_VIEW			11
#define WINDOW_TEST_NOT_HELD		13			//The console hadn't the keyboard,
#define WINDOW_TEST_NOT_LENT		14			//didn't lend it,
#define WINDOW_TEST_NOT_BACK		15			//or didn't take it back.
#define WINDOW_TEST_LEND			0x4C45		//TestHCP65KernalWindow's argument for the console's keyboard.
#define WINDOW_TEST_NO_SCREEN		16			//The program couldn't take the screen,
#define WINDOW_TEST_NOT_UART		17			//the console's input didn't fall back to the UART Board,
#define WINDOW_TEST_UART_HELD		18			//or kept the UART's port once it had the keyboard again.
#define WINDOW_TEST_GUARD			0x4755		//TestHCP65KernalWindow's argument for the console's keyboard taken again.
#define WINDOW_TEST_NOT_CHANGED		12
#define WINDOW_TEST_VIEW			0x5657		//TestHCP65KernalWindow's argument for the view.
#define WINDOW_TEST_VIEW_WIDTH		128
#define WINDOW_TEST_VIEW_HEIGHT		96
#define WINDOW_TEST_FRAME_FIRST		10			//The window palette's entries for the theme's accent
#define WINDOW_TEST_FRAME_SECOND	14			//and its warning colour.
#define WINDOW_TEST_CHANGE_X		200
#define WINDOW_TEST_TEXT			0x5458		//TestHCP65KernalWindow's argument for the label and the text field.
#define WINDOW_TEST_FILES			0x4649		//TestHCP65KernalWindow's argument for the files hard to read.
#define WINDOW_TEST_MANY_FONT		"\\Input\\Many.font65"		//TestWinHCP65WriteManyGlyphsFont's,
#define WINDOW_TEST_MANY_GLYPHS		2200							//of TEST_WIN_HCP65_MANY_GLYPHS glyphs.
#define WINDOW_TEST_LONG_THEME		"\\Input\\Long.theme"			//The Jewel dark theme's file and 70,000 bytes more.
#define WINDOW_TEST_MANY_WRONG		19			//The many glyphs' font wasn't read whole,
#define WINDOW_TEST_LONG_READ		20			//or the long theme was read.
#define WINDOW_TEST_FONT			"\\Input\\Inter14.font65"		//TestWindowLib's Inter 14, written by the test for the card.
#define WINDOW_TEST_THEME			"\\Input\\JewelDark.theme"		//The Jewel dark theme's images, made by the test for the card.
#define WINDOW_TEST_FIELD			"abc"
#define WINDOW_TEST_TYPED			"abca"
#define WINDOW_TEST_STAGE_FONT		1			//KernalPutValue as each part of the start begins, for the test to time.
#define WINDOW_TEST_STAGE_THEME		2
#define WINDOW_TEST_STAGE_COMPONENTS	3
#define WINDOW_TEST_STAGE_INPUT		4
#define WINDOW_TEST_STAGE_DEVICES	5
#define WINDOW_TEST_STAGE_SHOW		6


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
	CWinHCP65View*			mpcView;	//The view whose frame is changed when the pointer passes WINDOW_TEST_CHANGE_X,
	uint8*					mpuiFrame;	//and the frame.  NULL if there is none.
	bool					mbChanged;

public:
	void	Init(CWinHCP65WindowFactory* pcFactory);
	void	SetView(CWinHCP65View* pcView, uint8* puiFrame);
	bool	IsChanged(void) const;
	void	Class(void) override;
	void	Tick(Ptr<CWindow> pWindow, int64 iUpdateTimeInMillieconds, int64 iTotalTimeInMillieconds) override;
	int64	GetTotal(void) const;
};


static uint16	guiArgument;	//The program's argument, a number (KernalArgumentNumber).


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
	mpcView = NULL;
	mpuiFrame = NULL;
	mbChanged = false;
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
	U_Pointer(mpcView);
	U_Pointer(mpuiFrame);
	U_Bool(mbChanged);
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
	if ((mpcView != NULL) && !mbChanged && (sPointer.x >= WINDOW_TEST_CHANGE_X))
	{
		memset(mpuiFrame, WINDOW_TEST_FRAME_SECOND, WINDOW_TEST_VIEW_WIDTH * WINDOW_TEST_VIEW_HEIGHT);
		mpcView->ShowFrame();
		mbChanged = true;
	}
	if (sPointer.x >= WINDOW_TEST_STOP_X)
	{
		pWindow->Stop();
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWindowTestTick::SetView(CWinHCP65View* pcView, uint8* puiFrame)
{
	mpcView = pcView;
	mpuiFrame = puiFrame;
}


bool CWindowTestTick::IsChanged(void) const { return mbChanged; }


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
	bool						bKeyboard;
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
	bKeyboard = pcInput->HasKeyboard();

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
	if (!bKeyboard)
	{
		return WINDOW_TEST_NOT_LENT;
	}
	return (iTotal > 0) ? 0 : WINDOW_TEST_NO_CLOCK;
}


//////////////////////////////////////////////////////////////////////////
//
// The view: the window is the panel colour and the view is the frame.
//
//////////////////////////////////////////////////////////////////////////
static int WindowTestView(CWinHCP65Input* pcInput)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CWindowTestTick>		pTick;
	Ptr<CWindow>				pWindow;
	Ptr<CFlowContainer>			pFlow;
	Ptr<CWinHCP65View>			pView;
	uint8*						puiFrame;
	int							iResult;

	pFactory = OMalloc<CWinHCP65WindowFactory>(&gcMemoryAllocator);
	ORoot()->Add(pFactory);
	pFactory->SetInput(pcInput);
	pTick = OMalloc<CWindowTestTick>(&pFactory);
	pWindow = OMalloc<CWindow>("Window Test", &pFactory, pTick, OMalloc<CClearCanvasDraw>(CJewelTheme::GetDarkColour(TC_Panel)), CFT_RGB, CCO_RGB, CRGB_24bit,
		ARGB_None);
	ORoot()->Add(pWindow);

	puiFrame = (uint8*)malloc(WINDOW_TEST_VIEW_WIDTH * WINDOW_TEST_VIEW_HEIGHT);
	memset(puiFrame, WINDOW_TEST_FRAME_FIRST, WINDOW_TEST_VIEW_WIDTH * WINDOW_TEST_VIEW_HEIGHT);
	pFlow = OMalloc<CFlowContainer>(pWindow);
	pWindow->SetContainer(pFlow);
	pView = OMalloc<CWinHCP65View>(pWindow, &pFactory, WINDOW_TEST_VIEW_WIDTH, WINDOW_TEST_VIEW_HEIGHT);
	pFlow->AddComponent(pView);
	pWindow->Layout();

	iResult = 0;
	if (!pView->SetFrame(puiFrame, WINDOW_TEST_VIEW_WIDTH, WINDOW_TEST_VIEW_HEIGHT, false, 0))
	{
		iResult = WINDOW_TEST_NO_VIEW;
	}
	else
	{
		pTick->SetView(&pView, puiFrame);
		if (!pWindow->Show())
		{
			iResult = WINDOW_TEST_NOT_SHOWN;
		}
		else if (!pTick->IsChanged())
		{
			iResult = WINDOW_TEST_NOT_CHANGED;
		}
		pTick->SetView(NULL, NULL);
		pView->ClearFrame();
	}

	pView = NULL;
	pFlow = NULL;
	ORoot()->Remove(pWindow);
	pWindow = NULL;
	pTick = NULL;
	ORoot()->Remove(pFactory);
	pFactory = NULL;
	free(puiFrame);
	return iResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The label and the text field.  The ticks stop the window when the
// pointer passes the line, as for the boxes.
//
//////////////////////////////////////////////////////////////////////////
static int WindowTestText(CWinHCP65Input* pcInput)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CWindowTestTick>		pTick;
	Ptr<CWindow>				pWindow;
	Ptr<CFont>					pFont;
	Ptr<CWindowTheme>			pTheme;
	Ptr<CFlowContainer>			pFlow;
	Ptr<CLabel>					pLabel;
	Ptr<CTextField>				pField;
	Ptr<CInput>					pInput;
	Ptr<CWindowInputSource>		pSource;
	CComponentInput				cComponentInput;
	int							iResult;

	pFactory = OMalloc<CWinHCP65WindowFactory>(&gcMemoryAllocator);
	ORoot()->Add(pFactory);
	pFactory->SetInput(pcInput);

	pTick = OMalloc<CWindowTestTick>(&pFactory);
	pWindow = OMalloc<CWindow>("Window Test", &pFactory, pTick, OMalloc<CClearCanvasDraw>(CJewelTheme::GetDarkColour(TC_Panel)), CFT_RGB, CCO_RGB, CRGB_24bit,
		ARGB_None);
	ORoot()->Add(pWindow);

	iResult = 0;
	KernalPutValue(WINDOW_TEST_STAGE_FONT);
	pFont = WinHCP65ReadFont(WINDOW_TEST_FONT);
	if (pFont.IsNotNull())
	{
		KernalPutValue(WINDOW_TEST_STAGE_THEME);
		pTheme = WinHCP65ReadJewelDarkTheme(WINDOW_TEST_THEME, pFont);
	}

	if (pFont.IsNull())
	{
		iResult = WINDOW_TEST_NO_FONT;
	}
	else if (pTheme.IsNull())
	{
		iResult = WINDOW_TEST_NO_THEME;
	}
	else
	{
		KernalPutValue(WINDOW_TEST_STAGE_COMPONENTS);
		pFlow = OMalloc<CFlowContainer>(pWindow);
		pWindow->SetContainer(pFlow);
		pLabel = OMalloc<CLabel>(pWindow, pFont, "Hello HCP65");
		pFlow->AddComponent(pLabel);
		pField = OMalloc<CTextField>(pWindow, pTheme, WINDOW_TEST_FIELD);
		pFlow->AddComponent(pField);
		pWindow->Layout();
		pWindow->GetFocus()->SetFocus(pField);

		KernalPutValue(WINDOW_TEST_STAGE_INPUT);
		pInput = OMalloc<CInput>((CNativeInput*)NULL);
		if (!pInput->AddNativeInput(pcInput))  //Which describes the keyboard and the mouse: no XML is read.
		{
			iResult = WINDOW_TEST_NO_INPUT;
		}
		else
		{
			KernalPutValue(WINDOW_TEST_STAGE_DEVICES);
			pSource = OMalloc<CWindowInputSource>(pInput);
			cComponentInput.Init(&pSource, &pWindow);
			cComponentInput.AddKeyboards();
			cComponentInput.AddMice();
			pWindow->SetComponentInput(&cComponentInput);

			KernalPutValue(WINDOW_TEST_STAGE_SHOW);
			if (!pWindow->Show())
			{
				iResult = WINDOW_TEST_NOT_SHOWN;
			}
			else if (strcmp(pField->GetText(), WINDOW_TEST_TYPED) != 0)
			{
				iResult = WINDOW_TEST_NOT_TYPED;
			}
			pWindow->SetComponentInput(NULL);
			cComponentInput.Kill();
		}
	}

	pSource = NULL;
	pInput = NULL;
	pField = NULL;
	pLabel = NULL;
	pFlow = NULL;
	pTheme = NULL;
	pFont = NULL;
	ORoot()->Remove(pWindow);
	pWindow = NULL;
	pTick = NULL;
	ORoot()->Remove(pFactory);
	pFactory = NULL;
	return iResult;
}


//////////////////////////////////////////////////////////////////////////
//
// WINDOW_TEST_GUARD's scene: the keyboard held past the picture, then let
// go.  Run before anything opens the boards.
//
//////////////////////////////////////////////////////////////////////////
static int WindowTestGuard(void)
{
	uint16	uiKeyboard;
	uint16	uiUART;
	uint32	uiDone;
	char	c;

	if (KernalScreenSetMode(KERNAL_SCREEN_320_240) != KERNAL_DEVICE_SUCCESS)
	{
		return WINDOW_TEST_NO_SCREEN;
	}
	if (KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_1, &uiKeyboard) != KERNAL_DEVICE_SUCCESS)
	{
		KernalScreenSetText();
		return WINDOW_TEST_NO_KEYBOARD;
	}
	KernalScreenSetText();

	//The console is used while the program holds the keyboard: its input is the UART Board's TTL port.
	puts("wintest");
	uiDone = 0;
	KernalDeviceRead(KERNAL_STANDARD_INPUT, 0, &c, 1, &uiDone);
	if (KernalDeviceOpen(UART_BOARD_MANUFACTURER, UART_BOARD_NAME, 0, UART_BOARD_TTL, &uiUART) != KERNAL_DEVICE_IN_USE)
	{
		return WINDOW_TEST_NOT_UART;
	}

	//Let go, the console's next read has the keyboard, and the UART's port is free.
	KernalDeviceClose(uiKeyboard);
	uiDone = 0;
	KernalDeviceRead(KERNAL_STANDARD_INPUT, 0, &c, 1, &uiDone);
	if (KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_1, &uiKeyboard) != KERNAL_DEVICE_IN_USE)
	{
		return WINDOW_TEST_NOT_BACK;
	}
	if (KernalDeviceOpen(UART_BOARD_MANUFACTURER, UART_BOARD_NAME, 0, UART_BOARD_TTL, &uiUART) != KERNAL_DEVICE_SUCCESS)
	{
		return WINDOW_TEST_UART_HELD;
	}
	KernalDeviceClose(uiUART);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// WINDOW_TEST_FILES's: the font of many glyphs read whole, its last glyph
// its last (its step its index, as TestWinHCP65ManyGlyphsKey makes its
// key), and the long theme refused.
//
//////////////////////////////////////////////////////////////////////////
static int WindowTestFiles(void)
{
	Ptr<CFont>			pFont;
	Ptr<CWindowTheme>	pTheme;
	SGlyphDescription*	psGlyph;
	uint8				auiKey[2];
	int					iResult;

	iResult = 0;
	pFont = WinHCP65ReadFont(WINDOW_TEST_MANY_FONT);
	if (pFont.IsNull() || (pFont->NumGlyphs() != WINDOW_TEST_MANY_GLYPHS))
	{
		iResult = WINDOW_TEST_MANY_WRONG;
	}
	else
	{
		auiKey[0] = (uint8)(1 + (WINDOW_TEST_MANY_GLYPHS - 1) / 255);
		auiKey[1] = (uint8)(1 + (WINDOW_TEST_MANY_GLYPHS - 1) % 255);
		psGlyph = pFont->GetGlyphDescription(auiKey, 2);
		if ((psGlyph == NULL) || (psGlyph->iStep != WINDOW_TEST_MANY_GLYPHS - 1))
		{
			iResult = WINDOW_TEST_MANY_WRONG;
		}
	}
	pFont = NULL;

	if (iResult == 0)
	{
		pTheme = WinHCP65ReadJewelDarkTheme(WINDOW_TEST_LONG_THEME, Ptr<CFont>());
		if (pTheme.IsNotNull())
		{
			iResult = WINDOW_TEST_LONG_READ;
		}
		pTheme = NULL;
	}
	return iResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(int argc, char** argv)
{
	CWinHCP65Input	cInput;
	int				iResult;
	bool			bLend;
	uint16			uiHandle;

	guiArgument = KernalArgumentNumber(argc, argv);
	if (guiArgument == WINDOW_TEST_GUARD)
	{
		return WindowTestGuard();
	}

	//The ports are opened before anything is written: the console takes the keyboard's when it is first used.
	bLend = guiArgument == WINDOW_TEST_LEND;
	if (bLend)
	{
		puts("wintest");
	}
	cInput.Init();

	TypesInit();
	TypeConverterInit();
	MemoryInit();
	DataIOInit();
	ObjectsInit();
	gcObjects.DisableValidation();

	if (guiArgument == WINDOW_TEST_FILES)
	{
		iResult = WindowTestFiles();
	}
	else if (!cInput.HasMouse())
	{
		iResult = WINDOW_TEST_NO_MOUSE;
	}
	else if (bLend && cInput.HasKeyboard())
	{
		iResult = WINDOW_TEST_NOT_HELD;
	}
	else if (!bLend && !cInput.HasKeyboard())
	{
		iResult = WINDOW_TEST_NO_KEYBOARD;
	}
	else
	{
		if (guiArgument == WINDOW_TEST_TEXT)
		{
			iResult = WindowTestText(&cInput);
		}
		else if (guiArgument == WINDOW_TEST_VIEW)
		{
			iResult = WindowTestView(&cInput);
		}
		else
		{
			iResult = WindowTestRun(&cInput);
			if (bLend && (iResult == 0))
			{
				//The screen is the console's again, and the keyboard with it once the console is used.
				puts("wintest");
				if (cInput.HasKeyboard() || (KernalDeviceOpen(PS2_BOARD_MANUFACTURER, PS2_BOARD_NAME, 0, PS2_BOARD_PORT_1, &uiHandle) != KERNAL_DEVICE_IN_USE))
				{
					iResult = WINDOW_TEST_NOT_BACK;
				}
			}
		}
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

