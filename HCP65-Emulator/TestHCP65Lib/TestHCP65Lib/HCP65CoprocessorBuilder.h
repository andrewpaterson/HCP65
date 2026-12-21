#ifndef __HCP65_COPROCESSOR_BUILDER_H__
#define __HCP65_COPROCESSOR_BUILDER_H__
#include "BaseLib/Chars.h"
#include "BaseLib/ArrayUint8.h"
#include "CppCompiler65Lib/CPP65Builder.h"
#include "Assembler65Lib/Asm65Coprocessor.h"


#define HCP65_COPROCESSOR_ENTRY_SYMBOL	"CoprocStart"	//HCP65/Coprocessor's CoprocStart.asm.
#define HCP65_COPROCESSOR_LIMIT			0x100000		//A coprocessor's memory.


//Builds a program for a Coprocessor Board's W65C816 from its Visual Studio project (as HCP65-IDE builds a solution whose
//HCP65Link is a Coprocessor): HCP65/Coprocessor's start up and vectors (its units), the program's units, BaseLib and
//Libc65, compiled as a coprocessor program (CCPP65Builder::SetCoprocessor), with the maths tables or not, into a
//CAsm65Coprocessor.
//A name nothing defines is an error naming the unit that wants it (no stubs), as a coprocessor has no kernal to call.
//GetFlat is the program as its coprocessor's memory holds it before it starts, from address 0 to the end of its data.
class CHCP65CoprocessorBuilder
{
protected:
	CCPP65Builder		mcBuilder;
	CAsm65Coprocessor	mcCoprocessor;
	CArrayUint8			macFlat;
	CChars				mszErrors;

public:
	void			Init(void);
	void			Kill(void);

	bool			Build(const char* szCommonLibraries, const char* szHCP65Libraries, const char* szProjectFile, bool bMathTables = false);

	bool			Write(const char* szFilename);
	uint8*			GetProgram(void) const;
	size			GetProgramSize(void) const;
	uint8*			GetFlat(void) const;
	size			GetFlatSize(void) const;
	bool			GetSymbol(const char* szName, int64* piValue);
	const char*		GetErrors(void) const;

protected:
	void			MakeFlat(void);
};


#endif // __HCP65_COPROCESSOR_BUILDER_H__
