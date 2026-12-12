#ifndef __TEST_WIN_HCP65_H__
#define __TEST_WIN_HCP65_H__


//Writes the Jewel dark theme's images as the file the HCP65 reads (WinHCP65Lib/WinHCP65Theme.h), for a test's card.
bool TestWinHCP65WriteThemeFile(const char* szFileName);


//Reads TestWindowLib's font with SupportLib's reader and writes it as the file the HCP65 reads
//(WinHCP65Lib/WinHCP65Font.h).
bool TestWinHCP65WriteFontFile(const char* szFileName);
bool TestWinHCP65WriteSmallFontFile(const char* szFileName);


//Writes a font file the HCP65 reads of uiGlyphs glyphs, each with a key of its own (TestWinHCP65ManyGlyphsKey) and its
//index as its step, over a picture TEST_WIN_HCP65_MANY_SIZE pixels square.  TEST_WIN_HCP65_MANY_GLYPHS of them are
//more than 64KB of glyphs (2,114 are).
#define TEST_WIN_HCP65_MANY_SIZE	16
#define TEST_WIN_HCP65_MANY_GLYPHS	2200
bool TestWinHCP65WriteManyGlyphsFont(const char* szFileName, size uiGlyphs);
void TestWinHCP65ManyGlyphsKey(size uiGlyph, uint8* puiKey);


//Adds uiBytes zeros to the end of a file.
bool TestWinHCP65AddZeros(const char* szFileName, lsize uiBytes);

#endif // __TEST_WIN_HCP65_H__
