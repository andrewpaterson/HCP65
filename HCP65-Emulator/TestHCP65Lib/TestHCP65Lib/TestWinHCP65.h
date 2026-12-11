#ifndef __TEST_WIN_HCP65_H__
#define __TEST_WIN_HCP65_H__


//Writes the Jewel dark theme's images as the file the HCP65 reads (WinHCP65Lib/WinHCP65Theme.h), for a test's card.
bool TestWinHCP65WriteThemeFile(const char* szFileName);


//Reads TestWindowLib's font with SupportLib's reader and writes it as the file the HCP65 reads
//(WinHCP65Lib/WinHCP65Font.h).
bool TestWinHCP65WriteFontFile(const char* szFileName);

#endif // __TEST_WIN_HCP65_H__
