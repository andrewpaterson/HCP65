#ifndef __WIN_HCP65_THEME_H__
#define __WIN_HCP65_THEME_H__
#include "StandardLib/Pointer.h"
#include "SupportLib/Font.h"
#include "WindowLib/WindowTheme.h"
#include "WinHCP65Colours.h"


#define WIN_HCP65_THEME_MAGIC		"WHT1"
#define WIN_HCP65_THEME_WIDTH		256		//The picture's width, in pixels.
#define WIN_HCP65_THEME_NO_CEL		(-1)	//A cel's left when the theme hasn't it.


//Design page: Docs/hcp65/design/windows.md
//A window theme's images as a file the HCP65 reads, in place of drawing them (the Jewel dark theme's take 56 seconds
//to draw on the machine).  The host makes the theme as everywhere and writes it (WinHCP65WriteTheme): every cel of its
//button sets, check boxes, scroll bars and images, their pixels packed into one picture of two bytes a pixel, the
//window palette's entry of the pixel's colour and how much of the pixel it covers, which is what a canvas draws
//(CWinHCP65Canvas).  The machine reads the picture and makes the cels over it (WinHCP65ReadJewelDarkTheme), in a
//theme whose colours and menu styles are made by WindowLib as always, and whose sizes are the HCP65's own
//(WinHCP65SetMetrics: its 320 by 240 screen, where a dialog opens the screen's size).
//
//The file: WIN_HCP65_THEME_MAGIC; the picture's width and height (uint16 each) and its pixels, a row after another,
//each its entry then its coverage; then, each with a byte that says it is there, five button sets (normal, default,
//small, tool, menu bar: the tile's size, the four states' face colours, a cel for each piece of each state), the
//check boxes (a cel a state, unticked then ticked), the scroll bars (thickness, colour, hover colour, a cel a piece
//of each orientation, then the same hovered); then a cel for each EThemeImage.  A cel is ten int16: where it is in
//the picture (left, top, width, height; a left of WIN_HCP65_THEME_NO_CEL if the theme hasn't it), its four offsets
//and its alignment.  Numbers are little endian.
void				WinHCP65JewelDarkColours(CWinHCP65Colours* pcColours);
bool				WinHCP65WriteTheme(Ptr<CWindowTheme> pTheme, CWinHCP65Colours* pcColours, const char* szFileName);
Ptr<CWindowTheme>	WinHCP65ReadJewelDarkTheme(const char* szFileName, Ptr<CFont> pFont);
void				WinHCP65SetMetrics(Ptr<CWindowTheme> pTheme);


#endif // __WIN_HCP65_THEME_H__
