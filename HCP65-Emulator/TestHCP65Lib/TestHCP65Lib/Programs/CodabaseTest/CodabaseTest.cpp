//codatest.exe, TestHCP65KernalCodabase's program: BaseLib's Codabase on the SD card's FAT.  It opens the stores the test
//copied onto the card, which a 64 bit PC wrote, reads and changes them, and writes one of its own, for the test to read
//off the card and open on the PC.  What it checks is TestBaseLib's CodabaseFormat.cpp, as the PC's tests do.
//
//It is run as \CODATEST\CODATEST.EXE, so its current directory is /CODATEST.  It exits with 0, or with the step that
//failed times 1000 and the line of the check in CodabaseFormat.cpp (0 if the store didn't open).
#include "BaseLib/GlobalMemory.h"
#include "../../../../../../CommonLibraries/Tests/TestBaseLib/TestBaseLib/CodabaseFormat.h"


#define STEP(n, iLine)	{ int iFailed = (iLine); if (iFailed != 0) { return (n) * 1000 + iFailed; } }


//////////////////////////////////////////////////////////////////////////
//
// The store opened, refused to a second Codabase, read, changed, and read
// again.  Steps iStep to iStep + 4, and 12 for the second Codabase.
//
//////////////////////////////////////////////////////////////////////////
static int TestStore(const char* szDirectory, bool bSmallCaches, int iStep)
{
	CCodabase*	pcCodabase;
	int			iLine;

	pcCodabase = OpenCodabaseFormat(szDirectory, bSmallCaches, IWT_No);
	if (pcCodabase == NULL)
	{
		return iStep * 1000;
	}
	if (OpenCodabaseFormat(szDirectory, true, IWT_No) != NULL)
	{
		return 12 * 1000;
	}
	iLine = CheckCodabaseFormat(pcCodabase);
	SafeKill(pcCodabase);
	STEP(iStep + 1, iLine);

	STEP(iStep + 2, ChangeCodabaseFormat(szDirectory, bSmallCaches, IWT_No));

	pcCodabase = OpenCodabaseFormat(szDirectory, bSmallCaches, IWT_No);
	if (pcCodabase == NULL)
	{
		return (iStep + 3) * 1000;
	}
	iLine = CheckCodabaseFormatChanged(pcCodabase);
	SafeKill(pcCodabase);
	STEP(iStep + 4, iLine);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	int		iFailed;

	iFailed = TestStore("Changed", false, 1);
	if (iFailed == 0)
	{
		iFailed = TestStore("Evicted", true, 6);
	}
	if (iFailed == 0)
	{
		STEP(11, WriteCodabaseFormat("Written"));
	}
	return iFailed;
}
