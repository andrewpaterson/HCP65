#include <string.h>
#include <stdlib.h>
#include "BaseLib/Logger.h"
#include "BaseLib/DiskFile.h"
#include "BaseLib/MemoryFile.h"
#include "BaseLib/FileBasic.h"
#include "BaseLib/ArrayTemplate.h"
#include "SupportLib/ColourARGB32.h"
#include "SupportLib/ImageCel.h"
#include "WindowLib/JewelTheme.h"
#include "WindowLib/MenuStyle.h"
#include "WindowLib/ButtonImages.h"
#include "WindowLib/CheckBoxImages.h"
#include "WindowLib/ScrollBarImages.h"
#include "WindowLib/ThemeImage.h"
#include "UserLib/HCP65VideoBoard.h"
#include "WinHCP65Theme.h"


#define WIN_HCP65_THEME_BUTTON_SETS		5
#define WIN_HCP65_THEME_BUTTON_CELS		(NUM_BUTTON_STATES * NUM_BUTTON_BORDER_PIECES)
#define WIN_HCP65_THEME_CHECK_CELS		(2 * NUM_CHECK_BOX_STATES)
#define WIN_HCP65_THEME_SCROLL_CELS		(NUM_SCROLL_BAR_ORIENTATIONS * NUM_SCROLL_BAR_PIECES)
#define WIN_HCP65_THEME_CEL_NUMBERS		10
#define WIN_HCP65_THEME_CEL_BYTES		(WIN_HCP65_THEME_CEL_NUMBERS * 2)
#define WIN_HCP65_THEME_INDEX_CHANNEL	CHANNEL(IP_Palette0, CT_Index)
#define WIN_HCP65_THEME_HEADER_BYTES	8		//The magic, the width and the height.

//What follows the picture, always this long (WinHCP65Theme.h's layout): the button sets (each a byte, the tile size
//and the states' colours, then its cels), the check boxes (a byte, then their cels), the scroll bars (a byte, the
//thickness and two colours, then their cels, not hovered then hovered) and the images' cels.
#define WIN_HCP65_THEME_REST_BYTES		(WIN_HCP65_THEME_BUTTON_SETS * (1 + 4 + 4 * NUM_BUTTON_STATES + WIN_HCP65_THEME_CEL_BYTES * WIN_HCP65_THEME_BUTTON_CELS) + \
										 1 + WIN_HCP65_THEME_CEL_BYTES * WIN_HCP65_THEME_CHECK_CELS + \
										 1 + 3 * 4 + WIN_HCP65_THEME_CEL_BYTES * 2 * WIN_HCP65_THEME_SCROLL_CELS + \
										 WIN_HCP65_THEME_CEL_BYTES * TI_NumImages)


//A button set whose cels are given it, not cut from strips.
class CWinHCP65ButtonImages : public CButtonImages
{
CONSTRUCTABLE(CWinHCP65ButtonImages);
DESTRUCTABLE(CWinHCP65ButtonImages);
public:
	void	Init(int32 iTileSize, ARGB32* pasFaceColours);
	void	AddCel(Ptr<CImageCel> pCel);
};


//Scroll bars whose cels are given them, not drawn.
class CWinHCP65ScrollBarImages : public CScrollBarImages
{
CONSTRUCTABLE(CWinHCP65ScrollBarImages);
DESTRUCTABLE(CWinHCP65ScrollBarImages);
public:
	void	Init(int32 iThickness, ARGB32 sColour, ARGB32 sHoverColour);
	void	AddCel(bool bHover, Ptr<CImageCel> pCel);
};


//A cel as the file has it.
struct SWinHCP65ThemeCel
{
	int16	aiNumbers[WIN_HCP65_THEME_CEL_NUMBERS];	//Left, top, width, height, the four offsets, the alignment.
};
static_assert(sizeof(SWinHCP65ThemeCel) == WIN_HCP65_THEME_CEL_BYTES, "A cel is ten int16 in the file.");


//The HCP65's sizes, in EThemeMetric's order, for its 320 by 240 screen and a font of about 15 pixels a line (DRGViewPlan
//question (v)): a dialog or a file chooser opens the screen's size, and the gaps and insets are about half the Jewel's
//(CJewelTheme's, which a PC's are).  The icons are the Jewel's 16 pixels.
static const int32	gaiWinHCP65ThemeMetrics[] =
{
	4,		//TM_ButtonPaddingX
	0,		//TM_ButtonPaddingY
	2,		//TM_ButtonIconGap
	3,		//TM_FieldPaddingX
	0,		//TM_FieldPaddingY
	3,		//TM_CheckBoxGap
	12,		//TM_ComboChevronWidth
	4,		//TM_ComboChevronGap
	12,		//TM_TreeChevronWidth
	18,		//TM_TreeIconWidth
	10,		//TM_TreeIndent
	2,		//TM_TreeRowPadding
	5,		//TM_TabSideGap
	3,		//TM_TabGap
	3,		//TM_TabTopGap
	2,		//TM_TabBottomGap
	2,		//TM_TabUnderline
	16,		//TM_TabIconSize, the theme's icons'
	1,		//TM_MenuInsetX
	3,		//TM_MenuInsetY
	20,		//TM_MenuIconWidth
	7,		//TM_ComboMenuIconWidth
	14,		//TM_MenuChevronWidth
	2,		//TM_MenuItemPadding
	5,		//TM_MenuSeparatorHeight
	1,		//TM_MenuBarPaddingX
	0,		//TM_MenuBarPaddingY
	3,		//TM_MenuSelectionRadius
	3,		//TM_MenuSelectionInset
	4,		//TM_MenuSeparatorInset
	6,		//TM_DialogInset
	6,		//TM_DialogLabelGap
	2,		//TM_DialogRowGap
	5,		//TM_DialogDividerGap
	6,		//TM_DialogButtonGap
	52,		//TM_DialogButtonWidth
	200,	//TM_DialogMinWidth
	4,		//TM_MessageItemsGap
	8,		//TM_MessageItemIndent
	320,	//TM_FileChooserWidth, the screen
	240,	//TM_FileChooserHeight
	240,	//TM_FileChooserMinWidth
	180,	//TM_FileChooserMinHeight
	16,		//TM_FileChooserRowHeight
	20,		//TM_FileChooserIconWidth
	4,		//TM_FileChooserGap
	320,	//TM_GoToWidth
	240,	//TM_GoToHeight
	16,		//TM_GoToRowHeight
	18,		//TM_GoToIconWidth
	4,		//TM_GoToGap
	320,	//TM_FindWidth
	240,	//TM_FindHeight
	240,	//TM_ChooserWidth
	160,	//TM_ChooserPreviewWidth
	8,		//TM_ChooserRows
	3,		//TM_DockFrameBorder
	20,		//TM_DockGuideSize
	22,		//TM_DockGuideStep
	5,		//TM_DockGuideInset
	4,		//TM_DockGuideArrowLength
	2,		//TM_DockGuideArrowTip
	5,		//TM_DockGuideIconInset
	2,		//TM_DockGuideIconTitle
	3,		//TM_DockGuideBarInset
	2,		//TM_DockGuideBarWidth
	5,		//TM_DockGuideBarEnd
	3,		//TM_DockSashSize
	3,		//TM_DockIslandMargin
	5,		//TM_DockIslandRadius
	18,		//TM_DockTitleBarHeight
	5,		//TM_DockTitleGap
	16,		//TM_DockTitleButtonWidth
	16,		//TM_AutoHideStripSize
	6,		//TM_AutoHideTabGap
	3,		//TM_AutoHideTabSpacing
	2,		//TM_AutoHideLine
	3,		//TM_AutoHideEdge
	3,		//TM_SplitSashSize
	22,		//TM_ToolbarThickness
	2,		//TM_ToolbarInset
	7,		//TM_ToolbarSeparatorSpace
	14,		//TM_ToolbarSeparatorLength
	16,		//TM_StatusBarHeight
	4,		//TM_StatusFieldGap
	10,		//TM_StatusSeparatorLength
	4,		//TM_ToolTipPaddingX
	2,		//TM_ToolTipPaddingY
	16,		//TM_ToolTipOffset
};
static_assert(sizeof(gaiWinHCP65ThemeMetrics) / sizeof(gaiWinHCP65ThemeMetrics[0]) == TM_NumMetrics, "gaiWinHCP65ThemeMetrics needs a row for each EThemeMetric.");


typedef CArrayTemplate<CImageCel*>	CArrayWinHCP65ThemeCels;


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65ButtonImages::Init(int32 iTileSize, ARGB32* pasFaceColours)
{
	size	i;

	PreInit();

	maCels.Init();
	for (i = 0; i < NUM_BUTTON_STATES; i++)
	{
		masFaceColours[i] = pasFaceColours[i];
	}
	miTileSize = iTileSize;

	PostInit();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65ButtonImages::AddCel(Ptr<CImageCel> pCel)
{
	maCels.Add(pCel);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65ScrollBarImages::Init(int32 iThickness, ARGB32 sColour, ARGB32 sHoverColour)
{
	PreInit();

	maCels.Init();
	maHoverCels.Init();
	miThickness = iThickness;
	msColour = sColour;
	msHoverColour = sHoverColour;
	meOrder = CCO_RGB;

	PostInit();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65ScrollBarImages::AddCel(bool bHover, Ptr<CImageCel> pCel)
{
	(bHover ? &maHoverCels : &maCels)->Add(pCel);
}


//////////////////////////////////////////////////////////////////////////
//
// The window palette as the Video Board's driver loads it: the Jewel dark
// theme's colours in EThemeColour's order, then its pairs for the edges
// of text.
//
//////////////////////////////////////////////////////////////////////////
void WinHCP65JewelDarkColours(CWinHCP65Colours* pcColours)
{
	static const uint8	gauiWinHCP65Pairs[VIDEO_WINDOW_NUM_PAIRS][2] = { VIDEO_WINDOW_PAIRS };
	size				i;
	uint32				uiRed;
	uint32				uiGreen;
	uint32				uiBlue;
	uint32				uiAlpha;

	for (i = 0; i < TC_NumColours; i++)
	{
		Get32BitColour(&uiRed, &uiGreen, &uiBlue, &uiAlpha, CJewelTheme::GetDarkColour((EThemeColour)i));
		pcColours->AddWindowColour((uint8)uiRed, (uint8)uiGreen, (uint8)uiBlue);
	}
	for (i = 0; i < VIDEO_WINDOW_NUM_PAIRS; i++)
	{
		pcColours->AddPair(gauiWinHCP65Pairs[i][0], gauiWinHCP65Pairs[i][1]);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The theme's cels in the file's order, NULL for one it hasn't, and the
// sets it has.
//
//////////////////////////////////////////////////////////////////////////
static void WinHCP65ThemeCels(Ptr<CWindowTheme> pTheme, CArrayWinHCP65ThemeCels* papcCels, Ptr<CButtonImages>* papButtons)
{
	Ptr<CCheckBoxImages>	pChecks;
	Ptr<CScrollBarImages>	pScroll;
	CImageCel*				pcCel;
	size					i;
	size					j;

	papButtons[0] = pTheme->GetButtonImages(BL_Normal);
	papButtons[1] = pTheme->GetDefaultButtonImages(BL_Normal);
	papButtons[2] = pTheme->GetButtonImages(BL_Small);
	if (papButtons[2] == papButtons[0])
	{
		papButtons[2] = NULL;
	}
	papButtons[3] = pTheme->GetButtonImages(BL_Flat);
	papButtons[4] = pTheme->GetMenuBarButtonImages();
	for (i = 0; i < WIN_HCP65_THEME_BUTTON_SETS; i++)
	{
		for (j = 0; j < WIN_HCP65_THEME_BUTTON_CELS; j++)
		{
			pcCel = papButtons[i].IsNotNull() ? &papButtons[i]->GetCel((EButtonState)(j / NUM_BUTTON_BORDER_PIECES), (EButtonBorderPiece)(j % NUM_BUTTON_BORDER_PIECES)) : NULL;
			papcCels->Add(&pcCel);
		}
	}

	pChecks = pTheme->GetCheckBoxImages();
	for (j = 0; j < WIN_HCP65_THEME_CHECK_CELS; j++)
	{
		pcCel = pChecks.IsNotNull() ? &pChecks->GetCel(j >= NUM_CHECK_BOX_STATES, (ECheckBoxState)(j % NUM_CHECK_BOX_STATES)) : NULL;
		papcCels->Add(&pcCel);
	}

	pScroll = pTheme->GetScrollBarImages();
	for (j = 0; j < 2 * WIN_HCP65_THEME_SCROLL_CELS; j++)
	{
		pcCel = pScroll.IsNotNull() ? &pScroll->GetCel((EScrollBarOrientation)((j % WIN_HCP65_THEME_SCROLL_CELS) / NUM_SCROLL_BAR_PIECES), (EScrollBarPiece)(j % NUM_SCROLL_BAR_PIECES), j >= WIN_HCP65_THEME_SCROLL_CELS) : NULL;
		papcCels->Add(&pcCel);
	}

	for (j = 0; j < TI_NumImages; j++)
	{
		pcCel = &pTheme->GetImage((EThemeImage)j);
		papcCels->Add(&pcCel);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A cel's pixels into the picture at (iLeft, iTop), each its colour's
// entry and its opacity.  False if the cel's image hasn't a byte each of
// red, green and blue.
//
//////////////////////////////////////////////////////////////////////////
static bool WinHCP65ThemePixels(CImageCel* pcCel, CWinHCP65Colours* pcColours, uint8* puiPicture, int32 iLeft, int32 iTop)
{
	Ptr<CImage>				pImage;
	CArrayChannelOffset*	pacChannels;
	CChannel*				pcChannel;
	CInt32Rect*				pcRect;
	size					i;
	size					uiRed;
	size					uiGreen;
	size					uiBlue;
	size					uiOpacity;
	size					uiColours;
	bool					bOpacity;
	size					uiStride;
	int32					x;
	int32					y;
	uint8*					puiSource;
	uint8*					puiDest;
	uint8					uiAlpha;

	pImage = pcCel->GetSourceImage();
	uiRed = 0;
	uiGreen = 0;
	uiBlue = 0;
	uiOpacity = 0;
	uiColours = 0;
	bOpacity = false;
	pacChannels = pImage->GetChannelOffsets();
	for (i = 0; i < pacChannels->NumElements(); i++)
	{
		pcChannel = pacChannels->Get(i);
		if (pcChannel->miByteSize == 1)
		{
			if (pcChannel->iChannel == IMAGE_DIFFUSE_RED)
			{
				uiRed = pcChannel->miByteOffset;
				uiColours++;
			}
			else if (pcChannel->iChannel == IMAGE_DIFFUSE_GREEN)
			{
				uiGreen = pcChannel->miByteOffset;
				uiColours++;
			}
			else if (pcChannel->iChannel == IMAGE_DIFFUSE_BLUE)
			{
				uiBlue = pcChannel->miByteOffset;
				uiColours++;
			}
			else if (pcChannel->iChannel == IMAGE_OPACITY)
			{
				uiOpacity = pcChannel->miByteOffset;
				bOpacity = true;
			}
		}
	}
	if (uiColours != 3)
	{
		return false;
	}

	uiStride = pImage->GetPixelByteStride();
	pcRect = &pcCel->GetSubImage()->mcImageRect;
	for (y = 0; y < pcRect->GetHeight(); y++)
	{
		puiSource = &((uint8*)pImage->GetData())[((lsize)(pcRect->GetTop() + y) * (lsize)pImage->GetWidth() + (lsize)pcRect->GetLeft()) * uiStride];
		puiDest = &puiPicture[((lsize)(iTop + y) * WIN_HCP65_THEME_WIDTH + (lsize)iLeft) * 2];
		for (x = 0; x < pcRect->GetWidth(); x++)
		{
			uiAlpha = bOpacity ? puiSource[uiOpacity] : WIN_HCP65_COVERED;
			puiDest[0] = (uiAlpha == 0) ? 0 : pcColours->Index(puiSource[uiRed], puiSource[uiGreen], puiSource[uiBlue]);
			puiDest[1] = uiAlpha;
			puiSource += uiStride;
			puiDest += 2;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Writes the theme's images as a file for the HCP65, their colours as
// pcColours' entries.  False if it can't be written, or an image is wider
// than the picture or not red, green and blue.
//
//////////////////////////////////////////////////////////////////////////
bool WinHCP65WriteTheme(Ptr<CWindowTheme> pTheme, CWinHCP65Colours* pcColours, const char* szFileName)
{
	CArrayWinHCP65ThemeCels				apcCels;
	CArrayTemplate<SWinHCP65ThemeCel>	asCels;
	Ptr<CButtonImages>					apButtons[WIN_HCP65_THEME_BUTTON_SETS];
	Ptr<CCheckBoxImages>				pChecks;
	Ptr<CScrollBarImages>				pScroll;
	SWinHCP65ThemeCel*					psCel;
	CImageCel*							pcCel;
	CSubImage*							pcSubImage;
	CFileBasic							cFile;
	uint8*								puiPicture;
	size								i;
	size								j;
	size								uiCel;
	int32								iLeft;
	int32								iTop;
	int32								iRowHeight;
	int32								iWidth;
	int32								iHeight;
	bool								bResult;

	apcCels.Init();
	asCels.Init();
	WinHCP65ThemeCels(pTheme, &apcCels, apButtons);

	//Where each goes in the picture: along a row until it is full, then a row under the tallest of it.
	iLeft = 0;
	iTop = 0;
	iRowHeight = 0;
	bResult = true;
	for (i = 0; i < apcCels.NumElements(); i++)
	{
		pcCel = *apcCels.Get(i);
		psCel = asCels.Add();
		memset(psCel, 0, sizeof(SWinHCP65ThemeCel));
		if (pcCel == NULL)
		{
			psCel->aiNumbers[0] = WIN_HCP65_THEME_NO_CEL;
			continue;
		}
		pcSubImage = pcCel->GetSubImage();
		iWidth = pcSubImage->GetImageWidth();
		iHeight = pcSubImage->GetImageHeight();
		if (iWidth > WIN_HCP65_THEME_WIDTH)
		{
			bResult = false;
			break;
		}
		if (iLeft + iWidth > WIN_HCP65_THEME_WIDTH)
		{
			iLeft = 0;
			iTop += iRowHeight;
			iRowHeight = 0;
		}
		psCel->aiNumbers[0] = (int16)iLeft;
		psCel->aiNumbers[1] = (int16)iTop;
		psCel->aiNumbers[2] = (int16)iWidth;
		psCel->aiNumbers[3] = (int16)iHeight;
		psCel->aiNumbers[4] = (int16)pcSubImage->msOffsetTopLeft.x;
		psCel->aiNumbers[5] = (int16)pcSubImage->msOffsetTopLeft.y;
		psCel->aiNumbers[6] = (int16)pcSubImage->msOffsetBottomRight.x;
		psCel->aiNumbers[7] = (int16)pcSubImage->msOffsetBottomRight.y;
		psCel->aiNumbers[8] = (int16)pcSubImage->msAlignment.x;
		psCel->aiNumbers[9] = (int16)pcSubImage->msAlignment.y;
		iLeft += iWidth;
		if (iHeight > iRowHeight)
		{
			iRowHeight = iHeight;
		}
	}
	iHeight = iTop + iRowHeight;
	if (iHeight == 0)
	{
		iHeight = 1;
	}

	puiPicture = NULL;
	if (bResult)
	{
		puiPicture = (uint8*)malloc((size_t)WIN_HCP65_THEME_WIDTH * iHeight * 2);
		memset(puiPicture, 0, (size_t)WIN_HCP65_THEME_WIDTH * iHeight * 2);
		for (i = 0; bResult && (i < apcCels.NumElements()); i++)
		{
			pcCel = *apcCels.Get(i);
			psCel = asCels.Get(i);
			if (pcCel && (psCel->aiNumbers[2] > 0) && (psCel->aiNumbers[3] > 0))
			{
				bResult = WinHCP65ThemePixels(pcCel, pcColours, puiPicture, psCel->aiNumbers[0], psCel->aiNumbers[1]);
			}
		}
	}

	if (bResult)
	{
		cFile.Init(DiskFile(szFileName));
		bResult = cFile.Open(EFM_Write_Create);
		if (bResult)
		{
			bResult &= cFile.WriteData(WIN_HCP65_THEME_MAGIC, 4);
			bResult &= cFile.WriteInt16((uint16)WIN_HCP65_THEME_WIDTH);
			bResult &= cFile.WriteInt16((uint16)iHeight);
			bResult &= cFile.WriteData(puiPicture, (lsize)WIN_HCP65_THEME_WIDTH * iHeight * 2);

			uiCel = 0;
			for (i = 0; i < WIN_HCP65_THEME_BUTTON_SETS; i++)
			{
				bResult &= cFile.WriteInt8((uint8)(apButtons[i].IsNotNull() ? 1 : 0));
				bResult &= cFile.WriteInt32(apButtons[i].IsNotNull() ? apButtons[i]->GetTileSize() : (int32)0);
				for (j = 0; j < NUM_BUTTON_STATES; j++)
				{
					bResult &= cFile.WriteInt32((uint32)(apButtons[i].IsNotNull() ? apButtons[i]->GetFaceColour((EButtonState)j) : 0));
				}
				bResult &= cFile.WriteData(asCels.Get(uiCel), sizeof(SWinHCP65ThemeCel) * WIN_HCP65_THEME_BUTTON_CELS);
				uiCel += WIN_HCP65_THEME_BUTTON_CELS;
			}

			pChecks = pTheme->GetCheckBoxImages();
			bResult &= cFile.WriteInt8((uint8)(pChecks.IsNotNull() ? 1 : 0));
			bResult &= cFile.WriteData(asCels.Get(uiCel), sizeof(SWinHCP65ThemeCel) * WIN_HCP65_THEME_CHECK_CELS);
			uiCel += WIN_HCP65_THEME_CHECK_CELS;

			pScroll = pTheme->GetScrollBarImages();
			bResult &= cFile.WriteInt8((uint8)(pScroll.IsNotNull() ? 1 : 0));
			bResult &= cFile.WriteInt32(pScroll.IsNotNull() ? pScroll->GetThickness() : (int32)0);
			bResult &= cFile.WriteInt32((uint32)(pScroll.IsNotNull() ? pScroll->GetColour() : 0));
			bResult &= cFile.WriteInt32((uint32)(pScroll.IsNotNull() ? pScroll->GetHoverColour() : 0));
			bResult &= cFile.WriteData(asCels.Get(uiCel), sizeof(SWinHCP65ThemeCel) * 2 * WIN_HCP65_THEME_SCROLL_CELS);
			uiCel += 2 * WIN_HCP65_THEME_SCROLL_CELS;

			bResult &= cFile.WriteData(asCels.Get(uiCel), sizeof(SWinHCP65ThemeCel) * TI_NumImages);
			bResult &= cFile.Close();
		}
		cFile.Kill();
	}

	if (puiPicture)
	{
		free(puiPicture);
	}
	asCels.Kill();
	apcCels.Kill();
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The file's next cel, over the picture; NULL if the theme hadn't it.  A
// cel not inside the picture isn't one: *pbResult is made false.
//
//////////////////////////////////////////////////////////////////////////
static Ptr<CImageCel> WinHCP65ThemeReadCel(CFileBasic* pcFile, Ptr<CImage> pPicture, bool* pbResult)
{
	SWinHCP65ThemeCel	sCel;
	Ptr<CImageCel>		pCel;
	int16*				pi;

	if (!pcFile->ReadData(&sCel, sizeof(SWinHCP65ThemeCel)))
	{
		*pbResult = false;
		return NULL;
	}
	pi = sCel.aiNumbers;
	if (pi[0] == WIN_HCP65_THEME_NO_CEL)
	{
		return NULL;
	}
	if ((pi[0] < 0) || (pi[1] < 0) || (pi[2] < 0) || (pi[3] < 0) ||
		((int32)pi[0] + pi[2] > (int32)pPicture->GetWidth()) || ((int32)pi[1] + pi[3] > (int32)pPicture->GetHeight()))
	{
		*pbResult = false;
		return NULL;
	}
	pCel = OMalloc<CImageCel>(pPicture, (int32)pi[0], (int32)pi[1], (int32)(pi[0] + pi[2]), (int32)(pi[1] + pi[3]), (int32)pi[4], (int32)pi[5], (int32)pi[6], (int32)pi[7]);
	pCel->GetSubImage()->msAlignment.Init(pi[8], pi[9]);
	return pCel;
}


//////////////////////////////////////////////////////////////////////////
//
// The Jewel dark theme with its images read from a file WinHCP65WriteTheme
// wrote of it, and pFont its font.  NULL if the file can't be read.
//
//////////////////////////////////////////////////////////////////////////
Ptr<CWindowTheme> WinHCP65ReadJewelDarkTheme(const char* szFileName, Ptr<CFont> pFont)
{
	CFileBasic						cDisk;
	CFileBasic						cFile;
	Ptr<CWindowTheme>				pTheme;
	Ptr<CImage>						pPicture;
	Ptr<CWinHCP65ButtonImages>		apButtons[WIN_HCP65_THEME_BUTTON_SETS];
	Ptr<CCheckBoxImages>			pChecks;
	Ptr<CWinHCP65ScrollBarImages>	pScroll;
	Ptr<CMenuStyle>					pComboStyle;
	Ptr<CImageCel>					pCel;
	char							acMagic[4];
	uint16							uiWidth;
	uint16							uiHeight;
	uint8							uiThere;
	int32							iSize;
	uint32							auiColours[NUM_BUTTON_STATES];
	void*							pvRest;
	lsize							uiPicture;
	size							i;
	size							j;
	bool							bResult;

	cDisk.Init(DiskFile(szFileName));
	if (!cDisk.Open(EFM_Read))
	{
		cDisk.Kill();
		gcLogger.Error2(__METHOD__, " The theme's file [", szFileName, "] can't be opened.", NULL);
		return NULL;
	}

	uiWidth = 0;
	uiHeight = 0;
	bResult = cDisk.ReadData(acMagic, 4) && (memcmp(acMagic, WIN_HCP65_THEME_MAGIC, 4) == 0);
	bResult = bResult && cDisk.ReadInt16(&uiWidth) && cDisk.ReadInt16(&uiHeight) && (uiWidth != 0) && (uiHeight != 0);

	//The file is the picture and the rest, exactly.  The picture is read into the image it stays in; the rest, which
	//is small, all at once.
	uiPicture = (lsize)uiWidth * uiHeight * 2;
	bResult = bResult && (cDisk.Size() == (filePos)(WIN_HCP65_THEME_HEADER_BYTES + uiPicture + WIN_HCP65_THEME_REST_BYTES));
	pvRest = NULL;
	if (bResult)
	{
		pPicture = OMalloc<CImage>(uiWidth, uiHeight, PT_uint8, (EChannel)WIN_HCP65_THEME_INDEX_CHANNEL, (EChannel)IMAGE_OPACITY, CHANNEL_STOP);
		bResult = pPicture.IsNotNull() && (pPicture->GetData() != NULL) && cDisk.ReadData(pPicture->GetData(), uiPicture);
	}
	if (bResult)
	{
		pvRest = malloc((size)WIN_HCP65_THEME_REST_BYTES);
		bResult = (pvRest != NULL) && cDisk.ReadData(pvRest, WIN_HCP65_THEME_REST_BYTES);
	}
	cDisk.Close();
	cDisk.Kill();
	if (!bResult)
	{
		if (pvRest)
		{
			free(pvRest);
		}
		gcLogger.Error2(__METHOD__, " The theme's file [", szFileName, "] isn't a theme's.", NULL);
		return NULL;
	}

	cFile.Init(MemoryFile(pvRest, WIN_HCP65_THEME_REST_BYTES));
	cFile.Open(EFM_Read);
	pTheme = OMalloc<CWindowTheme>(pFont);
	for (i = 0; i < WIN_HCP65_THEME_BUTTON_SETS; i++)
	{
		bResult &= cFile.ReadInt8(&uiThere);
		bResult &= cFile.ReadInt32(&iSize);
		for (j = 0; j < NUM_BUTTON_STATES; j++)
		{
			bResult &= cFile.ReadInt32(&auiColours[j]);
		}
		if (bResult && uiThere)
		{
			apButtons[i] = OMalloc<CWinHCP65ButtonImages>(iSize, (ARGB32*)auiColours);
		}
		for (j = 0; j < WIN_HCP65_THEME_BUTTON_CELS; j++)
		{
			pCel = WinHCP65ThemeReadCel(&cFile, pPicture, &bResult);
			if (apButtons[i].IsNotNull())
			{
				apButtons[i]->AddCel(pCel);
			}
		}
	}

	bResult &= cFile.ReadInt8(&uiThere);
	if (bResult && uiThere)
	{
		pChecks = OMalloc<CCheckBoxImages>();
	}
	for (j = 0; j < WIN_HCP65_THEME_CHECK_CELS; j++)
	{
		pCel = WinHCP65ThemeReadCel(&cFile, pPicture, &bResult);
		if (pChecks.IsNotNull())
		{
			pChecks->SetCel(j >= NUM_CHECK_BOX_STATES, (ECheckBoxState)(j % NUM_CHECK_BOX_STATES), pCel);
		}
	}

	bResult &= cFile.ReadInt8(&uiThere);
	bResult &= cFile.ReadInt32(&iSize);
	bResult &= cFile.ReadInt32(&auiColours[0]);
	bResult &= cFile.ReadInt32(&auiColours[1]);
	if (bResult && uiThere)
	{
		pScroll = OMalloc<CWinHCP65ScrollBarImages>(iSize, (ARGB32)auiColours[0], (ARGB32)auiColours[1]);
	}
	for (j = 0; j < 2 * WIN_HCP65_THEME_SCROLL_CELS; j++)
	{
		pCel = WinHCP65ThemeReadCel(&cFile, pPicture, &bResult);
		if (pScroll.IsNotNull())
		{
			pScroll->AddCel(j >= WIN_HCP65_THEME_SCROLL_CELS, pCel);
		}
	}

	for (j = 0; j < TI_NumImages; j++)
	{
		pCel = WinHCP65ThemeReadCel(&cFile, pPicture, &bResult);
		if (pCel.IsNotNull())
		{
			pTheme->SetImage((EThemeImage)j, pCel);
		}
	}
	cFile.Close();
	cFile.Kill();
	free(pvRest);
	if (!bResult)
	{
		gcLogger.Error2(__METHOD__, " The theme's file [", szFileName, "] ends early.", NULL);
		return NULL;
	}

	//As CJewelTheme::CreateDarkTheme, but for where the images come from.
	pTheme->SetButtonImages(apButtons[0], apButtons[1]);
	pTheme->SetSmallButtonImages(apButtons[2]);
	pTheme->SetToolButtonImages(apButtons[3]);
	pTheme->SetMenuBarButtonImages(apButtons[4]);
	pTheme->SetCheckBoxImages(pChecks);
	pTheme->SetScrollBarImages(pScroll);
	CJewelTheme::SetColours(pTheme);
	WinHCP65SetMetrics(pTheme);
	pTheme->SetMenuStyle(OMalloc<CMenuStyle>(pTheme));
	pComboStyle = OMalloc<CMenuStyle>(pTheme);
	pComboStyle->SetIconWidth(pTheme->GetMetric(TM_ComboMenuIconWidth));
	pTheme->SetComboMenuStyle(pComboStyle);
	return pTheme;
}


//////////////////////////////////////////////////////////////////////////
//
// The HCP65's sizes (gaiWinHCP65ThemeMetrics) set on a theme, in place of
// the Jewel's.
//
//////////////////////////////////////////////////////////////////////////
void WinHCP65SetMetrics(Ptr<CWindowTheme> pTheme)
{
	size	i;

	for (i = 0; i < TM_NumMetrics; i++)
	{
		pTheme->SetMetric((EThemeMetric)i, gaiWinHCP65ThemeMetrics[i]);
	}
}
