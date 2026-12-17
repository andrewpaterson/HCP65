#include <ctype.h>
#include <string.h>
#include "BaseLib/Chars.h"
#include "Assembler65Lib/AsmW65C816Disassembler.h"
#include "Assembler65Lib/AsmW65C816Opcodes.h"
#include "EmulatorDebugLib/FlatW65C816DebugTarget.h"
#include "EmulatorDebugLib/W65C816DebugDecoder.h"
#include "TestLib/Assert.h"


#define TEST_DECODER_MEMORY		0x20000
#define TEST_DECODER_AT			0x1FFF0


//////////////////////////////////////////////////////////////////////////
//
// Every opcode with the immediates' widths 8 and 16 bits: its length, what
// it does to the flow, where it goes and its name are as the assembler's
// disassembler, which has a table of its own, says.
//
//////////////////////////////////////////////////////////////////////////
void TestW65C816DebugDecoderAgrees(void)
{
	CFlatW65C816DebugTarget	cTarget;
	CW65C816DebugDecoder	cDecoder;
	SAsmW65C816Widths		sWidths;
	SDebugInstruction		sInstruction;
	CChars					szExpected;
	uint8					auiBytes[4] = { 0, 0x34, 0x92, 0x01 };
	uint32					uiTarget;
	bool					bTarget;
	int						iWidth;
	int						iOpcode;
	int						i;

	cTarget.Init(TEST_DECODER_MEMORY);
	cDecoder.Init();
	cTarget.SetDecoder(&cDecoder);
	for (iWidth = 0; iWidth < 4; iWidth++)
	{
		cTarget.GetMPU()->TestSetP((uint8)(iWidth << 4), false);
		for (iOpcode = 0; iOpcode < 256; iOpcode++)
		{
			auiBytes[0] = (uint8)iOpcode;
			cTarget.PokeMemory(TEST_DECODER_AT, auiBytes, 4);
			sWidths.bIndex8 = (iWidth & 1) != 0;
			sWidths.bMemory8 = (iWidth & 2) != 0;
			szExpected.Init();
			AssertSize(1, DecodeDebugInstructions(&cTarget, TEST_DECODER_AT, 1, &sInstruction));
			AssertSize(AsmW65C816Disassemble(TEST_DECODER_AT, auiBytes, 4, &sWidths, &szExpected), sInstruction.uiLength);
			for (i = 0; i < 3; i++)
			{
				sInstruction.szText[i] = (char)tolower(sInstruction.szText[i]);
			}
			AssertTrue(strncmp(szExpected.Text(), sInstruction.szText, 3) == 0);
			AssertInt((int)AsmW65C816Flow(auiBytes[0]), sInstruction.uiKind);
			bTarget = AsmW65C816FlowTarget(TEST_DECODER_AT, auiBytes, &uiTarget);
			AssertBool(bTarget, sInstruction.uiHasTarget != 0);
			if (bTarget)
			{
				AssertIntHex(uiTarget, sInstruction.uiTarget);
			}
			szExpected.Kill();
		}
	}
	cDecoder.Kill();
	cTarget.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The text of each addressing mode, and the widths REP and SEP leave.
//
//////////////////////////////////////////////////////////////////////////
void TestW65C816DebugDecoderText(void)
{
	static const struct { uint8 auiBytes[4]; const char* szText; } asTests[] =
	{
		{ { 0xEA }, "NOP" },					{ { 0x0A }, "ASL A" },					{ { 0x1A }, "INC A" },
		{ { 0xA9, 0x12 }, "LDA #$12" },			{ { 0xC2, 0x30 }, "REP #$30" },			{ { 0xA9, 0x34, 0x12 }, "LDA #$1234" },
		{ { 0xA2, 0x34, 0x12 }, "LDX #$1234" },	{ { 0xE2, 0x10 }, "SEP #$10" },			{ { 0xA0, 0x12 }, "LDY #$12" },
		{ { 0xC9, 0x01, 0x00 }, "CMP #$0001" },	{ { 0xAD, 0x34, 0x12 }, "LDA $1234" },	{ { 0xBD, 0x34, 0x12 }, "LDA $1234,X" },
		{ { 0xB9, 0x34, 0x12 }, "LDA $1234,Y" },	{ { 0xAF, 0x05, 0x00, 0x38 }, "LDA $380005" },	{ { 0x9F, 0, 0, 0x20 }, "STA $200000,X" },
		{ { 0xA5, 0x12 }, "LDA $12" },			{ { 0xB5, 0x12 }, "LDA $12,X" },		{ { 0xB6, 0x12 }, "LDX $12,Y" },
		{ { 0xB2, 0x12 }, "LDA ($12)" },		{ { 0xA7, 0x12 }, "LDA [$12]" },		{ { 0xA1, 0x12 }, "LDA ($12,X)" },
		{ { 0xB1, 0x12 }, "LDA ($12),Y" },		{ { 0xB7, 0x12 }, "LDA [$12],Y" },		{ { 0xA3, 0x01 }, "LDA $01,S" },
		{ { 0xB3, 0x01 }, "LDA ($01,S),Y" },	{ { 0x6C, 0x34, 0x12 }, "JMP ($1234)" },	{ { 0x7C, 0x34, 0x12 }, "JMP ($1234,X)" },
		{ { 0xFC, 0x34, 0x12 }, "JSR ($1234,X)" },	{ { 0xF4, 0x34, 0x12 }, "PEA $1234" },	{ { 0xD4, 0x12 }, "PEI ($12)" },
		{ { 0x54, 0x01, 0x02 }, "MVN $02,$01" },	{ { 0x00, 0x12 }, "BRK $12" },		{ { 0x42, 0x12 }, "WDM $12" },
		{ { 0xD0, 0xFE }, "BNE $004E" },		{ { 0x82, 0xFD, 0xFF }, "BRL $0050" },	{ { 0x62, 0, 0 }, "PER $0056" },
	};
	CFlatW65C816DebugTarget	cTarget;
	CW65C816DebugDecoder	cDecoder;
	SDebugInstruction		asInstructions[36];
	uint32					uiAddress;
	size					i;

	cTarget.Init(TEST_DECODER_MEMORY);
	cDecoder.Init();
	cTarget.SetDecoder(&cDecoder);
	cTarget.GetMPU()->TestSetP(0x30, false);
	uiAddress = 0;
	for (i = 0; i < 36; i++)
	{
		cTarget.PokeMemory(uiAddress, (void*)asTests[i].auiBytes, 4);
		DecodeDebugInstructions(&cTarget, 0, i + 1, asInstructions);
		AssertString(asTests[i].szText, asInstructions[i].szText);
		uiAddress += asInstructions[i].uiLength;
	}

	//In emulation mode REP can't make them 16 bits.
	cTarget.GetMPU()->TestSetP(0x30, true);
	cTarget.PokeMemory(0, (void*)"\xC2\x30\xA9\x12", 4);
	DecodeDebugInstructions(&cTarget, 0, 2, asInstructions);
	AssertString("LDA #$12", asInstructions[1].szText);

	//An instruction that goes past the end of memory isn't there.
	cTarget.PokeMemory(TEST_DECODER_MEMORY - 3, (void*)"\xEA\xAD\x00", 3);
	AssertSize(1, DecodeDebugInstructions(&cTarget, TEST_DECODER_MEMORY - 3, 5, asInstructions));
	cDecoder.Kill();
	cTarget.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void TestW65C816DebugDecoder(void)
{
	BeginTests();

	TestW65C816DebugDecoderAgrees();
	TestW65C816DebugDecoderText();

	TestStatistics();
}
