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
#ifndef __ASM_W65C816_ASSEMBLER_H__
#define __ASM_W65C816_ASSEMBLER_H__
#include "Asm65BaseAssembler.h"


#define ASM_W65C816_MAX_BYTES		5
#define ASM_W65C816_MAX_RELOCATIONS	2
#define ASM_W65C816_WIDTH_UNKNOWN	0


//How an instruction's operand is addressed: the W65C816S's addressing modes as written
//in AssemblerW65C816Syntax.txt.
enum EAsmW65C816Mode
{
	AW65C816M_Implied,
	AW65C816M_Accumulator,			//asl A
	AW65C816M_ImmediateM,			//lda 5: 8 or 16 bits by m
	AW65C816M_ImmediateX,			//ldx 5: 8 or 16 bits by x
	AW65C816M_Immediate8,			//rep, sep, brk, cop and wdm
	AW65C816M_Immediate16,			//pea
	AW65C816M_Absolute,				//[value]
	AW65C816M_AbsoluteX,			//[value + X]
	AW65C816M_AbsoluteY,			//[value + Y]
	AW65C816M_Long,					//[value]:24
	AW65C816M_LongX,				//[value + X]:24
	AW65C816M_Direct,				//[D + value]
	AW65C816M_DirectX,				//[D + value + X]
	AW65C816M_DirectY,				//[D + value + Y]
	AW65C816M_DirectIndirect,		//[[D + value]]
	AW65C816M_DirectIndirectX,		//[[D + value + X]]
	AW65C816M_DirectIndirectY,		//[[D + value] + Y]
	AW65C816M_DirectIndirectLong,	//[[D + value]:24]
	AW65C816M_DirectIndirectLongY,	//[[D + value]:24 + Y]
	AW65C816M_Stack,				//[S + value]
	AW65C816M_StackIndirectY,		//[[S + value] + Y]
	AW65C816M_Relative,				//bra Label
	AW65C816M_RelativeLong,			//brl Label, per Label
	AW65C816M_JumpAbsolute,			//jmp Label, jsr Label
	AW65C816M_JumpLong,				//jml Label, jsl Label
	AW65C816M_JumpIndirect,			//jmp [Vector]
	AW65C816M_JumpIndirectX,		//jmp [Table + X], jsr [Table + X]
	AW65C816M_JumpIndirectLong,		//jml [Vector]:24
	AW65C816M_BlockMove,			//mvn Source >> 16, Destination >> 16
	AW65C816M_NumModes,
};


enum EAsmW65C816Base
{
	AW65C816B_Value,
	AW65C816B_Direct,
	AW65C816B_Stack,
};


//An operand as written: A, a value or memory in square brackets.
struct SAsmW65C816Operand
{
	bool			bAccumulator;
	bool			bMemory;
	SAsm65Value		sValue;
	uint8			uiValueBits;		//A :8, :16 or :24 suffix on a value, else 0.
	uint8			eBase;				//EAsmW65C816Base inside the (inner) brackets.
	bool			bPointer;			//[[...]]: the address is read from memory.
	bool			bLongPointer;		//[[...]:24 ...]
	char			cInnerIndex;		//X inside the inner brackets, or 0.
	char			cIndex;				//X or Y after the inner brackets (or with no pointer), or 0.
	bool			bLong;				//[...]:24
	SAsm65Token*	psToken;
};


//A field the linker fills in: uiBytes at byte uiOffset of the instruction.
struct SAsmW65C816Relocation
{
	SAsm65Value		sValue;
	uint8			uiOffset;
	uint8			uiBytes;
	bool			bSigned;
	bool			bRelative;
	SAsm65Token*	psToken;
};


struct SAsmW65C816Instruction
{
	uint8				auiBytes[ASM_W65C816_MAX_BYTES];
	uint8				uiBytes;
	SAsmW65C816Relocation	asRelocations[ASM_W65C816_MAX_RELOCATIONS];
	uint8				uiRelocations;
};


//Assembles W65C816S source text (see AssemblerW65C816Syntax.txt).  The passes, labels,
//expressions, directives, sections and objects are CAsm65BaseAssembler's; the instructions,
//operands and the tracking of the m and x widths are its own.
class CAsmW65C816Assembler : public CAsm65BaseAssembler
{
protected:
	uint8	muiWidthA;		//8, 16 or ASM_W65C816_WIDTH_UNKNOWN.
	uint8	muiWidthX;
	bool	mbRelax;		//.relax: a branch to a label too far away becomes a branch round a brl.

public:
	void			Init(void) override;

	static void		IndexMnemonics(void);

protected:
	bool			Instruction(SAsm65Token* psMnemonic) override;
	bool			IsRegisterName(SAsm65Token* psToken) override;
	EAsm65DebugProcessor	DebugProcessor(void) override;
	uint32			InstructionAlignment(void) override;
	bool			ProcessorDirective(SAsm65Token* psDirective, bool* pbResult) override;
	void			SectionStarted(void) override;

	//AsmW65C816Assembler.cpp: operands, widths and writing instructions.
	bool			OperandW65C816(SAsmW65C816Operand* psOperand);
	bool			InnerW65C816(SAsmW65C816Operand* psOperand);
	bool			IndexW65C816(char* pcIndex, bool bAllowY);
	bool			CloseW65C816(SAsm65Token* psToken, const char* szError, bool* pbLong);
	bool			BitsW65C816(uint8* puiBits, bool bAllow24);
	bool			WidthRegister(bool* pbA, bool* pbX, const char* szExpected);
	bool			Width(void);
	bool			StatusBits(uint8* puiBits);
	void			ChangeWidths(bool bSet, uint8 uiBits);
	void			EmitW65C816(SAsmW65C816Instruction* psInstruction);
	void			AddByte(SAsmW65C816Instruction* psInstruction, uint8 uiByte);
	bool			AddField(SAsmW65C816Instruction* psInstruction, SAsm65Value* psValue, uint8 uiBytes, bool bSigned, uint8 uiForm, SAsm65Token* psToken);
	bool			AddRelative(SAsmW65C816Instruction* psInstruction, SAsm65Value* psValue, uint8 uiBytes, uint8 uiLength, SAsm65Token* psToken);

	//AsmW65C816Instructions.cpp: choosing the opcode and writing its operand.
	bool			ChooseMode(int iMnemonic, SAsmW65C816Operand* psOperand, SAsm65Token* psMnemonic, uint8* puiMode);
	bool			IsLongBranch(SAsm65Value* psTarget);
	bool			AbsoluteOrLong(int iMnemonic, SAsmW65C816Operand* psOperand, uint8 uiAbsolute, uint8 uiLong, uint8* puiMode);
	bool			Encode(int iMnemonic, uint8 uiMode, SAsmW65C816Operand* psOperand, SAsmW65C816Operand* psSecond, SAsm65Token* psMnemonic);
	bool			Immediate(SAsmW65C816Instruction* psInstruction, SAsmW65C816Operand* psOperand, uint8 uiWidth, const char* szRegister);
	bool			DirectOffset(SAsmW65C816Instruction* psInstruction, SAsmW65C816Operand* psOperand);
};


//The opcode table, for tests: the mnemonic and EAsmW65C816Mode of each opcode.
const char*	AsmW65C816Mnemonic(uint8 uiOpcode, uint8* puiMode);


#endif // __ASM_W65C816_ASSEMBLER_H__

