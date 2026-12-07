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
#ifndef __ASM65_PROFILE_RECORDER_H__
#define __ASM65_PROFILE_RECORDER_H__
#include "BaseLib/ArrayChars.h"
#include "Asm65LineTable.h"
#include "Asm65ProfileCounter.h"


class CAsm65Profile;


//One run of a linked program, counted into a profile (CAsm65Profile).  Given the linker's map and the program's line
//table at Init, it knows the program as a counter (CAsm65ProfileCounter) is told it (GetProgram: its functions, by
//index, and its lines).  It counts a run itself, fed an instruction at a time by whatever runs it (Count, then Record:
//CAsm65Profile::Run's own core), or is given what an emulator counted where the program ran (AddCounts), and adds it
//to the profile by label, file and line.
class CAsm65ProfileRecorder
{
protected:
	CAsm65Profile*			mpcProfile;
	CAsm65LineTable*		mpcLines;
	CAsm65ProfileProgram	mcProgram;
	CArrayChars				maszLabels;		//Per function in mcProgram.
	CAsm65ProfileCounts		mcCounts;
	CAsm65ProfileCounter	mcCounter;
	bool					mbCounting;

public:
	void					Init(CAsm65Profile* pcProfile, const char* szMap, CAsm65LineTable* pcLines, const char* szRegisterLetters);
	void					Kill(void);

	CAsm65ProfileProgram*	GetProgram(void);
	const char*				GetLabel(size uiFunction);

	void					Count(void);
	void					Record(SAsm65ProfileStep* psStep);
	void					End(void);

	bool					AddCounts(CAsm65ProfileCounts* pcCounts);
};


#endif // __ASM65_PROFILE_RECORDER_H__

