#include "BaseLib/Logger.h"
#include "BaseLib/LogString.h"


//////////////////////////////////////////////////////////////////////////
//
// The kernal has no log.  BaseLib logs what goes wrong in the code the
// kernal links from it (a damaged file read, memory not had), and says it
// to its caller as well, which is all the kernal uses.  These stand for
// BaseLib's logger and the functions that write its messages, so theirs
// aren't linked: a library's object is linked only for a name nothing else
// defines.  Theirs never logged anything here, as nothing initialised the
// logger, but each error wrote its message first, in the kernal's heap.
// A use of another function of Logger.cpp or LogString.cpp links that
// file, which defines these twice, and fails.
//
//////////////////////////////////////////////////////////////////////////
CLogger		gcLogger;


void CLogger::Add(const char* szText) {}
void CLogger::Break(void) {}
bool CLogger::Error(const char* szText) { return false; }
bool CLogger::Error2(const char* szText, ...) { return false; }


static char	gszKernalNoText[1];


char* MethodToString(const char* szFile, size iLine, const char* szFunction) { return gszKernalNoText; }
char* SizeToString(size i, uint16 uiBase) { return gszKernalNoText; }
char* StringToString(const char* szSource) { return gszKernalNoText; }
