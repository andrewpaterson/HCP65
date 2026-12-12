#ifndef __HCP65_EXE_BUILDER_H__
#define __HCP65_EXE_BUILDER_H__
#include "BaseLib/Chars.h"
#include "Assembler65Lib/Asm65Executable.h"
#include "CppCompiler65Lib/CPP65Builder.h"


#define HCP65_EXE_ENTRY_SYMBOL		"UserStart"
#define HCP65_EXE_HEAP_SIZE_SYMBOL	"UserHeapSize"
#define HCP65_EXE_CODE_LIMIT		0xFB0000		//Code and data are anywhere from bank 1 up to the maths tables (HCP65User.h's KERNAL_HEAP_END).
#define HCP65_EXE_DEFAULT_HEAP		0x20000


//Builds a program for the HCP65 kernal to run from its Visual Studio project (as HCP65-IDE builds its solution): the
//user start up (Libraries/UserLib/UserStart.asm) and the kernal calls, the program's units (compiled for the W65C816),
//BaseLib and Libc65.  The executable is a CAsm65Object (as
//CAsm65Object::Write writes it) with one section placed at each linked segment's address in the process's own banks,
//no relocations, an absolute global UserStart, the entry point, and an absolute global UserHeapSize: the heap the
//program needs, which the kernal maps where Libc65's heap is (and tells Libc65 where it ends).  The format is a CAsm65Executable's, as an HCP65 configuration of HCP65-IDE describes it.
class CHCP65ExeBuilder
{
protected:
	CCPP65Builder	mcBuilder;
	CAsm65Executable	mcExecutable;
	CChars			mszErrors;
	uint32			muiHeapSize;

public:
	void			Init(void);
	void			Kill(void);

	void			SetHeapSize(uint32 uiHeapSize);
	void			SetMathTables(bool bMathTables);
	void			SetExceptions(bool bExceptions);
	bool			Build(const char* szCommonLibraries, const char* szHCP65Libraries, const char* szUser, const char* szProjectFile, const char** aszLibraries = NULL);

	uint8*			GetExecutable(void) const;
	size			GetExecutableSize(void) const;
	CAsmDebugInfo*		GetDebugInfo(void);
	const char*		GetMap(void);
	const char*		GetErrors(void) const;
	size			NumMissing(void);
	char*			GetMissing(size uiIndex);

protected:
	bool			MakeExecutable(void);
};


#endif // __HCP65_EXE_BUILDER_H__
