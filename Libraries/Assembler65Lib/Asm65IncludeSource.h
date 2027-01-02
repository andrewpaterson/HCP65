/** ---------------- COPYRIGHT NOTICE, DISCLAIMER, and LICENSE ------------- **

Copyright (c) 2026 Andrew Paterson

This file is part of The Codaphela Project: Codaphela Assembler65Lib

Codaphela Assembler65Lib is free software: you can redistribute it and/or modify
it under the terms of the GNU Lesser General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Codaphela Assembler65Lib is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Lesser General Public License for more details.

You should have received a copy of the GNU Lesser General Public License
along with Codaphela Assembler65Lib.  If not, see <http://www.gnu.org/licenses/>.

** ------------------------------------------------------------------------ **/
#ifndef __ASM65_INCLUDE_SOURCE_H__
#define __ASM65_INCLUDE_SOURCE_H__
#include "BaseLib/Chars.h"
#include "AssemblerLib/AsmFileSource.h"


#define ASM65_MAX_INCLUDE_DEPTH		8


//A source with .include "file" lines replaced by the file's lines (an included file may include others).  A file
//name is relative to the directory given, like .inchex's.  A .include line whose file can't be read is passed on, for
//the assembler to report.
//
//GetFile and GetLine say where the line NextLine last gave is: the source's own name (SetName) and line, or an
//included file's path and its line.
class CAsm65IncludeSource : public CAsmSource
{
protected:
	CAsmSource*		mpcSource;
	CChars				mszDirectory;
	CChars				mszName;
	CAsmFileSource		macSources[ASM65_MAX_INCLUDE_DEPTH];
	CChars				maszPaths[ASM65_MAX_INCLUDE_DEPTH];
	uint32				mauiLines[ASM65_MAX_INCLUDE_DEPTH + 1];	//The lines read at each depth, the source's first.
	size				muiDepth;
	bool				mbWhole;	//False once an included file wasn't read whole.

public:
	void			Init(CAsmSource* pcSource, const char* szDirectory);
	void			Kill(void);

	void			SetName(const char* szName);
	void			Rewind(void) override;
	const char*		NextLine(void) override;
	bool			IsWhole(void) const override;
	const char*		GetFile(void) const;
	uint32			GetLine(void) const;

protected:
	bool			Include(const char* szLine);
	void			Pop(void);
};


#endif // __ASM65_INCLUDE_SOURCE_H__
