#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define TestWinHCP65ChangeFolder	_chdir
#else
#include <unistd.h>
#define TestWinHCP65ChangeFolder	chdir
#endif
#include "BaseLib/FileUtil.h"
#include "StandardLib/Objects.h"
#include "InputLib/Input.h"
#include "InputLib/InputCategory.h"
#include "InputLib/InputChordDesc.h"
#include "InputLib/InputChordCriteriaDesc.h"
#include "InputLib/InputDeviceVariableValueConditionDesc.h"
#include "WinHCP65Lib/WinHCP65Colours.h"
#include "WinHCP65Lib/WinHCP65Canvas.h"
#include "WinHCP65Lib/WinHCP65Screen.h"
#include "WinHCP65Lib/WinHCP65View.h"
#include "WindowLib/Focus.h"
#include "WindowLib/ClearCanvasDraw.h"
#include "WindowLib/DamageArea.h"
#include "WindowLib/FlowContainer.h"
#include "WinHCP65Lib/WinHCP65Devices.h"
#include "WinHCP65Lib/WinHCP65Font.h"
#include "WinHCP65Lib/WinHCP65Input.h"
#include "WinHCP65Lib/WinHCP65Keys.h"
#include "WinHCP65Lib/WinHCP65Theme.h"
#include "WinHCP65Lib/WinHCP65WindowFactory.h"
#include "BaseLib/GlobalMemoryAllocator.h"
#include "SupportLib/ColourARGB32.h"
#include "SupportLib/FontReader.h"
#include "SupportLib/FontColours.h"
#include "SupportLib/TrueTypeFontFactory.h"
#include "SupportLib/FontDescription.h"
#include "WindowLib/Window.h"
#include "WindowLib/Canvas.h"
#include "WindowLib/JewelTheme.h"
#include "WindowLib/ButtonImages.h"
#include "WindowLib/CheckBoxImages.h"
#include "WindowLib/ScrollBarImages.h"
#include "WindowLib/ThemeImage.h"
#include "TestHCP65Kernal.h"
#include "TestWinHCP65.h"
#include "TestLib/Assert.h"


//WinInputLib's descriptions, from the test's folder.
#define TEST_WIN_HCP65_XML	".." _FS_ ".." _FS_ ".." _FS_ ".." _FS_ "CommonLibraries" _FS_ "Libraries" _FS_ "WinInputLib" _FS_ "xml"

//TestWindowLib's folder, from the test's, and its font from there: the font's files name each other from that folder.
#define TEST_WIN_HCP65_FONT_ROOT	".." _FS_ ".." _FS_ ".." _FS_ ".." _FS_ "CommonLibraries" _FS_ "Tests" _FS_ "TestWindowLib" _FS_ "TestWindowLib"
#define TEST_WIN_HCP65_FONT			"Input" _FS_ "TrueTypeFont" _FS_ "Inter-Regular-14pt.font"
#define TEST_WIN_HCP65_SMALL_TTF	TEST_WIN_HCP65_FONT_ROOT _FS_ "Input" _FS_ "TrueTypeFont" _FS_ "InterVariable.ttf"
#define TEST_WIN_HCP65_SMALL_SIZE	12.0f		//The HCP65's own font's pixels (DRGViewPlan G2d-1, question (v)).

//A direct colour pixel (HCP65User.h's KERNAL_SCREEN_RGB).


//////////////////////////////////////////////////////////////////////////
//
// A colour read is the one expected.
//
//////////////////////////////////////////////////////////////////////////
static void AssertWinHCP65Colour(uint8 uiRed, uint8 uiGreen, uint8 uiBlue, uint8 r, uint8 g, uint8 b)
{
	AssertInt(uiRed, r);
	AssertInt(uiGreen, g);
	AssertInt(uiBlue, b);
}


//////////////////////////////////////////////////////////////////////////
//
// A theme's colours are the window palette's entries, 1 on, in the order
// they are added; the second of two the same is the first's entry.  Index
// is a colour as windows are drawn, an entry always (0 only while there
// are no colours), and Edge the entry of a partly covered pixel.  Index
// remembers the last colour it was asked for: a colour added since is
// its own entry, though it was another's before.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65Colours(void)
{
	CWinHCP65Colours	cColours;
	int					i;
	uint8				r;
	uint8				g;
	uint8				b;

	cColours.Init();
	AssertSize(0, cColours.NumWindowColours());
	AssertInt(0, cColours.Index(0, 0, 0));
	AssertInt(0, cColours.Index(9, 9, 9));

	AssertTrue(cColours.AddWindowColour(0x2B, 0x2D, 0x31));
	AssertTrue(cColours.AddWindowColour(0xFF, 0xFF, 0xFF));
	AssertTrue(cColours.AddWindowColour(0x2B, 0x2D, 0x31));
	AssertTrue(cColours.AddWindowColour(0x35, 0x74, 0xF0));
	AssertSize(4, cColours.NumWindowColours());

	//Windows are drawn in the palette's entries: a theme's colour is its own, any other the nearest's, never 0.
	AssertInt(1, cColours.Index(0x2B, 0x2D, 0x31));
	AssertInt(2, cColours.Index(0xFF, 0xFF, 0xFF));
	AssertInt(4, cColours.Index(0x35, 0x74, 0xF0));
	AssertInt(1, cColours.Index(0x2B, 0x2D, 0x30));
	AssertInt(1, cColours.Index(0, 0, 0));
	AssertInt(2, cColours.Index(250, 250, 250));
	AssertInt(4, cColours.Index(0x30, 0x70, 0xE0));
	AssertInt(4, cColours.Index(0x30, 0x70, 0xE0));
	AssertInt(2, cColours.Index(200, 200, 201));

	//Text's edges: white on the first colour, then blue on the third, which is the first's entry.  A pair has six
	//entries between its background and its text, after the colours' 63 and entry 0.
	AssertSize(0, cColours.NumPairs());
	AssertInt(2, cColours.Edge(2, 1, 128));
	AssertInt(1, cColours.Edge(2, 1, 127));
	AssertTrue(cColours.AddPair(1, 0));
	AssertTrue(cColours.AddPair(3, 2));
	AssertFalse(cColours.AddPair(4, 0));
	AssertFalse(cColours.AddPair(0, 4));
	AssertSize(2, cColours.NumPairs());
	AssertInt(1, cColours.Edge(2, 1, 0));
	AssertInt(1, cColours.Edge(2, 1, 18));
	AssertInt(64, cColours.Edge(2, 1, 19));
	AssertInt(67, cColours.Edge(2, 1, 128));
	AssertInt(69, cColours.Edge(2, 1, 236));
	AssertInt(2, cColours.Edge(2, 1, 237));
	AssertInt(2, cColours.Edge(2, 1, 255));
	AssertInt(70, cColours.Edge(4, 1, 19));
	AssertInt(73, cColours.Edge(4, 1, 128));
	//A pair the palette hasn't: whichever is more of the pixel.
	AssertInt(2, cColours.Edge(4, 2, 127));
	AssertInt(4, cColours.Edge(4, 2, 128));
	AssertInt(1, cColours.Edge(1, 2, 128));
	AssertInt(2, cColours.Edge(2, 2, 100));

	//Each entry's colour, as the Video Board's driver loads the palette: an edge's level is between its pair's
	//background and text, rounded.  Entries the palette has no colour in are black.
	AssertTrue(cColours.Colour(0, &r, &g, &b));
	AssertWinHCP65Colour(0, 0, 0, r, g, b);
	AssertTrue(cColours.Colour(3, &r, &g, &b));
	AssertWinHCP65Colour(0x2B, 0x2D, 0x31, r, g, b);
	AssertTrue(cColours.Colour(4, &r, &g, &b));
	AssertWinHCP65Colour(0x35, 0x74, 0xF0, r, g, b);
	AssertFalse(cColours.Colour(5, &r, &g, &b));
	AssertWinHCP65Colour(0, 0, 0, r, g, b);
	AssertTrue(cColours.Colour(64, &r, &g, &b));
	AssertWinHCP65Colour(73, 75, 78, r, g, b);
	AssertTrue(cColours.Colour(67, &r, &g, &b));
	AssertWinHCP65Colour(164, 165, 167, r, g, b);
	AssertTrue(cColours.Colour(69, &r, &g, &b));
	AssertWinHCP65Colour(225, 225, 226, r, g, b);
	AssertTrue(cColours.Colour(70, &r, &g, &b));
	AssertWinHCP65Colour(44, 55, 76, r, g, b);
	AssertFalse(cColours.Colour(76, &r, &g, &b));
	AssertFalse(cColours.Colour(255, &r, &g, &b));

	//The colour Index was last asked for, then added: its own entry, no longer the nearest's.
	AssertInt(1, cColours.Index(4, 12, 9));
	AssertTrue(cColours.AddWindowColour(4, 12, 9));
	AssertInt(5, cColours.Index(4, 12, 9));

	//No more than the palette's 63.
	for (i = 5; i < VIDEO_WINDOW_NUM_COLOURS; i++)
	{
		AssertTrue(cColours.AddWindowColour((uint8)i, (uint8)(i * 3), 9));
	}
	AssertFalse(cColours.AddWindowColour(1, 2, 3));
	AssertSize(VIDEO_WINDOW_NUM_COLOURS, cColours.NumWindowColours());
	AssertInt(VIDEO_WINDOW_NUM_COLOURS, cColours.Index(62, 186, 9));
	AssertInt(1, cColours.Index(0x2B, 0x2D, 0x31));
	cColours.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The bytes a key sends and the key they end.
//
//////////////////////////////////////////////////////////////////////////
static void AssertWinHCP65Key(CWinHCP65Keys* pcKeys, const uint8* puiBytes, size uiNumBytes, uint16 uiMakeCode, uint16 uiFlags, uint16 uiVKey)
{
	SWinHCP65RawKey	sKey;
	size			i;

	memset(&sKey, 0xEE, sizeof(sKey));
	for (i = 0; i + 1 < uiNumBytes; i++)
	{
		AssertFalse(pcKeys->Byte(puiBytes[i], &sKey));
	}
	AssertTrue(pcKeys->Byte(puiBytes[uiNumBytes - 1], &sKey));
	AssertInt(uiMakeCode, sKey.usMakeCode);
	AssertInt(uiFlags, sKey.usFlags);
	AssertInt(uiVKey, sKey.usVKey);
	AssertInt(0, sKey.usReserved);
	AssertInt(0, (int)sKey.uiMessage);
	AssertInt(0, (int)sKey.uiExtraInformation);
}


//////////////////////////////////////////////////////////////////////////
//
// A PS/2 keyboard's bytes (scan code set 2) as Windows raw input's keys:
// a key pressed and let go, an extended key (E0), the shifts a keyboard
// fakes around some of those, which are no key's, Pause's eight bytes,
// and what isn't a key's at all.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65Keys(void)
{
	static const uint8	auiA[] = { 0x1C };
	static const uint8	auiAUp[] = { 0xF0, 0x1C };
	static const uint8	auiEnter[] = { 0x5A };
	static const uint8	auiPadEnter[] = { 0xE0, 0x5A };
	static const uint8	auiPad8[] = { 0x75 };
	static const uint8	auiUp[] = { 0xE0, 0x75 };
	static const uint8	auiUpUp[] = { 0xE0, 0xF0, 0x75 };
	static const uint8	auiUpFaked[] = { 0xE0, 0x12, 0xE0, 0x75 };
	static const uint8	auiUpUpFaked[] = { 0xE0, 0xF0, 0x75, 0xE0, 0xF0, 0x12 };
	static const uint8	auiPause[] = { 0xE1, 0x14, 0x77, 0xE1, 0xF0, 0x14, 0xF0, 0x77 };
	static const uint8	auiShift[] = { 0x12 };
	static const uint8	auiEscape[] = { 0x76 };
	CWinHCP65Keys		cKeys;
	SWinHCP65RawKey		sKey;

	cKeys.Init();
	AssertWinHCP65Key(&cKeys, auiA, sizeof(auiA), 0x1E, 0, 'A');
	AssertWinHCP65Key(&cKeys, auiAUp, sizeof(auiAUp), 0x1E, WIN_HCP65_KEY_BREAK, 'A');
	AssertWinHCP65Key(&cKeys, auiEnter, sizeof(auiEnter), 0x1C, 0, 13);
	AssertWinHCP65Key(&cKeys, auiPadEnter, sizeof(auiPadEnter), 0x1C, WIN_HCP65_KEY_E0, 13);
	AssertWinHCP65Key(&cKeys, auiPad8, sizeof(auiPad8), 0x48, 0, 38);
	AssertWinHCP65Key(&cKeys, auiUp, sizeof(auiUp), 0x48, WIN_HCP65_KEY_E0, 38);
	AssertWinHCP65Key(&cKeys, auiUpUp, sizeof(auiUpUp), 0x48, WIN_HCP65_KEY_E0 | WIN_HCP65_KEY_BREAK, 38);
	AssertWinHCP65Key(&cKeys, auiShift, sizeof(auiShift), 0x2A, 0, 16);
	AssertWinHCP65Key(&cKeys, auiEscape, sizeof(auiEscape), 0x01, 0, 27);

	//The faked shift before an arrow is dropped, and the one after its release leaves nothing behind.
	AssertWinHCP65Key(&cKeys, auiUpFaked, sizeof(auiUpFaked), 0x48, WIN_HCP65_KEY_E0, 38);
	AssertWinHCP65Key(&cKeys, auiUpUpFaked, 3, 0x48, WIN_HCP65_KEY_E0 | WIN_HCP65_KEY_BREAK, 38);
	AssertFalse(cKeys.Byte(auiUpUpFaked[3], &sKey));
	AssertFalse(cKeys.Byte(auiUpUpFaked[4], &sKey));
	AssertFalse(cKeys.Byte(auiUpUpFaked[5], &sKey));
	AssertWinHCP65Key(&cKeys, auiA, sizeof(auiA), 0x1E, 0, 'A');

	//Pause, which is never let go, then a key as before.
	AssertWinHCP65Key(&cKeys, auiPause, sizeof(auiPause), WIN_HCP65_PAUSE_MAKE, WIN_HCP65_KEY_E1, WIN_HCP65_PAUSE_VKEY);
	AssertWinHCP65Key(&cKeys, auiAUp, sizeof(auiAUp), 0x1E, WIN_HCP65_KEY_BREAK, 'A');

	//An answer to a command (FA) and a code no key has are dropped, with the E0 or F0 before them.
	AssertFalse(cKeys.Byte(0xFA, &sKey));
	AssertFalse(cKeys.Byte(0xF0, &sKey));
	AssertFalse(cKeys.Byte(0x02, &sKey));
	AssertWinHCP65Key(&cKeys, auiA, sizeof(auiA), 0x1E, 0, 'A');
	AssertFalse(cKeys.Byte(0xE0, &sKey));
	AssertFalse(cKeys.Byte(0x02, &sKey));
	AssertWinHCP65Key(&cKeys, auiPad8, sizeof(auiPad8), 0x48, 0, 38);
}


//////////////////////////////////////////////////////////////////////////
//
// What ToString leaves out of a device's description: each source's
// generics, the category's having them, and the variables with their
// values and what each value needs (a chord's key or generic, or another
// variable's value).
//
//////////////////////////////////////////////////////////////////////////
static void TestWinHCP65DescribeRest(CInputDeviceDesc* pcDesc, CChars* psz)
{
	SSetIterator									sIter;
	SSetIterator									sValueIter;
	CInputSourceDesc*								pcSource;
	CInputDeviceVariableDesc*						pcVariable;
	CInputDeviceVariableValueDesc*					pcValue;
	CInputDeviceVariableValueConditionDesc*			pcCondition;
	CInputDeviceVariableValueConditionVariableDesc*	pcVariableCondition;
	CInputChordActiveDesc*							pcActive;
	CInputCategoryGeneric*							pcGeneric;
	bool											bExists;
	bool											bValue;
	size											i;

	psz->Append("Physical: ");
	psz->AppendBool(pcDesc->IsPhysical());
	psz->Append(", format: ");
	psz->Append(pcDesc->GetDataFormat()->GetCommonName());
	psz->AppendNewLine();
	bExists = pcDesc->StartInputsIteration(&sIter, &pcSource);
	while (bExists)
	{
		psz->Append(pcSource->GetFriendlyName());
		psz->Append(":");
		for (i = 0; i < pcSource->GetGenerics()->NumElements(); i++)
		{
			pcGeneric = pcSource->GetGenerics()->GetPtr(i);
			psz->Append(" [");
			psz->Append(pcGeneric->GetName());
			psz->Append("]");
			psz->AppendBool(pcDesc->GetCategory()->ContainsGeneric(pcGeneric));
		}
		psz->AppendNewLine();
		bExists = pcDesc->IterateInputs(&sIter, &pcSource);
	}

	bExists = pcDesc->StartVariablesIteration(&sIter, &pcVariable);
	while (bExists)
	{
		psz->Append("Variable ");
		psz->Append(pcVariable->GetName());
		psz->AppendNewLine();
		bValue = pcVariable->StartValuesIteration(&sValueIter, &pcValue);
		while (bValue)
		{
			psz->Append("  ");
			psz->Append(pcValue->GetName());
			psz->Append(pcValue->IsInitial() ? " (initial)" : "");
			for (i = 0; i < pcValue->GetConditions()->NumElements(); i++)
			{
				pcCondition = (CInputDeviceVariableValueConditionDesc*)pcValue->GetConditions()->Get(i);
				if (pcCondition->IsChord())
				{
					pcActive = (CInputChordActiveDesc*)((CInputDeviceVariableValueConditionChordDesc*)pcCondition)->mpcChordDesc->GetRootCriteriaDesc();
					psz->Append((pcActive->GetType() == ICCDT_Active) ? ", active " : ", inactive ");
					psz->Append(((CInputDeviceVariableValueConditionChordDesc*)pcCondition)->mpcChordDesc->GetActionName());
					psz->Append(" ");
					psz->Append(pcActive->mpcGeneric ? pcActive->mpcGeneric->GetName() : pcActive->GetSourceDesc()->GetFriendlyName());
				}
				else
				{
					pcVariableCondition = (CInputDeviceVariableValueConditionVariableDesc*)pcCondition;
					psz->Append(", when ");
					psz->Append(pcVariableCondition->mpcVariableValueDesc->GetVariableDesc()->GetName());
					psz->Append(" is ");
					psz->Append(pcVariableCondition->mpcVariableValueDesc->GetName());
				}
			}
			psz->AppendNewLine();
			bValue = pcVariable->IterateValues(&sValueIter, &pcValue);
		}
		bExists = pcDesc->IterateVariables(&sIter, &pcVariable);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The keyboard and the mouse WinHCP65DescribeDevices makes from its
// tables are the ones InputLib reads from WinInputLib's XML: the tables
// are made from that XML (DeviceTables.py), and this says they still are.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65Devices(void)
{
	static const char* const	aszIDs[] = { WIN_HCP65_KEYBOARD_DESCRIPTION, WIN_HCP65_MOUSE_DESCRIPTION };
	Ptr<CInput>					pRead;
	Ptr<CInput>					pMade;
	CInputDeviceDesc*			pcRead;
	CInputDeviceDesc*			pcMade;
	CChars						szRead;
	CChars						szMade;
	size						i;

	DataIOInit();
	ObjectsInit();

	pRead = OTMallocHeldByRoot<CInput>((CNativeInput*)NULL);
	AssertTrue(pRead->Read(TEST_WIN_HCP65_XML));
	pMade = OTMallocHeldByRoot<CInput>((CNativeInput*)NULL);
	AssertTrue(WinHCP65DescribeDevices(pMade->GetDevices()));
	AssertTrue(WinHCP65DescribeDevices(pMade->GetDevices()));  //Described already: nothing is made twice.

	for (i = 0; i < sizeof(aszIDs) / sizeof(aszIDs[0]); i++)
	{
		pcRead = pRead->GetDevices()->GetDescription(aszIDs[i]);
		pcMade = pMade->GetDevices()->GetDescription(aszIDs[i]);
		AssertNotNull(pcRead);
		AssertNotNull(pcMade);
		if (pcRead && pcMade)
		{
			szRead.Init();
			szMade.Init();
			pcRead->ToString(&szRead);
			pcMade->ToString(&szMade);
			AssertTrue(szRead.Length() > 1000);
			AssertString(szRead.Text(), szMade.Text());
			szRead.Clear();
			szMade.Clear();
			TestWinHCP65DescribeRest(pcRead, &szRead);
			TestWinHCP65DescribeRest(pcMade, &szMade);
			AssertTrue(szRead.Length() > 100);
			AssertString(szRead.Text(), szMade.Text());
			szRead.Kill();
			szMade.Kill();
		}
	}

	//The XML read after the tables changes nothing of theirs, and a program that has read it is left with its own.
	pcMade = pRead->GetDevices()->GetDescription(WIN_HCP65_KEYBOARD_DESCRIPTION);
	AssertTrue(WinHCP65DescribeDevices(pRead->GetDevices()));
	AssertPointer(pcMade, pRead->GetDevices()->GetDescription(WIN_HCP65_KEYBOARD_DESCRIPTION));

	ORoot()->Remove(pRead);
	ORoot()->Remove(pMade);
	pRead = NULL;
	pMade = NULL;
	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
}


//////////////////////////////////////////////////////////////////////////
//
// The next update's place is (x, y), and the factory puts the pointer
// there as it reads the input.
//
//////////////////////////////////////////////////////////////////////////
static void AssertWinHCP65UpdatePlace(Ptr<CWinHCP65WindowFactory> pFactory, CWinHCP65Input* pcInput, int32 x, int32 y)
{
	SInt32Vec2	sPlace;

	AssertTrue(pcInput->HasEvents());
	AssertTrue(pcInput->GetUpdatePlace(&sPlace));
	AssertInt(x, sPlace.x);
	AssertInt(y, sPlace.y);
	pFactory->ReadInput();
	pFactory->GetPointer(&sPlace);
	AssertInt(x, sPlace.x);
	AssertInt(y, sPlace.y);
}


//////////////////////////////////////////////////////////////////////////
//
// Each update's events and where the factory puts the pointer for them,
// for mouse events that come before the window reads them, each with the
// place the kernal gives it: a move, a click there, a move away; a press
// there and a release elsewhere, and the wheel turned where it was let
// go; a move.  An update ends where the pointer leaves the place of a
// button or a turn, so each is taken where it happened.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65ClickPlaces(void)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CInput>					pInput;
	CWinHCP65Input				cInput;
	SInt32Vec2					sPlace;
	uint8						uiLeft;

	DataIOInit();
	ObjectsInit();

	uiLeft = 0x01;  //HCP65PS2Board.h's PS2_MOUSE_PACKET_LEFT.
	cInput.Init();
	pInput = OTMallocHeldByRoot<CInput>((CNativeInput*)NULL);
	AssertTrue(pInput->AddNativeInput(&cInput));
	pFactory = OTMallocHeldByRoot<CWinHCP65WindowFactory>(&gcMemoryAllocator);
	pFactory->SetInput(&cInput);
	AssertFalse(cInput.HasEvents());
	AssertFalse(cInput.GetUpdatePlace(&sPlace));

	cInput.MouseMoved(5, 5, 0, 0, 0, 15, 15);
	cInput.MouseMoved(5, 5, 0, uiLeft, 0, 20, 20);
	cInput.MouseMoved(0, 0, 0, 0, uiLeft, 20, 20);
	cInput.MouseMoved(30, 30, 0, 0, 0, 50, 50);
	cInput.MouseMoved(0, 0, 0, uiLeft, 0, 50, 50);
	cInput.MouseMoved(20, 10, 0, 0, uiLeft, 70, 60);
	cInput.MouseMoved(0, 0, 1, 0, 0, 70, 60);
	cInput.MouseMoved(20, 30, 0, 0, 0, 90, 90);

	//The move and the click.
	AssertWinHCP65UpdatePlace(pFactory, &cInput, 20, 20);
	pInput->Update();
	//The move away and the press.
	AssertWinHCP65UpdatePlace(pFactory, &cInput, 50, 50);
	pInput->Update();
	//The release and the turn.
	AssertWinHCP65UpdatePlace(pFactory, &cInput, 70, 60);
	pInput->Update();
	//The last move.
	AssertWinHCP65UpdatePlace(pFactory, &cInput, 90, 90);
	pInput->Update();
	AssertFalse(cInput.HasEvents());
	AssertFalse(cInput.GetUpdatePlace(&sPlace));

	ORoot()->Remove(pFactory);
	pFactory = NULL;
	ORoot()->Remove(pInput);
	pInput = NULL;
	cInput.Kill();
	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
}


//////////////////////////////////////////////////////////////////////////
//
// A little endian uint16 in a file's bytes, and one set.
//
//////////////////////////////////////////////////////////////////////////
static uint16 TestWinHCP65Uint16(void* pvFile, size uiAt)
{
	return (uint16)(((uint8*)pvFile)[uiAt] | (((uint8*)pvFile)[uiAt + 1] << 8));
}


static void TestWinHCP65SetUint16(void* pvFile, size uiAt, uint16 uiValue)
{
	((uint8*)pvFile)[uiAt] = (uint8)uiValue;
	((uint8*)pvFile)[uiAt + 1] = (uint8)(uiValue >> 8);
}


//////////////////////////////////////////////////////////////////////////
//
// A file of uiSize bytes, in place of any there.
//
//////////////////////////////////////////////////////////////////////////
static void TestWinHCP65WriteBytes(const char* szFileName, void* pvBytes, lsize uiSize)
{
	CFileBasic	cFile;
	CFileUtil	cFileUtil;

	cFileUtil.Delete(szFileName);  //Writing over a longer one would leave its end.
	cFile.Init(DiskFile(szFileName));
	AssertTrue(cFile.Open(EFM_Write_Create));
	AssertTrue(cFile.WriteData(pvBytes, uiSize));
	cFile.Close();
	cFile.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool TestWinHCP65AddZeros(const char* szFileName, lsize uiBytes)
{
	CFileBasic	cFile;
	void*		pvFile;
	lsize		uiSize;
	bool		bResult;

	cFile.Init(DiskFile(szFileName));
	if (!cFile.Open(EFM_Read))
	{
		cFile.Kill();
		return false;
	}
	uiSize = (lsize)cFile.Size();
	pvFile = calloc(1, uiSize + uiBytes);
	bResult = cFile.ReadData(pvFile, uiSize);
	cFile.Close();
	cFile.Kill();
	if (bResult)
	{
		TestWinHCP65WriteBytes(szFileName, pvFile, uiSize + uiBytes);
	}
	free(pvFile);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The many glyph font's key of a glyph: two bytes, neither 0.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65ManyGlyphsKey(size uiGlyph, uint8* puiKey)
{
	puiKey[0] = (uint8)(1 + uiGlyph / 255);
	puiKey[1] = (uint8)(1 + uiGlyph % 255);
}


//////////////////////////////////////////////////////////////////////////
//
// Each glyph is a pixel's rectangle of a picture that is all covered.
//
//////////////////////////////////////////////////////////////////////////
bool TestWinHCP65WriteManyGlyphsFont(const char* szFileName, size uiGlyphs)
{
	CFileBasic	cFile;
	CFileUtil	cFileUtil;
	uint8		auiKey[WIN_HCP65_FONT_KEY_MOST];
	int16		ai[10];
	uint8		auiCoverage[TEST_WIN_HCP65_MANY_SIZE * TEST_WIN_HCP65_MANY_SIZE];
	size		i;
	bool		bResult;

	cFileUtil.Delete(szFileName);
	cFile.Init(DiskFile(szFileName));
	if (!cFile.Open(EFM_Write_Create))
	{
		cFile.Kill();
		return false;
	}
	bResult = cFile.WriteData(WIN_HCP65_FONT_MAGIC, 4);
	bResult &= cFile.WriteInt8((uint8)4);
	bResult &= cFile.WriteData("Many", 4);
	bResult &= cFile.WriteInt16((int16)4);
	bResult &= cFile.WriteInt16((int16)12);
	bResult &= cFile.WriteInt16((int16)4);
	bResult &= cFile.WriteInt16((uint16)TEST_WIN_HCP65_MANY_SIZE);
	bResult &= cFile.WriteInt16((uint16)TEST_WIN_HCP65_MANY_SIZE);
	bResult &= cFile.WriteInt16((uint16)uiGlyphs);
	memset(auiKey, 0, sizeof(auiKey));
	memset(ai, 0, sizeof(ai));
	ai[2] = 1;		//A pixel wide and high at 0, 0.
	ai[3] = 1;
	for (i = 0; bResult && (i < uiGlyphs); i++)
	{
		TestWinHCP65ManyGlyphsKey(i, auiKey);
		bResult &= cFile.WriteInt8((uint8)2);
		bResult &= cFile.WriteData(auiKey, WIN_HCP65_FONT_KEY_MOST);
		bResult &= cFile.WriteInt16((int16)i);
		bResult &= cFile.WriteData(ai, sizeof(ai));
	}
	memset(auiCoverage, 0xFF, sizeof(auiCoverage));
	bResult &= cFile.WriteData(auiCoverage, sizeof(auiCoverage));
	bResult &= cFile.Close();
	cFile.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// A font of TEST_WIN_HCP65_MANY_GLYPHS glyphs, more than 64KB of them, is
// read whole (HCP65CleanupPlan1 W1: their bytes were a 16 bit size on the
// W65C816, which wrapped; the Window kernal test reads the same file on
// the machine).
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65FontManyGlyphs(void)
{
	CChars				szFile;
	Ptr<CFont>			pRead;
	SGlyphDescription*	psGlyph;
	uint8				auiKey[2];

	DataIOInit();
	ObjectsInit();

	szFile.Init(TestKernalOutput("Many.font65"));
	AssertTrue(TestWinHCP65WriteManyGlyphsFont(szFile.Text(), TEST_WIN_HCP65_MANY_GLYPHS));
	pRead = WinHCP65ReadFont(szFile.Text(), FONT_COLOURS_WHITE);
	AssertTrue(pRead.IsNotNull());
	if (pRead.IsNotNull())
	{
		AssertSize(TEST_WIN_HCP65_MANY_GLYPHS, pRead->NumGlyphs());
		TestWinHCP65ManyGlyphsKey(TEST_WIN_HCP65_MANY_GLYPHS - 1, auiKey);
		psGlyph = pRead->GetGlyphDescription(auiKey, 2);
		AssertTrue(psGlyph != NULL);
		if (psGlyph)
		{
			AssertInt(TEST_WIN_HCP65_MANY_GLYPHS - 1, psGlyph->iStep);
		}
	}
	pRead = NULL;
	szFile.Kill();

	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
}


//////////////////////////////////////////////////////////////////////////
//
// A factory takes WIN_HCP65_MAX_WINDOWS windows and refuses the next
// (HCP65CleanupPlan1 W4: it seemed taken, and the window made).  One it
// has already is taken again.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65ManyWindows(void)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CWindow>				apWindows[WIN_HCP65_MAX_WINDOWS + 1];
	SLogConfig					sLog;
	size						i;

	DataIOInit();
	ObjectsInit();

	pFactory = OTMallocHeldByRoot<CWinHCP65WindowFactory>(&gcMemoryAllocator);
	for (i = 0; i <= WIN_HCP65_MAX_WINDOWS; i++)
	{
		apWindows[i] = OTMalloc<CWindow>("Many", &pFactory, Ptr<CWindowTick>(), Ptr<CCanvasDraw>(), CFT_RGB, CCO_RGB, CRGB_24bit, ARGB_None);
		ORoot()->Add(apWindows[i]);
	}
	for (i = 0; i < WIN_HCP65_MAX_WINDOWS; i++)
	{
		AssertTrue(pFactory->AddWindow((CWinHCP65Window*)apWindows[i]->GetNativeWindow()));
	}
	AssertTrue(pFactory->AddWindow((CWinHCP65Window*)apWindows[0]->GetNativeWindow()));
	sLog = gcLogger.SetSilent();
	AssertFalse(pFactory->AddWindow((CWinHCP65Window*)apWindows[WIN_HCP65_MAX_WINDOWS]->GetNativeWindow()));
	gcLogger.SetConfig(&sLog);
	for (i = 0; i <= WIN_HCP65_MAX_WINDOWS; i++)
	{
		pFactory->RemoveWindow((CWinHCP65Window*)apWindows[i]->GetNativeWindow());
		ORoot()->Remove(apWindows[i]);
		apWindows[i] = NULL;
	}
	ORoot()->Remove(pFactory);
	pFactory = NULL;

	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
}


//////////////////////////////////////////////////////////////////////////
//
// The Jewel dark theme, made here as WindowLib makes it everywhere, on
// one of the back end's windows that is never shown.  The objects must be
// up.
//
//////////////////////////////////////////////////////////////////////////
static Ptr<CWindowTheme> TestWinHCP65MakeTheme(Ptr<CWinHCP65WindowFactory>& pFactory, Ptr<CWindow>& pWindow)
{
	pFactory = OTMallocHeldByRoot<CWinHCP65WindowFactory>(&gcMemoryAllocator);
	pWindow = OTMallocHeldByRoot<CWindow>("Theme", &pFactory, Ptr<CWindowTick>(), Ptr<CCanvasDraw>(), CFT_RGB, CCO_RGB, CRGB_24bit, ARGB_None);
	return CJewelTheme::CreateDarkTheme(pWindow, Ptr<CFont>());
}


//////////////////////////////////////////////////////////////////////////
//
// Writes the Jewel dark theme's images as the file the HCP65 reads
// (WinHCP65Theme.h), for a card.  It brings the objects up and takes them
// down again.
//
//////////////////////////////////////////////////////////////////////////
bool TestWinHCP65WriteThemeFile(const char* szFileName)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CWindow>				pWindow;
	Ptr<CWindowTheme>			pTheme;
	CWinHCP65Colours			cColours;
	bool						bResult;

	DataIOInit();
	ObjectsInit();

	pTheme = TestWinHCP65MakeTheme(pFactory, pWindow);
	cColours.Init();
	WinHCP65JewelDarkColours(&cColours);
	bResult = pTheme.IsNotNull() && WinHCP65WriteTheme(pTheme, &cColours, szFileName);
	cColours.Kill();

	pTheme = NULL;
	ORoot()->Remove(pWindow);
	pWindow = NULL;
	ORoot()->Remove(pFactory);
	pFactory = NULL;

	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// Two cels are the same picture: their sizes, offsets and alignment, and
// each pixel of the read one the made one's colour's entry and its
// opacity.
//
//////////////////////////////////////////////////////////////////////////
static void AssertWinHCP65ThemeCel(Ptr<CImageCel> pMade, Ptr<CImageCel> pRead, CWinHCP65Colours* pcColours)
{
	CSubImage*	pcMade;
	CSubImage*	pcRead;
	CImage*		pcMadeImage;
	CImage*		pcReadImage;
	uint8*		puiMade;
	uint8*		puiRead;
	int32		x;
	int32		y;
	size		uiWrong;

	AssertBool(pMade.IsNull(), pRead.IsNull());
	if (pMade.IsNull() || pRead.IsNull())
	{
		return;
	}
	pcMade = pMade->GetSubImage();
	pcRead = pRead->GetSubImage();
	AssertInt(pcMade->GetImageWidth(), pcRead->GetImageWidth());
	AssertInt(pcMade->GetImageHeight(), pcRead->GetImageHeight());
	AssertInt(pcMade->GetFullWidth(), pcRead->GetFullWidth());
	AssertInt(pcMade->GetFullHeight(), pcRead->GetFullHeight());
	AssertInt(pcMade->GetImageLeft(), pcRead->GetImageLeft());
	AssertInt(pcMade->GetImageTop(), pcRead->GetImageTop());
	AssertInt(pcMade->msAlignment.x, pcRead->msAlignment.x);
	AssertInt(pcMade->msAlignment.y, pcRead->msAlignment.y);

	//The made one is red, green, blue and opacity, a byte each in that order; the read one entry and coverage.
	pcMadeImage = &pMade->GetSourceImage();
	pcReadImage = &pRead->GetSourceImage();
	AssertSize(4, pcMadeImage->GetPixelByteStride());
	AssertSize(2, pcReadImage->GetPixelByteStride());
	uiWrong = 0;
	for (y = 0; y < pcMade->GetImageHeight(); y++)
	{
		puiMade = &((uint8*)pcMadeImage->GetData())[((size)(pcMade->mcImageRect.GetTop() + y) * pcMadeImage->GetWidth() + (size)pcMade->mcImageRect.GetLeft()) * 4];
		puiRead = &((uint8*)pcReadImage->GetData())[((size)(pcRead->mcImageRect.GetTop() + y) * pcReadImage->GetWidth() + (size)pcRead->mcImageRect.GetLeft()) * 2];
		for (x = 0; x < pcMade->GetImageWidth(); x++)
		{
			if ((puiRead[1] != puiMade[3]) || (puiRead[0] != ((puiMade[3] == 0) ? 0 : pcColours->Index(puiMade[0], puiMade[1], puiMade[2]))))
			{
				uiWrong++;
			}
			puiMade += 4;
			puiRead += 2;
		}
	}
	AssertSize(0, uiWrong);
}


//////////////////////////////////////////////////////////////////////////
//
// A theme's images written for the HCP65 and read back are the theme's:
// every cel of the button sets, the check boxes, the scroll bars and the
// images, and the sets' sizes and colours.  The rest of the read theme
// (colours, sizes) is the Jewel dark theme's.  A file that isn't a
// theme's, or is cut short, isn't read.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65Theme(void)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CWindow>				pWindow;
	Ptr<CWindowTheme>			pMade;
	Ptr<CWindowTheme>			pRead;
	CWinHCP65Colours			cColours;
	CChars						szFile;
	CChars						szShort;
	CFileBasic					cFile;
	CFileUtil					cFileUtil;
	void*						pvFile;
	size						uiSize;
	size						uiPicture;
	size						uiCel;
	uint16						uiLeft;
	EButtonLook					aeLooks[3] = { BL_Normal, BL_Small, BL_Flat };
	Ptr<CButtonImages>			pMadeButtons;
	Ptr<CButtonImages>			pReadButtons;
	size						i;
	size						j;

	DataIOInit();
	ObjectsInit();

	szFile.Init(TestKernalOutput("JewelDark.theme"));
	szShort.Init(TestKernalOutput("JewelDarkShort.theme"));
	pMade = TestWinHCP65MakeTheme(pFactory, pWindow);
	AssertTrue(pMade.IsNotNull());
	cColours.Init();
	WinHCP65JewelDarkColours(&cColours);
	AssertTrue(WinHCP65WriteTheme(pMade, &cColours, szFile.Text()));

	pRead = WinHCP65ReadJewelDarkTheme(szFile.Text(), Ptr<CFont>());
	AssertTrue(pRead.IsNotNull());
	if (pRead.IsNotNull())
	{
		for (i = 0; i < 5; i++)
		{
			if (i < 3)
			{
				pMadeButtons = pMade->GetButtonImages(aeLooks[i]);
				pReadButtons = pRead->GetButtonImages(aeLooks[i]);
			}
			else if (i == 3)
			{
				pMadeButtons = pMade->GetDefaultButtonImages(BL_Normal);
				pReadButtons = pRead->GetDefaultButtonImages(BL_Normal);
			}
			else
			{
				pMadeButtons = pMade->GetMenuBarButtonImages();
				pReadButtons = pRead->GetMenuBarButtonImages();
			}
			AssertTrue(pMadeButtons.IsNotNull());
			AssertTrue(pReadButtons.IsNotNull());
			if (pMadeButtons.IsNotNull() && pReadButtons.IsNotNull())
			{
				AssertInt(pMadeButtons->GetTileSize(), pReadButtons->GetTileSize());
				for (j = 0; j < NUM_BUTTON_STATES; j++)
				{
					AssertInt((int)pMadeButtons->GetFaceColour((EButtonState)j), (int)pReadButtons->GetFaceColour((EButtonState)j));
				}
				for (j = 0; j < NUM_BUTTON_STATES * NUM_BUTTON_BORDER_PIECES; j++)
				{
					AssertWinHCP65ThemeCel(pMadeButtons->GetCel((EButtonState)(j / NUM_BUTTON_BORDER_PIECES), (EButtonBorderPiece)(j % NUM_BUTTON_BORDER_PIECES)),
						pReadButtons->GetCel((EButtonState)(j / NUM_BUTTON_BORDER_PIECES), (EButtonBorderPiece)(j % NUM_BUTTON_BORDER_PIECES)), &cColours);
				}
			}
		}
		//The small set is its own, and the default one only the normal look's.
		AssertTrue(pRead->GetButtonImages(BL_Small) != pRead->GetButtonImages(BL_Normal));
		AssertTrue(pRead->GetDefaultButtonImages(BL_Flat).IsNull());

		for (j = 0; j < 2 * NUM_CHECK_BOX_STATES; j++)
		{
			AssertWinHCP65ThemeCel(pMade->GetCheckBoxImages()->GetCel(j >= NUM_CHECK_BOX_STATES, (ECheckBoxState)(j % NUM_CHECK_BOX_STATES)),
				pRead->GetCheckBoxImages()->GetCel(j >= NUM_CHECK_BOX_STATES, (ECheckBoxState)(j % NUM_CHECK_BOX_STATES)), &cColours);
		}

		AssertInt(pMade->GetScrollBarImages()->GetThickness(), pRead->GetScrollBarImages()->GetThickness());
		AssertInt(pMade->GetScrollBarImages()->GetCapLength(), pRead->GetScrollBarImages()->GetCapLength());
		AssertInt((int)pMade->GetScrollBarImages()->GetColour(), (int)pRead->GetScrollBarImages()->GetColour());
		AssertInt((int)pMade->GetScrollBarImages()->GetHoverColour(), (int)pRead->GetScrollBarImages()->GetHoverColour());
		for (j = 0; j < 2 * NUM_SCROLL_BAR_ORIENTATIONS * NUM_SCROLL_BAR_PIECES; j++)
		{
			AssertWinHCP65ThemeCel(
				pMade->GetScrollBarImages()->GetCel((EScrollBarOrientation)((j / NUM_SCROLL_BAR_PIECES) % NUM_SCROLL_BAR_ORIENTATIONS), (EScrollBarPiece)(j % NUM_SCROLL_BAR_PIECES), j >= NUM_SCROLL_BAR_ORIENTATIONS * NUM_SCROLL_BAR_PIECES),
				pRead->GetScrollBarImages()->GetCel((EScrollBarOrientation)((j / NUM_SCROLL_BAR_PIECES) % NUM_SCROLL_BAR_ORIENTATIONS), (EScrollBarPiece)(j % NUM_SCROLL_BAR_PIECES), j >= NUM_SCROLL_BAR_ORIENTATIONS * NUM_SCROLL_BAR_PIECES), &cColours);
		}

		for (j = 0; j < TI_NumImages; j++)
		{
			AssertWinHCP65ThemeCel(pMade->GetImage((EThemeImage)j), pRead->GetImage((EThemeImage)j), &cColours);
		}
		AssertTrue(pRead->GetImage(TI_Tick).IsNotNull());

		AssertInt((int)pMade->GetColour(TC_Panel), (int)pRead->GetColour(TC_Panel));
		AssertInt((int)pMade->GetColour(TC_Accent), (int)pRead->GetColour(TC_Accent));
		//Its sizes are the HCP65's (DRGViewPlan question (v)), not the PC's it was made with: a file chooser opens the
		//screen's size.
		AssertInt(860, pMade->GetMetric(TM_FileChooserWidth));
		AssertInt(320, pRead->GetMetric(TM_FileChooserWidth));
		AssertInt(240, pRead->GetMetric(TM_FileChooserHeight));
		AssertInt(7, pRead->GetMetric(TM_ComboMenuIconWidth));
		AssertInt(16, pRead->GetMetric(TM_StatusBarHeight));
		AssertTrue(pRead->GetMenuStyle().IsNotNull());
		AssertTrue(pRead->GetComboMenuStyle().IsNotNull());
	}
	pMadeButtons = NULL;
	pReadButtons = NULL;
	pRead = NULL;

	//The file but its last hundred bytes, then a file that starts with something else.
	cFile.Init(DiskFile(szFile.Text()));
	AssertTrue(cFile.Open(EFM_Read));
	uiSize = (size)cFile.Size();
	pvFile = malloc(uiSize);
	AssertTrue(cFile.ReadData(pvFile, uiSize));
	cFile.Close();
	cFile.Kill();
	cFileUtil.Delete(szShort.Text());  //Writing over a longer one would leave its end.
	cFile.Init(DiskFile(szShort.Text()));
	AssertTrue(cFile.Open(EFM_Write_Create));
	AssertTrue(cFile.WriteData(pvFile, uiSize - 100));
	cFile.Close();
	cFile.Kill();
	AssertTrue(WinHCP65ReadJewelDarkTheme(szShort.Text(), Ptr<CFont>()).IsNull());

	//The file and a hundred bytes more (HCP65CleanupPlan1 W2: what follows the picture was allocated by the file's
	//size), then a cel outside the picture: the first button set's first cel's left at the picture's right.
	TestWinHCP65WriteBytes(szShort.Text(), pvFile, uiSize);
	AssertTrue(TestWinHCP65AddZeros(szShort.Text(), 100));
	AssertTrue(WinHCP65ReadJewelDarkTheme(szShort.Text(), Ptr<CFont>()).IsNull());
	uiPicture = (size)TestWinHCP65Uint16(pvFile, 4) * TestWinHCP65Uint16(pvFile, 6) * 2;
	uiCel = 8 + uiPicture + 1 + 4 + 4 * NUM_BUTTON_STATES;
	uiLeft = TestWinHCP65Uint16(pvFile, uiCel);
	TestWinHCP65SetUint16(pvFile, uiCel, WIN_HCP65_THEME_WIDTH);
	TestWinHCP65WriteBytes(szShort.Text(), pvFile, uiSize);
	AssertTrue(WinHCP65ReadJewelDarkTheme(szShort.Text(), Ptr<CFont>()).IsNull());
	TestWinHCP65SetUint16(pvFile, uiCel, uiLeft);
	TestWinHCP65WriteBytes(szShort.Text(), pvFile, uiSize);
	AssertTrue(WinHCP65ReadJewelDarkTheme(szShort.Text(), Ptr<CFont>()).IsNotNull());

	((char*)pvFile)[0] = 'X';
	TestWinHCP65WriteBytes(szShort.Text(), pvFile, uiSize);
	AssertTrue(WinHCP65ReadJewelDarkTheme(szShort.Text(), Ptr<CFont>()).IsNull());
	AssertTrue(WinHCP65ReadJewelDarkTheme(TestKernalOutput("NoSuch.theme"), Ptr<CFont>()).IsNull());
	free(pvFile);

	cColours.Kill();
	szShort.Kill();
	szFile.Kill();
	pMade = NULL;
	ORoot()->Remove(pWindow);
	pWindow = NULL;
	ORoot()->Remove(pFactory);
	pFactory = NULL;

	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
}


//////////////////////////////////////////////////////////////////////////
//
// A font read by SupportLib's reader: szFontFile, its .font file, as it is
// named from the folder szRoot, which is where its files name each other
// from, so it is read with that folder the current one.
//
//////////////////////////////////////////////////////////////////////////
static Ptr<CFont> TestWinHCP65ReadFont(const char* szRoot, const char* szFontFile)
{
	CFileUtil	cFileUtil;
	CChars		szBack;
	Ptr<CFont>	pFont;

	szBack.Init();
	cFileUtil.CurrentDirectory(&szBack);
	if (TestWinHCP65ChangeFolder(szRoot) == 0)
	{
		pFont = FontReader(LT_Persistent, (char*)szFontFile);
		TestWinHCP65ChangeFolder(szBack.Text());
	}
	szBack.Kill();
	return pFont;
}


//////////////////////////////////////////////////////////////////////////
//
// Reads TestWindowLib's font with SupportLib's reader and writes it as
// the file the HCP65 reads (WinHCP65Font.h), for a card.  It brings the
// objects up and takes them down again.
//
//////////////////////////////////////////////////////////////////////////
bool TestWinHCP65WriteFontFile(const char* szFileName)
{
	Ptr<CFont>	pFont;
	bool		bResult;

	DataIOInit();
	ObjectsInit();

	pFont = TestWinHCP65ReadFont(TEST_WIN_HCP65_FONT_ROOT, TEST_WIN_HCP65_FONT);
	bResult = pFont.IsNotNull() && WinHCP65WriteFont(pFont, szFileName);
	pFont = NULL;

	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The HCP65's own font (DRGViewPlan G2d-1): Inter's printable ASCII,
// TEST_WIN_HCP65_SMALL_SIZE pixels, made from InterVariable.ttf by
// SupportLib's ReadTrueTypeFont and written as the file the HCP65 reads,
// for a card.  It brings the objects up and takes them down again.
//
//////////////////////////////////////////////////////////////////////////
bool TestWinHCP65WriteSmallFontFile(const char* szFileName)
{
	Ptr<CFont>	pFont;
	bool		bResult;

	DataIOInit();
	ObjectsInit();

	pFont = ReadTrueTypeFont(LT_Persistent, TEST_WIN_HCP65_SMALL_TTF, "Inter 12", TEST_WIN_HCP65_SMALL_SIZE, CCO_RGB);
	bResult = pFont.IsNotNull() && WinHCP65WriteFont(pFont, szFileName);
	pFont = NULL;

	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The HCP65's own font, written and read back: its lines are shorter
// than Inter 14's, and its glyphs are there.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65SmallFont(void)
{
	Ptr<CFont>	pSmall;
	Ptr<CFont>	pLarge;
	CChars		szSmall;
	CChars		szLarge;

	szSmall.Init(TestKernalOutput("Inter12.font65"));
	szLarge.Init(TestKernalOutput("Inter14Compare.font65"));
	AssertTrue(TestWinHCP65WriteSmallFontFile(szSmall.Text()));
	AssertTrue(TestWinHCP65WriteFontFile(szLarge.Text()));

	DataIOInit();
	ObjectsInit();
	pSmall = WinHCP65ReadFont(szSmall.Text(), FONT_COLOURS_WHITE);
	pLarge = WinHCP65ReadFont(szLarge.Text(), FONT_COLOURS_WHITE);
	AssertTrue(pSmall.IsNotNull());
	AssertTrue(pLarge.IsNotNull());
	if (pSmall.IsNotNull() && pLarge.IsNotNull())
	{
		AssertTrue(pSmall->GetLineHeight() < pLarge->GetLineHeight());
		AssertTrue(pSmall->GetLineHeight() >= 12);
		AssertTrue(pSmall->GetLineHeight() <= 17);
		AssertTrue(pSmall->GetGlyph((uint16)'A', 1).IsNotNull());
		AssertTrue(pSmall->GetGlyph((uint16)'~', 1).IsNotNull());
	}
	pSmall = NULL;
	pLarge = NULL;
	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
	szLarge.Kill();
	szSmall.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A font written for the HCP65 and read back is the font: its name and
// sizes, every glyph by its key (its rectangle, offsets, alignment and
// step) and its picture (the same opacity, white).  A file that isn't a
// font's, or is cut short, isn't read.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65Font(void)
{
	Ptr<CFont>					pMade;
	Ptr<CFont>					pRead;
	CChars						szFile;
	CChars						szShort;
	CFileBasic					cFile;
	CFileUtil					cFileUtil;
	void*						pvFile;
	size						uiSize;
	SIndexTreeMemoryIterator	sIterator;
	uint8						auiKey[WIN_HCP65_FONT_KEY_MOST + 1];
	size						uiKeyLength;
	SGlyphDescription*			psMade;
	SGlyphDescription*			psRead;
	bool						bGlyph;
	size						uiGlyphs;
	size						uiWrong;
	size						i;
	size						uiPixels;
	uint8*						puiMade;
	uint8*						puiRead;
	size						uiMadeStride;
	size						uiMadeOpacity;
	size						uiCovered;
	Ptr<CGlyph>					pGlyph;
	size						uiHeader;
	size						uiGlyph;
	uint16						uiRight;

	DataIOInit();
	ObjectsInit();

	szFile.Init(TestKernalOutput("Inter14.font65"));
	szShort.Init(TestKernalOutput("Inter14Short.font65"));
	pMade = TestWinHCP65ReadFont(TEST_WIN_HCP65_FONT_ROOT, TEST_WIN_HCP65_FONT);
	AssertTrue(pMade.IsNotNull());
	AssertTrue(WinHCP65WriteFont(pMade, szFile.Text()));
	pRead = WinHCP65ReadFont(szFile.Text(), FONT_COLOURS_WHITE);
	AssertTrue(pRead.IsNotNull());
	if (pMade.IsNotNull() && pRead.IsNotNull())
	{
		AssertString(pMade->GetFontName(), pRead->GetFontName());
		AssertInt(pMade->GetSpaceWidth(), pRead->GetSpaceWidth());
		AssertInt(pMade->GetAscent(), pRead->GetAscent());
		AssertInt(pMade->GetDescent(), pRead->GetDescent());
		AssertInt(pMade->GetLineHeight(), pRead->GetLineHeight());
		AssertSize(pMade->NumGlyphs(), pRead->NumGlyphs());
		AssertSize(pMade->CalculateWidth("Hello HCP65"), pRead->CalculateWidth("Hello HCP65"));

		uiGlyphs = 0;
		uiWrong = 0;
		bGlyph = pMade->StartIteration(&sIterator, auiKey, &uiKeyLength, WIN_HCP65_FONT_KEY_MOST + 1);
		while (bGlyph)
		{
			psMade = pMade->GetGlyphDescription(auiKey, uiKeyLength);
			psRead = pRead->GetGlyphDescription(auiKey, uiKeyLength);
			if ((psMade == NULL) || (psRead == NULL) || (psMade->iStep != psRead->iStep) ||
				(memcmp(&psMade->cSubImage.mcImageRect, &psRead->cSubImage.mcImageRect, sizeof(CInt32Rect)) != 0) ||
				(psMade->cSubImage.msOffsetTopLeft.x != psRead->cSubImage.msOffsetTopLeft.x) || (psMade->cSubImage.msOffsetTopLeft.y != psRead->cSubImage.msOffsetTopLeft.y) ||
				(psMade->cSubImage.msOffsetBottomRight.x != psRead->cSubImage.msOffsetBottomRight.x) || (psMade->cSubImage.msOffsetBottomRight.y != psRead->cSubImage.msOffsetBottomRight.y) ||
				(psMade->cSubImage.msAlignment.x != psRead->cSubImage.msAlignment.x) || (psMade->cSubImage.msAlignment.y != psRead->cSubImage.msAlignment.y))
			{
				uiWrong++;
			}
			uiGlyphs++;
			bGlyph = pMade->Iterate(&sIterator, auiKey, &uiKeyLength, WIN_HCP65_FONT_KEY_MOST + 1);
		}
		AssertSize(pMade->NumGlyphs(), uiGlyphs);
		AssertSize(0, uiWrong);

		//The read picture is opacity, red, green and blue; the made one's opacity is where its channels say.
		AssertInt((int)pMade->GetImage()->GetWidth(), (int)pRead->GetImage()->GetWidth());
		AssertInt((int)pMade->GetImage()->GetHeight(), (int)pRead->GetImage()->GetHeight());
		AssertSize(4, pRead->GetImage()->GetPixelByteStride());
		uiMadeStride = pMade->GetImage()->GetPixelByteStride();
		uiPixels = (size)pMade->GetImage()->GetWidth() * pMade->GetImage()->GetHeight();
		puiMade = (uint8*)pMade->GetImage()->GetData();
		puiRead = (uint8*)pRead->GetImage()->GetData();
		uiMadeOpacity = 0;
		for (i = 0; i < pMade->GetImage()->GetChannelOffsets()->NumElements(); i++)
		{
			if (pMade->GetImage()->GetChannelOffsets()->Get(i)->iChannel == IMAGE_OPACITY)
			{
				uiMadeOpacity = pMade->GetImage()->GetChannelOffsets()->Get(i)->miByteOffset;
			}
		}
		uiWrong = 0;
		uiCovered = 0;
		for (i = 0; i < uiPixels; i++)
		{
			if ((puiRead[i * 4] != puiMade[i * uiMadeStride + uiMadeOpacity]) || (puiRead[i * 4 + 1] != 0xFF) || (puiRead[i * 4 + 2] != 0xFF) || (puiRead[i * 4 + 3] != 0xFF))
			{
				uiWrong++;
			}
			if (puiRead[i * 4] != 0)
			{
				uiCovered++;
			}
		}
		AssertSize(0, uiWrong);
		AssertTrue(uiCovered > 1000);
		AssertTrue(WinHCP65WriteFont(pRead, szShort.Text()));

		//A glyph is made from it as from any font.
		pGlyph = pRead->GetGlyph((uint16)'H', 1);
		AssertTrue(pGlyph.IsNotNull());
		pGlyph = NULL;
	}

	//Written from the read one, the file is the same.
	cFile.Init(DiskFile(szFile.Text()));
	AssertTrue(cFile.Open(EFM_Read));
	uiSize = (size)cFile.Size();
	pvFile = malloc(uiSize);
	AssertTrue(cFile.ReadData(pvFile, uiSize));
	cFile.Close();
	cFile.Kill();
	cFile.Init(DiskFile(szShort.Text()));
	AssertTrue(cFile.Open(EFM_Read));
	AssertSize(uiSize, (size)cFile.Size());
	puiRead = (uint8*)malloc(uiSize);
	AssertTrue(cFile.ReadData(puiRead, uiSize));
	AssertInt(0, memcmp(pvFile, puiRead, uiSize));
	free(puiRead);
	cFile.Close();
	cFile.Kill();

	//The file but its last hundred bytes, then a file that starts with something else.
	cFileUtil.Delete(szShort.Text());
	cFile.Init(DiskFile(szShort.Text()));
	AssertTrue(cFile.Open(EFM_Write_Create));
	AssertTrue(cFile.WriteData(pvFile, uiSize - 100));
	cFile.Close();
	cFile.Kill();
	AssertTrue(WinHCP65ReadFont(szShort.Text(), FONT_COLOURS_WHITE).IsNull());

	//The first glyph's right past the picture's (the glyph after the header, its rectangle after its key's length,
	//its key and its step), then put back.
	uiHeader = 4 + 1 + ((uint8*)pvFile)[4] + 6 * 2;
	uiGlyph = uiHeader + 1 + WIN_HCP65_FONT_KEY_MOST + 2;
	uiRight = TestWinHCP65Uint16(pvFile, uiGlyph + 4);
	TestWinHCP65SetUint16(pvFile, uiGlyph + 4, (uint16)(TestWinHCP65Uint16(pvFile, uiHeader - 6) + 1));
	TestWinHCP65WriteBytes(szShort.Text(), pvFile, uiSize);
	AssertTrue(WinHCP65ReadFont(szShort.Text(), FONT_COLOURS_WHITE).IsNull());
	TestWinHCP65SetUint16(pvFile, uiGlyph + 4, uiRight);
	TestWinHCP65WriteBytes(szShort.Text(), pvFile, uiSize);
	AssertTrue(WinHCP65ReadFont(szShort.Text(), FONT_COLOURS_WHITE).IsNotNull());

	((char*)pvFile)[0] = 'X';
	TestWinHCP65WriteBytes(szShort.Text(), pvFile, uiSize);
	AssertTrue(WinHCP65ReadFont(szShort.Text(), FONT_COLOURS_WHITE).IsNull());
	AssertTrue(WinHCP65ReadFont(TestKernalOutput("NoSuch.font65"), FONT_COLOURS_WHITE).IsNull());
	free(pvFile);

	szShort.Kill();
	szFile.Kill();
	pRead = NULL;
	pMade = NULL;

	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
}


//////////////////////////////////////////////////////////////////////////
//
// The HCP65's own font read in the theme's text colour (DRGViewerFixes
// F1): every pixel of its picture is that colour, its opacity the white
// font's, and its glyphs and sizes are the white font's.  The colour isn't
// in the file: written again, the file is the same.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65FontColour(void)
{
	Ptr<CFont>			pWhite;
	Ptr<CFont>			pText;
	CChars				szFile;
	CChars				szAgain;
	CFileBasic			cFile;
	ARGB32				sText;
	uint8				uiRed;
	uint8				uiGreen;
	uint8				uiBlue;
	uint8*				puiWhite;
	uint8*				puiText;
	void*				pvFile;
	void*				pvAgain;
	size				uiSize;
	size				uiPixels;
	size				uiWrong;
	size				i;

	szFile.Init(TestKernalOutput("Inter12Colour.font65"));
	szAgain.Init(TestKernalOutput("Inter12ColourAgain.font65"));
	AssertTrue(TestWinHCP65WriteSmallFontFile(szFile.Text()));

	DataIOInit();
	ObjectsInit();

	sText = CJewelTheme::GetDarkColour(TC_Text);
	uiRed = Get8BitRedColour(sText);
	uiGreen = Get8BitGreenColour(sText);
	uiBlue = Get8BitBlueColour(sText);
	AssertFalse((uiRed == 0xFF) && (uiGreen == 0xFF) && (uiBlue == 0xFF));

	pWhite = WinHCP65ReadFont(szFile.Text(), FONT_COLOURS_WHITE);
	pText = WinHCP65ReadFont(szFile.Text(), sText);
	AssertTrue(pWhite.IsNotNull());
	AssertTrue(pText.IsNotNull());
	if (pWhite.IsNotNull() && pText.IsNotNull())
	{
		AssertString(pWhite->GetFontName(), pText->GetFontName());
		AssertInt(pWhite->GetSpaceWidth(), pText->GetSpaceWidth());
		AssertInt(pWhite->GetAscent(), pText->GetAscent());
		AssertInt(pWhite->GetDescent(), pText->GetDescent());
		AssertSize(pWhite->NumGlyphs(), pText->NumGlyphs());
		AssertSize(pWhite->CalculateWidth("File View"), pText->CalculateWidth("File View"));
		AssertInt((int)pWhite->GetImage()->GetWidth(), (int)pText->GetImage()->GetWidth());
		AssertInt((int)pWhite->GetImage()->GetHeight(), (int)pText->GetImage()->GetHeight());
		AssertSize(4, pText->GetImage()->GetPixelByteStride());

		//Opacity, red, green and blue.
		uiPixels = (size)pWhite->GetImage()->GetWidth() * pWhite->GetImage()->GetHeight();
		puiWhite = (uint8*)pWhite->GetImage()->GetData();
		puiText = (uint8*)pText->GetImage()->GetData();
		uiWrong = 0;
		for (i = 0; i < uiPixels; i++)
		{
			if ((puiText[i * 4] != puiWhite[i * 4]) || (puiText[i * 4 + 1] != uiRed) || (puiText[i * 4 + 2] != uiGreen) || (puiText[i * 4 + 3] != uiBlue))
			{
				uiWrong++;
			}
		}
		AssertSize(0, uiWrong);
		AssertTrue(pText->GetGlyph((uint16)'F', 1).IsNotNull());

		AssertTrue(WinHCP65WriteFont(pText, szAgain.Text()));
	}
	pWhite = NULL;
	pText = NULL;

	ObjectsFlush();
	ObjectsKill();
	DataIOKill();

	cFile.Init(DiskFile(szFile.Text()));
	AssertTrue(cFile.Open(EFM_Read));
	uiSize = (size)cFile.Size();
	pvFile = malloc(uiSize);
	AssertTrue(cFile.ReadData(pvFile, uiSize));
	cFile.Close();
	cFile.Kill();
	cFile.Init(DiskFile(szAgain.Text()));
	AssertTrue(cFile.Open(EFM_Read));
	AssertSize(uiSize, (size)cFile.Size());
	pvAgain = malloc(uiSize);
	AssertTrue(cFile.ReadData(pvAgain, uiSize));
	AssertInt(0, memcmp(pvFile, pvAgain, uiSize));
	free(pvAgain);
	free(pvFile);
	cFile.Close();
	cFile.Kill();

	szAgain.Kill();
	szFile.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A canvas's pixels read back are colours (DRGViewPlan D-8): each entry's
// colour in the window palette, a byte each of red, green and blue, and on
// a transparent canvas its coverage as opacity.  A colour drawn that isn't
// the palette's reads back as the nearest that is.  A canvas copied onto
// another (CopyCanvas) replaces its pixels where they overlap: onto an
// opaque one row by row, onto a transparent one all covered.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65ReadPixels(void)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CWindow>				pWindow;
	Ptr<CCanvas>				pOpaque;
	Ptr<CCanvas>				pTransparent;
	Ptr<CCanvas>				pCopy;
	Ptr<CImage>					pImage;
	CWinHCP65Colours*			pcColours;
	CInt32Rect					cBox;
	CInt32Rect					cArea;
	SInt32Vec2					sSize;
	uint8						r;
	uint8						g;
	uint8						b;
	uint8						ur;
	uint8						ug;
	uint8						ub;
	uint8*						puiPixel;

	DataIOInit();
	ObjectsInit();

	pFactory = OTMallocHeldByRoot<CWinHCP65WindowFactory>(&gcMemoryAllocator);
	pcColours = pFactory->GetColours();
	WinHCP65JewelDarkColours(pcColours);
	AssertTrue(pcColours->Colour((uint8)(1 + TC_Panel), &r, &g, &b));
	AssertTrue(pcColours->Colour((uint8)(1 + TC_Text), &ur, &ug, &ub));
	pWindow = OTMallocHeldByRoot<CWindow>("Pixels", &pFactory, Ptr<CWindowTick>(), Ptr<CCanvasDraw>(), CFT_RGB, CCO_RGB, CRGB_24bit, ARGB_None);

	//An opaque canvas: the panel's colour, and one off the text's, which is drawn as the text's.
	sSize.Init(8, 3);
	pOpaque = OTMalloc<CCanvas>(pWindow, Ptr<CCanvasDraw>());
	AssertTrue(pOpaque->PrepareNativeCanvas(sSize));
	cBox.Init(0, 0, 7, 2);
	pOpaque->DrawBox(&cBox, true, Set32BitColour(r, g, b, (uint8)255));
	pOpaque->DrawPixel(5, 1, Set32BitColour((uint8)(ur ^ 1), ug, ub, (uint8)255));
	pImage = pOpaque->ReadPixels();
	AssertTrue(pImage.IsNotNull());
	if (pImage.IsNotNull())
	{
		AssertInt(8, pImage->GetWidth());
		AssertInt(3, pImage->GetHeight());
		AssertSize(3, pImage->GetPixelByteStride());
		puiPixel = (uint8*)pImage->GetData();
		AssertWinHCP65Colour(r, g, b, puiPixel[0], puiPixel[1], puiPixel[2]);
		puiPixel = &((uint8*)pImage->GetData())[(1 * 8 + 5) * 3];
		AssertWinHCP65Colour(ur, ug, ub, puiPixel[0], puiPixel[1], puiPixel[2]);
		puiPixel = &((uint8*)pImage->GetData())[(2 * 8 + 7) * 3];
		AssertWinHCP65Colour(r, g, b, puiPixel[0], puiPixel[1], puiPixel[2]);
	}

	//Part of it.
	cArea.Init(4, 1, 7, 3);
	pImage = pOpaque->ReadPixels(&cArea);
	AssertTrue(pImage.IsNotNull());
	if (pImage.IsNotNull())
	{
		AssertInt(3, pImage->GetWidth());
		AssertInt(2, pImage->GetHeight());
		puiPixel = &((uint8*)pImage->GetData())[1 * 3];
		AssertWinHCP65Colour(ur, ug, ub, puiPixel[0], puiPixel[1], puiPixel[2]);
		puiPixel = (uint8*)pImage->GetData();
		AssertWinHCP65Colour(r, g, b, puiPixel[0], puiPixel[1], puiPixel[2]);
	}

	//A transparent canvas: what isn't drawn is black with no opacity.
	sSize.Init(4, 2);
	pTransparent = OTMalloc<CCanvas>(pWindow, Ptr<CCanvasDraw>());
	AssertTrue(pTransparent->SetTransparent(true));
	AssertTrue(pTransparent->PrepareNativeCanvas(sSize));
	pTransparent->DrawPixel(2, 1, Set32BitColour(ur, ug, ub, (uint8)255));
	pImage = pTransparent->ReadPixels();
	AssertTrue(pImage.IsNotNull());
	if (pImage.IsNotNull())
	{
		AssertSize(4, pImage->GetPixelByteStride());
		puiPixel = &((uint8*)pImage->GetData())[(1 * 4 + 2) * 4];
		AssertWinHCP65Colour(ur, ug, ub, puiPixel[0], puiPixel[1], puiPixel[2]);
		AssertInt(255, puiPixel[3]);
		puiPixel = (uint8*)pImage->GetData();
		AssertWinHCP65Colour(0, 0, 0, puiPixel[0], puiPixel[1], puiPixel[2]);
		AssertInt(0, puiPixel[3]);
	}

	//The opaque canvas copied onto another opaque one, smaller: the text's pixel is in it.
	sSize.Init(6, 2);
	pCopy = OTMalloc<CCanvas>(pWindow, Ptr<CCanvasDraw>());
	AssertTrue(pCopy->PrepareNativeCanvas(sSize));
	pCopy->CopyCanvas(pOpaque);
	pImage = pCopy->ReadPixels();
	AssertTrue(pImage.IsNotNull());
	if (pImage.IsNotNull())
	{
		puiPixel = &((uint8*)pImage->GetData())[(1 * 6 + 5) * 3];
		AssertWinHCP65Colour(ur, ug, ub, puiPixel[0], puiPixel[1], puiPixel[2]);
		puiPixel = &((uint8*)pImage->GetData())[(1 * 6 + 4) * 3];
		AssertWinHCP65Colour(r, g, b, puiPixel[0], puiPixel[1], puiPixel[2]);
	}

	//And onto the transparent one: the text's pixel there is the panel's, all covered, as is every other.
	pTransparent->CopyCanvas(pOpaque);
	pImage = pTransparent->ReadPixels();
	AssertTrue(pImage.IsNotNull());
	if (pImage.IsNotNull())
	{
		puiPixel = &((uint8*)pImage->GetData())[(1 * 4 + 2) * 4];
		AssertWinHCP65Colour(r, g, b, puiPixel[0], puiPixel[1], puiPixel[2]);
		AssertInt(255, puiPixel[3]);
		puiPixel = (uint8*)pImage->GetData();
		AssertWinHCP65Colour(r, g, b, puiPixel[0], puiPixel[1], puiPixel[2]);
		AssertInt(255, puiPixel[3]);
	}

	pImage = NULL;
	pCopy = NULL;
	pOpaque = NULL;
	pTransparent = NULL;
	ORoot()->Remove(pWindow);
	pWindow = NULL;
	ORoot()->Remove(pFactory);
	pFactory = NULL;
	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
}


//////////////////////////////////////////////////////////////////////////
//
// The colour of pixel (x, y) of an image ReadPixels gave and, if
// iOpacity isn't -1, its opacity.
//
//////////////////////////////////////////////////////////////////////////
static void AssertWinHCP65Read(Ptr<CImage> pImage, int x, int y, uint8 r, uint8 g, uint8 b, int iOpacity)
{
	uint8*	puiPixel;
	size	uiStride;

	AssertTrue(pImage.IsNotNull());
	if (pImage.IsNull())
	{
		return;
	}
	uiStride = pImage->GetPixelByteStride();
	puiPixel = &((uint8*)pImage->GetData())[((size)y * (size)pImage->GetWidth() + (size)x) * uiStride];
	AssertWinHCP65Colour(r, g, b, puiPixel[0], puiPixel[1], puiPixel[2]);
	if (iOpacity >= 0)
	{
		AssertSize(4, uiStride);
		AssertInt(iOpacity, puiPixel[3]);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A canvas's drawing on the PC (HCP65CleanupPlan1 W21), read back through
// ReadPixels: a box's outline, its right and bottom edges in it; a hole
// (DrawHole, where a view shows through) in a transparent canvas, no
// colour and no opacity; a transparent canvas drawn onto an opaque one,
// only what it covers, and cut by a clip; and an image drawn in the
// palette's entries, each pixel its colour's nearest.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65Drawing(void)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CWindow>				pWindow;
	Ptr<CCanvas>				pOpaque;
	Ptr<CCanvas>				pTransparent;
	Ptr<CImage>					pImage;
	CWinHCP65Colours*			pcColours;
	CWinHCP65Canvas*			pcNative;
	CInt32Rect					cBox;
	SInt32Vec2					sSize;
	uint8*						puiPixel;
	uint8						r;
	uint8						g;
	uint8						b;
	uint8						ur;
	uint8						ug;
	uint8						ub;
	uint8						ar;
	uint8						ag;
	uint8						ab;

	DataIOInit();
	ObjectsInit();

	pFactory = OTMallocHeldByRoot<CWinHCP65WindowFactory>(&gcMemoryAllocator);
	pcColours = pFactory->GetColours();
	WinHCP65JewelDarkColours(pcColours);
	AssertTrue(pcColours->Colour(VIDEO_WINDOW_COLOUR(TC_Panel), &r, &g, &b));
	AssertTrue(pcColours->Colour(VIDEO_WINDOW_COLOUR(TC_Text), &ur, &ug, &ub));
	AssertTrue(pcColours->Colour(VIDEO_WINDOW_COLOUR(TC_Accent), &ar, &ag, &ab));
	pWindow = OTMallocHeldByRoot<CWindow>("Drawing", &pFactory, Ptr<CWindowTick>(), Ptr<CCanvasDraw>(), CFT_RGB, CCO_RGB, CRGB_24bit, ARGB_None);

	//The panel, and the accent's outline from (1, 1) to (5, 3).
	sSize.Init(8, 6);
	pOpaque = OTMalloc<CCanvas>(pWindow, Ptr<CCanvasDraw>());
	AssertTrue(pOpaque->PrepareNativeCanvas(sSize));
	cBox.Init(0, 0, 7, 5);
	pOpaque->DrawBox(&cBox, true, Set32BitColour(r, g, b, (uint8)255));
	cBox.Init(1, 1, 5, 3);
	pOpaque->DrawBox(&cBox, false, Set32BitColour(ar, ag, ab, (uint8)255));
	pImage = pOpaque->ReadPixels();
	AssertWinHCP65Read(pImage, 1, 1, ar, ag, ab, -1);
	AssertWinHCP65Read(pImage, 5, 3, ar, ag, ab, -1);
	AssertWinHCP65Read(pImage, 3, 1, ar, ag, ab, -1);
	AssertWinHCP65Read(pImage, 1, 2, ar, ag, ab, -1);
	AssertWinHCP65Read(pImage, 3, 2, r, g, b, -1);
	AssertWinHCP65Read(pImage, 6, 3, r, g, b, -1);
	AssertWinHCP65Read(pImage, 0, 0, r, g, b, -1);

	//A transparent canvas: the text's colour over all of it, then a hole of two pixels.
	sSize.Init(3, 3);
	pTransparent = OTMalloc<CCanvas>(pWindow, Ptr<CCanvasDraw>());
	AssertTrue(pTransparent->SetTransparent(true));
	AssertTrue(pTransparent->PrepareNativeCanvas(sSize));
	cBox.Init(0, 0, 2, 2);
	pTransparent->DrawBox(&cBox, true, Set32BitColour(ur, ug, ub, (uint8)255));
	pcNative = (CWinHCP65Canvas*)pTransparent->GetNativeCanvas();
	cBox.Init(0, 0, 1, 0);
	pcNative->DrawHole(&cBox);
	pImage = pTransparent->ReadPixels();
	AssertWinHCP65Read(pImage, 0, 0, 0, 0, 0, 0);
	AssertWinHCP65Read(pImage, 1, 0, 0, 0, 0, 0);
	AssertWinHCP65Read(pImage, 2, 0, ur, ug, ub, 255);
	AssertWinHCP65Read(pImage, 1, 1, ur, ug, ub, 255);

	//Drawn onto the opaque one at (4, 2): its hole leaves the panel and the outline under it.
	pOpaque->DrawCanvas(4, 2, pTransparent);
	pImage = pOpaque->ReadPixels();
	AssertWinHCP65Read(pImage, 4, 2, r, g, b, -1);
	AssertWinHCP65Read(pImage, 5, 2, ar, ag, ab, -1);
	AssertWinHCP65Read(pImage, 6, 2, ur, ug, ub, -1);
	AssertWinHCP65Read(pImage, 5, 3, ur, ug, ub, -1);
	AssertWinHCP65Read(pImage, 6, 4, ur, ug, ub, -1);
	AssertWinHCP65Read(pImage, 7, 4, r, g, b, -1);

	//Again at (0, 3), cut to the canvas's first column: only (0, 4) and (0, 5).
	cBox.Init(0, 0, 1, 6);
	pOpaque->DrawCanvas(0, 3, pTransparent, &cBox);
	pImage = pOpaque->ReadPixels();
	AssertWinHCP65Read(pImage, 0, 3, r, g, b, -1);
	AssertWinHCP65Read(pImage, 0, 4, ur, ug, ub, -1);
	AssertWinHCP65Read(pImage, 0, 5, ur, ug, ub, -1);
	AssertWinHCP65Read(pImage, 1, 4, r, g, b, -1);

	//An image of two pixels, the accent's colour and one off the panel's, at (2, 4).
	pImage = OPMalloc<CImage>(2, 1, PT_uint8, IMAGE_DIFFUSE_RED, IMAGE_DIFFUSE_GREEN, IMAGE_DIFFUSE_BLUE, CHANNEL_STOP);
	puiPixel = (uint8*)pImage->GetData();
	puiPixel[0] = ar;
	puiPixel[1] = ag;
	puiPixel[2] = ab;
	puiPixel[3] = (uint8)(r ^ 1);
	puiPixel[4] = g;
	puiPixel[5] = b;
	pOpaque->DrawImage(2, 4, pImage);
	pImage = pOpaque->ReadPixels();
	AssertWinHCP65Read(pImage, 2, 4, ar, ag, ab, -1);
	AssertWinHCP65Read(pImage, 3, 4, r, g, b, -1);

	pImage = NULL;
	pOpaque = NULL;
	pTransparent = NULL;
	ORoot()->Remove(pWindow);
	pWindow = NULL;
	ORoot()->Remove(pFactory);
	pFactory = NULL;
	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
}


//////////////////////////////////////////////////////////////////////////
//
// Where the pointer and a view are (HCP65CleanupPlan1 W22): the pointer is
// kept on the screen; the top window is told where it is in its own
// space; and a view laid out in a window at (40, 30) of the screen leaves
// a hole of exactly its size in the window's canvas, for its frame.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65Geometry(void)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CWindow>				pWindow;
	Ptr<CFlowContainer>			pFlow;
	Ptr<CWinHCP65View>			pView;
	Ptr<CImage>					pImage;
	CInt32Rect					cScreen;
	CInt32Rect					cArea;
	SInt32Vec2					sPointer;
	uint8*						puiPixel;
	int32						x;
	int32						y;
	size						uiHole;
	size						uiInside;

	DataIOInit();
	ObjectsInit();

	pFactory = OTMallocHeldByRoot<CWinHCP65WindowFactory>(&gcMemoryAllocator);
	WinHCP65JewelDarkColours(pFactory->GetColours());

	//No screen started: the pointer is kept on one WIN_HCP65_SCREEN_WIDTH by WIN_HCP65_SCREEN_HEIGHT.
	pFactory->SetPointer(-5, 500);
	pFactory->GetPointer(&sPointer);
	AssertInt(0, sPointer.x);
	AssertInt(WIN_HCP65_SCREEN_HEIGHT - 1, sPointer.y);
	pFactory->SetPointer(400, -3);
	pFactory->GetPointer(&sPointer);
	AssertInt(WIN_HCP65_SCREEN_WIDTH - 1, sPointer.x);
	AssertInt(0, sPointer.y);

	pWindow = OTMallocHeldByRoot<CWindow>("Geometry", &pFactory, Ptr<CWindowTick>(), OTMalloc<CClearCanvasDraw>(CJewelTheme::GetDarkColour(TC_Panel)), CFT_RGB, CCO_RGB, CRGB_24bit, ARGB_None);
	cScreen.Init(40, 30, 140, 110);
	pWindow->SetScreenRectangle(&cScreen);
	AssertTrue(pFactory->AddWindow((CWinHCP65Window*)pWindow->GetNativeWindow()));

	//The pointer at (50, 45) of the screen is at (10, 15) of the window.
	pFactory->SetPointer(50, 45);
	sPointer = pWindow->GetFocus()->GetPointer();
	AssertInt(10, sPointer.x);
	AssertInt(15, sPointer.y);

	pFlow = OTMalloc<CFlowContainer>(pWindow);
	pWindow->SetContainer(pFlow);
	pView = OTMalloc<CWinHCP65View>(pWindow, &pFactory, 24, 16);
	pFlow->AddComponent(pView);
	pWindow->Layout();
	pWindow->Paint();

	AssertTrue(pView->GetWindowArea(&cArea));
	AssertInt(24, cArea.GetWidth());
	AssertInt(16, cArea.GetHeight());
	AssertTrue((cArea.GetLeft() >= 0) && (cArea.GetRight() <= 100) && (cArea.GetTop() >= 0) && (cArea.GetBottom() <= 80));

	//The hole is entry 0, black; nothing else in the window is.
	pImage = pWindow->GetCanvas()->ReadPixels();
	AssertTrue(pImage.IsNotNull());
	if (pImage.IsNotNull())
	{
		AssertInt(100, pImage->GetWidth());
		AssertInt(80, pImage->GetHeight());
		uiHole = 0;
		uiInside = 0;
		for (y = 0; y < 80; y++)
		{
			for (x = 0; x < 100; x++)
			{
				puiPixel = &((uint8*)pImage->GetData())[((size)y * 100 + (size)x) * pImage->GetPixelByteStride()];
				if ((puiPixel[0] == 0) && (puiPixel[1] == 0) && (puiPixel[2] == 0))
				{
					uiHole++;
					if ((x >= cArea.GetLeft()) && (x < cArea.GetRight()) && (y >= cArea.GetTop()) && (y < cArea.GetBottom()))
					{
						uiInside++;
					}
				}
			}
		}
		AssertSize(24 * 16, uiHole);
		AssertSize(24 * 16, uiInside);
	}

	pImage = NULL;
	pFactory->RemoveWindow((CWinHCP65Window*)pWindow->GetNativeWindow());
	pView = NULL;
	pFlow = NULL;
	ORoot()->Remove(pWindow);
	pWindow = NULL;
	ORoot()->Remove(pFactory);
	pFactory = NULL;
	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
}


//////////////////////////////////////////////////////////////////////////
//
// The rows of the window's canvas drawn over a view (DRGViewPlan J2) are
// iTop to before iBottom from the view's top, and no others (iTop -1:
// none).
//
//////////////////////////////////////////////////////////////////////////
static void AssertWinHCP65DrawnRows(CWinHCP65View* pcView, CWinHCP65Canvas* pcCanvas, int32 iTop, int32 iBottom)
{
	CInt32Rect	cArea;
	int32		iFirst;
	int32		iLast;

	AssertTrue(pcView->GetWindowArea(&cArea));
	if (iTop < 0)
	{
		AssertFalse(pcView->GetDrawnRows(pcCanvas, cArea.GetTop(), cArea.GetBottom(), &iFirst, &iLast));
		return;
	}
	AssertTrue(pcView->GetDrawnRows(pcCanvas, cArea.GetTop(), cArea.GetBottom(), &iFirst, &iLast));
	AssertInt(iTop, iFirst - cArea.GetTop());
	AssertInt(iBottom, iLast - cArea.GetTop());
	AssertFalse(pcView->GetDrawnRows(pcCanvas, iLast, cArea.GetBottom(), &iFirst, &iLast));
}


//////////////////////////////////////////////////////////////////////////
//
// What a window draws over a view is found where the window says it has
// painted, in bands of WIN_HCP65_VIEW_BAND_ROWS rows, and gone again when
// it is cleared; what is beside the view doesn't count.  A view 24 by 18
// has a last band of 2 rows.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65DrawnOverView(void)
{
	Ptr<CWinHCP65WindowFactory>	pFactory;
	Ptr<CWindow>				pWindow;
	Ptr<CFlowContainer>			pFlow;
	Ptr<CWinHCP65View>			pView;
	CWinHCP65Canvas*			pcCanvas;
	CWinHCP65Window*			pcWindow;
	CInt32Rect					cScreen;
	CInt32Rect					cArea;
	CInt32Rect					cBox;
	CDamageArea					cDamage;
	ARGB32						sText;
	int32						iFirst;
	int32						iLast;

	DataIOInit();
	ObjectsInit();

	pFactory = OTMallocHeldByRoot<CWinHCP65WindowFactory>(&gcMemoryAllocator);
	WinHCP65JewelDarkColours(pFactory->GetColours());
	pWindow = OTMallocHeldByRoot<CWindow>("Over a view", &pFactory, Ptr<CWindowTick>(), OTMalloc<CClearCanvasDraw>(CJewelTheme::GetDarkColour(TC_Panel)), CFT_RGB, CCO_RGB, CRGB_24bit, ARGB_None);
	cScreen.Init(40, 30, 140, 110);
	pWindow->SetScreenRectangle(&cScreen);
	pcWindow = (CWinHCP65Window*)pWindow->GetNativeWindow();
	AssertTrue(pFactory->AddWindow(pcWindow));
	pFlow = OTMalloc<CFlowContainer>(pWindow);
	pWindow->SetContainer(pFlow);
	pView = OTMalloc<CWinHCP65View>(pWindow, &pFactory, 24, 18);
	pFlow->AddComponent(pView);
	pWindow->Layout();
	pWindow->Paint();
	pcCanvas = (CWinHCP65Canvas*)pWindow->GetCanvas()->GetNativeCanvas();
	AssertTrue(pView->GetWindowArea(&cArea));
	sText = CJewelTheme::GetDarkColour(TC_Text);
	cDamage.Init();

	//Nothing is over it, though the panel is all around.
	AssertWinHCP65DrawnRows(&pView, pcCanvas, -1, 0);

	//A pixel in row 6 is the second band's, once the window has said so.
	pcCanvas->DrawPixel(cArea.GetLeft() + 23, cArea.GetTop() + 6, sText);
	AssertWinHCP65DrawnRows(&pView, pcCanvas, -1, 0);
	cBox.Init(cArea.GetLeft() + 23, cArea.GetTop() + 6, cArea.GetLeft() + 24, cArea.GetTop() + 7);
	cDamage.Add(&cBox);
	pFactory->Present(pcWindow, &cDamage);
	AssertWinHCP65DrawnRows(&pView, pcCanvas, 4, 8);

	//Asked from the middle of the band, or to the middle of it, only those rows.
	AssertTrue(pView->GetDrawnRows(pcCanvas, cArea.GetTop() + 5, cArea.GetTop() + 7, &iFirst, &iLast));
	AssertInt(5, iFirst - cArea.GetTop());
	AssertInt(7, iLast - cArea.GetTop());

	//Rows 7 and 8, across a band's edge, make it two bands; row 17 is in the last, short one.
	cBox.Init(cArea.GetLeft(), cArea.GetTop() + 7, cArea.GetLeft(), cArea.GetTop() + 8);
	pcCanvas->DrawBox(&cBox, true, sText);
	cBox.Init(cArea.GetLeft(), cArea.GetTop() + 7, cArea.GetLeft() + 1, cArea.GetTop() + 9);
	cDamage.Clear();
	cDamage.Add(&cBox);
	pFactory->Present(pcWindow, &cDamage);
	AssertWinHCP65DrawnRows(&pView, pcCanvas, 4, 12);
	pcCanvas->DrawPixel(cArea.GetLeft() + 5, cArea.GetTop() + 17, sText);
	cDamage.AddAll();
	pFactory->Present(pcWindow, &cDamage);
	AssertTrue(pView->GetDrawnRows(pcCanvas, cArea.GetTop() + 12, cArea.GetBottom(), &iFirst, &iLast));
	AssertInt(16, iFirst - cArea.GetTop());
	AssertInt(18, iLast - cArea.GetTop());

	//Cleared, as a menu closing paints the view's hole again.
	cBox.Init(cArea.GetLeft(), cArea.GetTop(), cArea.GetRight() - 1, cArea.GetBottom() - 1);
	pcCanvas->DrawHole(&cBox);
	pFactory->Present(pcWindow, &cDamage);
	AssertWinHCP65DrawnRows(&pView, pcCanvas, -1, 0);

	cDamage.Kill();
	pFactory->RemoveWindow(pcWindow);
	pView = NULL;
	pFlow = NULL;
	ORoot()->Remove(pWindow);
	pWindow = NULL;
	ORoot()->Remove(pFactory);
	pFactory = NULL;
	ObjectsFlush();
	ObjectsKill();
	DataIOKill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65(void)
{
	CFileUtil	cFileUtil;

	BeginTests();

	//The theme's and the font's files are written in the run's folder.
	cFileUtil.TouchDir("Output");
	cFileUtil.TouchDir(TEST_HCP65_OUTPUT);

	TestWinHCP65Colours();
	TestWinHCP65Keys();
	TestWinHCP65Devices();
	TestWinHCP65ClickPlaces();
	TestWinHCP65Theme();
	TestWinHCP65SmallFont();
	TestWinHCP65Font();
	TestWinHCP65FontColour();
	TestWinHCP65FontManyGlyphs();
	TestWinHCP65ManyWindows();
	TestWinHCP65ReadPixels();
	TestWinHCP65Drawing();
	TestWinHCP65Geometry();
	TestWinHCP65DrawnOverView();

	TestStatistics();
}

