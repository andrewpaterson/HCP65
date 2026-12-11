#include "WinHCP65WindowFactory.h"
#include "WinHCP65Clipboard.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Clipboard::SetText(const char* szText)
{
	((CWinHCP65WindowFactory*)mpcWindowFactory)->GetClipboardText()->Set(szText);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Nothing has been copied until something is put on it.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Clipboard::GetText(CChars* pszDest)
{
	CChars*	pszText;

	pszText = ((CWinHCP65WindowFactory*)mpcWindowFactory)->GetClipboardText();
	if (pszText->Empty())
	{
		return false;
	}
	pszDest->Append(pszText);
	return true;
}

