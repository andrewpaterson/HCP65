#ifndef __WIN_HCP65_FONT_H__
#define __WIN_HCP65_FONT_H__
#include "StandardLib/Pointer.h"
#include "SupportLib/Font.h"
#include "SupportLib/ColourARGB32.h"


#define WIN_HCP65_FONT_MAGIC		"WHF2"		//WHF1's rectangles were left, top, right and bottom.
#define WIN_HCP65_FONT_KEY_MOST		8		//A glyph's key's bytes at most.
#define WIN_HCP65_FONT_NAME_MOST	255


//Design page: Docs/hcp65/design/windows.md
//A font as a file the HCP65 reads quickly, in place of SupportLib's three (a text file of the glyphs, a text file of
//their cels and a PNG, 26 seconds to read on the machine): the host reads those and writes this (WinHCP65WriteFont),
//and the machine makes the same font from it (WinHCP65ReadFont), in the colour it is given (white for SupportLib's
//CFontColours, the theme's text colour for a theme, since the HCP65 draws text in its picture's colour), its picture
//four bytes a pixel as SupportLib's reader makes it, because SupportLib's blitters draw it.
//
//The file: WIN_HCP65_FONT_MAGIC; the name's length (a byte) and the name; the space's width, the ascent and the
//descent (int16 each); the picture's width and height (uint16 each); how many glyphs (uint16); the glyphs; then the
//picture's coverage, a byte a pixel, a row after another.  A glyph is its key's length (a byte), its key in
//WIN_HCP65_FONT_KEY_MOST bytes, its step (int16) and ten int16: its rectangle in the picture (left, top, width,
//height, as a theme's cels are, WinHCP65Theme.h), its four offsets and its alignment.  Numbers are little endian.
bool		WinHCP65WriteFont(Ptr<CFont> pFont, const char* szFileName);
Ptr<CFont>	WinHCP65ReadFont(const char* szFileName, ARGB32 sColour);


#endif // __WIN_HCP65_FONT_H__
