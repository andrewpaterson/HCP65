#include <string.h>
#include "HCP65ProgramBuild.h"
#include "HCP65CoprocessorBuilder.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBuilder::Init(void)
{
	mcBuilder.Init();
	mcCoprocessor.Init("", HCP65_COPROCESSOR_ENTRY_SYMBOL, HCP65_COPROCESSOR_LIMIT);
	macFlat.Init();
	mszErrors.Init();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBuilder::Kill(void)
{
	mszErrors.Kill();
	macFlat.Kill();
	mcCoprocessor.Kill();
	mcBuilder.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// szProjectFile is the program's Visual Studio project (HCP65/Coprocessor's units
// and its own, in link order).  bMathTables as its MathTables: a program
// built with them lists HCP65/Coprocessor's CoprocMathTables.asm.
//
//////////////////////////////////////////////////////////////////////////
bool CHCP65CoprocessorBuilder::Build(const char* szCommonLibraries, const char* szHCP65Libraries, const char* szProjectFile, bool bMathTables)
{
	bool	bResult;

	mcBuilder.SetCoprocessor(true);
	mcBuilder.SetMathTables(bMathTables);
	bResult = HCP65AddProgram(&mcBuilder, szCommonLibraries, szHCP65Libraries, szProjectFile, NULL, NULL);
	mcBuilder.SetLimit(mcCoprocessor.GetLimit());
	mcBuilder.SetStubMissing(false);
	mcBuilder.GetLinker()->KeepSymbol(HCP65_COPROCESSOR_ENTRY_SYMBOL);
	bResult &= mcBuilder.Link();
	mszErrors.Append(mcBuilder.GetErrors());
	if (!bResult)
	{
		return false;
	}
	if (!mcCoprocessor.Make(mcBuilder.GetOutput(), mcBuilder.GetLinker(), &mszErrors))
	{
		return false;
	}
	MakeFlat();
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The linked segments at their addresses from 0, the gaps (and the bss
// after them) zero.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65CoprocessorBuilder::MakeFlat(void)
{
	CAsm65Output*	pcOutput;
	SAsm65Segment*	psSegment;
	size			uiEnd;
	size			i;

	pcOutput = mcBuilder.GetOutput();
	uiEnd = 0;
	for (i = 0; i < pcOutput->NumSegments(); i++)
	{
		psSegment = pcOutput->GetSegment(i);
		if (psSegment->uiAddress + psSegment->cBytes.NumElements() > uiEnd)
		{
			uiEnd = psSegment->uiAddress + psSegment->cBytes.NumElements();
		}
	}
	macFlat.Kill();
	macFlat.Init();
	macFlat.Resize(uiEnd);
	memset(macFlat.GetData(), 0, uiEnd);
	for (i = 0; i < pcOutput->NumSegments(); i++)
	{
		psSegment = pcOutput->GetSegment(i);
		memcpy(macFlat.GetData() + psSegment->uiAddress, psSegment->cBytes.GetData(), psSegment->cBytes.NumElements());
	}
}


bool CHCP65CoprocessorBuilder::Write(const char* szFilename) { return mcCoprocessor.Write(szFilename); }
uint8* CHCP65CoprocessorBuilder::GetProgram(void) const { return mcCoprocessor.GetBytes(); }
size CHCP65CoprocessorBuilder::GetProgramSize(void) const { return mcCoprocessor.GetSize(); }
uint8* CHCP65CoprocessorBuilder::GetFlat(void) const { return macFlat.GetData(); }
size CHCP65CoprocessorBuilder::GetFlatSize(void) const { return macFlat.NumElements(); }
bool CHCP65CoprocessorBuilder::GetSymbol(const char* szName, int64* piValue) { return mcBuilder.GetLinker()->GetSymbol(szName, piValue); }
const char* CHCP65CoprocessorBuilder::GetErrors(void) const { return mszErrors.Text(); }
