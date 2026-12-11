#ifndef __WIN_HCP65_CLIPBOARD_H__
#define __WIN_HCP65_CLIPBOARD_H__
#include "WindowLib/NativeClipboard.h"


//The clipboard on the HCP65 is the program's own: the text is kept by the factory, so every window it makes shares
//it, and it is gone when the program ends.
class CWinHCP65Clipboard : public CNativeClipboard
{
CONSTRUCTABLE(CWinHCP65Clipboard);
protected:
	bool	SetText(const char* szText) override;
	bool	GetText(CChars* pszDest) override;
};


#endif // __WIN_HCP65_CLIPBOARD_H__

