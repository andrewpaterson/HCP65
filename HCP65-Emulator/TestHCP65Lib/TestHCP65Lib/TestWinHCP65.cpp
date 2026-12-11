#include <string.h>
#include "BaseLib/FileUtil.h"
#include "StandardLib/Objects.h"
#include "InputLib/Input.h"
#include "InputLib/InputCategory.h"
#include "InputLib/InputChordDesc.h"
#include "InputLib/InputChordCriteriaDesc.h"
#include "InputLib/InputDeviceVariableValueConditionDesc.h"
#include "WinHCP65Lib/WinHCP65Colours.h"
#include "WinHCP65Lib/WinHCP65Devices.h"
#include "WinHCP65Lib/WinHCP65Keys.h"
#include "TestLib/Assert.h"


//WinInputLib's descriptions, from the test's folder.
#define TEST_WIN_HCP65_XML	".." _FS_ ".." _FS_ ".." _FS_ ".." _FS_ "CommonLibraries" _FS_ "Libraries" _FS_ "WinInputLib" _FS_ "xml"

//A direct colour pixel (HCP65User.h's KERNAL_SCREEN_RGB).
#define TEST_WIN_HCP65_DIRECT(red, green, blue)	(((((blue) * 28) >> 8) + 4) << 10 | (((green) >> 3) << 5) | ((red) >> 3))


//////////////////////////////////////////////////////////////////////////
//
// A theme's colours are the window palette's entries, 1 on, in the order
// they are added; the second of two the same is the first's entry.  Any
// other colour is a direct colour pixel: red's top five bits, then
// green's, then one of 28 blues, 4 on, so that its palette number is 16
// or more.  Index is a colour as windows are drawn, an entry always, and
// Edge the entry of a partly covered pixel.
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65Colours(void)
{
	CWinHCP65Colours	cColours;
	int					i;

	cColours.Init();
	AssertSize(0, cColours.NumWindowColours());
	AssertInt(0x1000, cColours.Pixel(0, 0, 0));

	AssertTrue(cColours.AddWindowColour(0x2B, 0x2D, 0x31));
	AssertTrue(cColours.AddWindowColour(0xFF, 0xFF, 0xFF));
	AssertTrue(cColours.AddWindowColour(0x2B, 0x2D, 0x31));
	AssertTrue(cColours.AddWindowColour(0x35, 0x74, 0xF0));
	AssertSize(4, cColours.NumWindowColours());
	AssertInt(0x0001, cColours.Pixel(0x2B, 0x2D, 0x31));
	AssertInt(0x0002, cColours.Pixel(0xFF, 0xFF, 0xFF));
	AssertInt(0x0004, cColours.Pixel(0x35, 0x74, 0xF0));

	//One off a theme's colour isn't it.
	AssertInt(TEST_WIN_HCP65_DIRECT(0x2B, 0x2D, 0x30), cColours.Pixel(0x2B, 0x2D, 0x30));
	AssertInt((9 << 10) | (5 << 5) | 5, cColours.Pixel(0x2B, 0x2D, 0x30));
	AssertInt(0x121F, cColours.Pixel(255, 128, 0));
	AssertInt((31 << 10) | (31 << 5) | 31, cColours.Pixel(255, 255, 254));
	AssertInt(31 << 10, cColours.Pixel(7, 7, 255));
	AssertInt(7 << 10, cColours.Pixel(0, 0, 32));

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

	//No more than the palette's 63.
	for (i = 4; i < WIN_HCP65_WINDOW_COLOURS; i++)
	{
		AssertTrue(cColours.AddWindowColour((uint8)i, (uint8)(i * 3), 9));
	}
	AssertFalse(cColours.AddWindowColour(1, 2, 3));
	AssertSize(WIN_HCP65_WINDOW_COLOURS, cColours.NumWindowColours());
	AssertInt(WIN_HCP65_WINDOW_COLOURS, cColours.Pixel(62, 186, 9));
	AssertInt(0x0001, cColours.Pixel(0x2B, 0x2D, 0x31));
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

	pRead = OMalloc<CInput>((CNativeInput*)NULL);
	ORoot()->Add(pRead);
	AssertTrue(pRead->Read(TEST_WIN_HCP65_XML));
	pMade = OMalloc<CInput>((CNativeInput*)NULL);
	ORoot()->Add(pMade);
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
//
//////////////////////////////////////////////////////////////////////////
void TestWinHCP65(void)
{
	BeginTests();

	TestWinHCP65Colours();
	TestWinHCP65Keys();
	TestWinHCP65Devices();

	TestStatistics();
}

