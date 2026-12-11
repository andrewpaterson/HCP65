#ifndef __WIN_HCP65_DEVICES_H__
#define __WIN_HCP65_DEVICES_H__
#include "InputLib/InputDevices.h"


//The descriptions' IDs, WinInputLib's.
#define WIN_HCP65_KEYBOARD_DESCRIPTION	"WinRAW Keyboard: Standard 104 Button Keyboard"
#define WIN_HCP65_MOUSE_DESCRIPTION		"WinRAW Mouse: Standard 5 Button Mouse"


//The HCP65's keyboard and mouse described to InputLib from tables, as CInputDevices::Read describes them from
//WinInputLib's XML: their categories and generics, their formats, their sources and the keyboard's variables.  A
//description, category or format pcDevices has already (the XML read) is left as it is.  False if one can't be made.
bool WinHCP65DescribeDevices(CInputDevices* pcDevices);


#endif // __WIN_HCP65_DEVICES_H__
