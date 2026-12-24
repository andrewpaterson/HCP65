#include <stdlib.h>
#include <string.h>
#include "BaseLib/FileUtil.h"
#include "BaseLib/FatImageFile.h"
#include "BaseLib/FatVolume.h"
#include "BaseLib/DiskFile.h"
#include "BaseLib/ImageFileDrive.h"
#include "BaseLib/ArrayChars.h"
#include "../../../../CommonLibraries/Tests/TestBaseLib/TestBaseLib/CodabaseFormat.h"
#include "TestLib/Assert.h"
#include "TestLib/AssertFile.h"
#include "TestHCP65Kernal.h"


#define TEST_HCP65_CODABASE_CARD_IMAGE	TestKernalOutput("CodabaseCard.img")
#define TEST_HCP65_CODABASE_MACHINE		TEST_HCP65_MACHINES _FS_ "Codabase.xml"
#define TEST_HCP65_CODABASE_PROGRAM		"Programs" _FS_ "CodabaseTest" _FS_ "CodabaseTest.vcxproj"
#define TEST_HCP65_CODABASE_PATH		"\\CODATEST\\CODATEST.EXE"	//In a folder: its current directory is /CODATEST.
#define TEST_HCP65_CODABASE_HEAP		0x100000
#define TEST_HCP65_CODABASE_INPUT		TEST_HCP65_COMMON _FS_ ".." _FS_ "Tests" _FS_ "TestBaseLib" _FS_ "TestBaseLib" _FS_ "Input" _FS_ "Codabase64"


//////////////////////////////////////////////////////////////////////////
//
// The files in szCardFolder on pcVolume, and in the folders in it, copied
// to szDirectory, which is made.
//
//////////////////////////////////////////////////////////////////////////
static void TestCodabaseGetFolder(CFatVolume* pcVolume, const char* szCardFolder, const char* szDirectory)
{
	SFatFileSystemQuery		sQuery;
	SFatDirectoryEntry*		psEntry;
	EFatCode				eResult;
	CFileUtil				cFileUtil;
	CChars					szCard;
	CChars					szDisk;
	CDiskFile				cFile;
	void*					pvData;
	size					uiSize;

	AssertTrue(cFileUtil.MakeDir(szDirectory));
	sQuery.Init();
	eResult = pcVolume->FindFirstFATEntry(szCardFolder, 0, &psEntry, &sQuery);
	AssertInt(FAT_SUCCESS, eResult);
	while ((eResult == FAT_SUCCESS) && (psEntry->szName[0] != '\0'))
	{
		if ((strcmp((char*)psEntry->szName, ".") != 0) && (strcmp((char*)psEntry->szName, "..") != 0))
		{
			szCard.Init(szCardFolder)->Append("\\")->Append((char*)psEntry->szName);
			szDisk.Init(szDirectory)->Append(_FS_)->Append((char*)psEntry->szName);
			if (psEntry->uiAttributes & FAT_ATTR_DIRECTORY)
			{
				TestCodabaseGetFolder(pcVolume, szCard.Text(), szDisk.Text());
			}
			else if (FatGetFileFromImage(TEST_HCP65_CODABASE_CARD_IMAGE, szCard.Text(), &pvData, &uiSize))
			{
				cFile.Init(szDisk.Text());
				AssertTrue(cFile.Open(EFM_Write_Create));
				AssertTrue((uiSize == 0) || (cFile.Write(pvData, uiSize, 1) == 1));
				cFile.Close();
				cFile.Kill();
				free(pvData);
			}
			else
			{
				AssertString("read", szCard.Text());
			}
			szDisk.Kill();
			szCard.Kill();
		}
		eResult = pcVolume->FindNextFATEntry(&psEntry, &sQuery);
	}
	sQuery.Kill(pcVolume->GetSectorCache());
}


//////////////////////////////////////////////////////////////////////////
//
// The store szName that the program left on the card, copied to
// szDirectory.
//
//////////////////////////////////////////////////////////////////////////
static void TestCodabaseGetStore(const char* szName, const char* szDirectory)
{
	CImageFileDrive	cDrive;
	CFatVolume		cVolume;
	CFileUtil		cFileUtil;
	CChars			szCard;
	bool			bOpen;

	cFileUtil.RemoveDir(szDirectory);
	bOpen = cDrive.Init(TEST_HCP65_CODABASE_CARD_IMAGE);
	AssertTrue(bOpen);
	if (bOpen)
	{
		AssertInt(FAT_SUCCESS, cVolume.Mount(&cDrive));
		szCard.Init("\\CODATEST\\")->Append(szName);
		TestCodabaseGetFolder(&cVolume, szCard.Text(), szDirectory);
		szCard.Kill();
		AssertInt(FAT_SUCCESS, cVolume.Unmount());
	}
	cDrive.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A new copy of the store the 64 bit PC wrote, in Output, with the lock
// file a Codabase makes as it starts.
//
//////////////////////////////////////////////////////////////////////////
static const char* TestCodabaseCopyInput(void)
{
	CFileUtil	cFileUtil;
	const char*	szCopy;
	CChars		szLock;

	szCopy = TestKernalOutput("CodabasePC");
	cFileUtil.RemoveDir(szCopy);
	AssertTrue(cFileUtil.CopyDir(TEST_HCP65_CODABASE_INPUT, szCopy));
	szLock.Init(szCopy)->Append(_FS_ CODABASE_LOCK_FILE);
	AssertTrue(cFileUtil.Touch(szLock.Text()));
	szLock.Kill();
	return szCopy;
}


//////////////////////////////////////////////////////////////////////////
//
// That szActual has the files of szExpected, with the same bytes, and no
// others.
//
//////////////////////////////////////////////////////////////////////////
static void TestCodabaseSame(const char* szExpected, const char* szActual)
{
	CFileUtil	cFileUtil;
	CArrayChars	aszExpected;
	CArrayChars	aszActual;
	CChars		szFile;
	size		i;

	aszExpected.Init();
	aszActual.Init();
	cFileUtil.FindAllFiles(szExpected, &aszExpected, true);
	cFileUtil.FindAllFiles(szActual, &aszActual, true);
	AssertTrue(aszExpected.NumElements() > 0);
	AssertSize(aszExpected.NumElements(), aszActual.NumElements());
	for (i = 0; i < aszExpected.NumElements(); i++)
	{
		szFile.Init(szActual)->Append(strstr(aszExpected.GetText(i), szExpected) + strlen(szExpected));
		AssertFile(aszExpected.GetText(i), szFile.Text());
		szFile.Kill();
	}
	aszActual.Kill();
	aszExpected.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// A Codabase's files are the same on the HCP65 and the PC.  TestBaseLib's
// store Input/Codabase64, which a 64 bit PC wrote, is put on the card
// twice, and Programs/CodabaseTest, run as \CODATEST\CODATEST.EXE on the
// Large machine, opens both, reads every record, changes them, opens them
// again and reads the changes, one of them with caches too small to hold
// it.  It writes the store anew as well.  The PC then reads all three off
// the card: it finds the changes in the two, the one nothing was evicted
// from is byte for byte what the same changes make here, and the new one
// is Input/Codabase64.
//
//////////////////////////////////////////////////////////////////////////
void TestHCP65KernalCodabase(STestKernal* psKernal)
{
	STestKernalStatus	sStatus;
	uint64				uiStarted;
	CFatImage			cImage;
	CCodabase*			pcCodabase;
	bool				bResult;
	size				i;
	CChars				szDirectory;
	const char*			szPC;
	const char*			aszChanged[] = { "Changed", "Evicted" };

	bResult = TestKernalCopyBlankCard(TEST_HCP65_CODABASE_CARD_IMAGE) &&
			  TestKernalPutExe(TEST_HCP65_CODABASE_CARD_IMAGE, TEST_HCP65_CODABASE_PATH, TEST_HCP65_CODABASE_PROGRAM, NULL, TEST_HCP65_CODABASE_HEAP, false);
	AssertTrue(bResult);
	if (!bResult)
	{
		return;
	}
	cImage.Init();
	bResult = cImage.Open(TEST_HCP65_CODABASE_CARD_IMAGE) &&
			  cImage.PutDiskFolder("\\CODATEST\\Changed", TEST_HCP65_CODABASE_INPUT) &&
			  cImage.PutDiskFolder("\\CODATEST\\Evicted", TEST_HCP65_CODABASE_INPUT) &&
			  cImage.Save(TEST_HCP65_CODABASE_CARD_IMAGE);
	cImage.Close();
	cImage.Kill();
	AssertTrue(bResult);
	if (!bResult)
	{
		return;
	}

	bResult = TestKernalBootLarge(psKernal, TEST_HCP65_CODABASE_PATH, &uiStarted, &sStatus, TEST_HCP65_CODABASE_CARD_IMAGE, TEST_HCP65_CODABASE_MACHINE, true);
	AssertTrue(bResult);
	if (!bResult)
	{
		return;
	}
	AssertInt(TEST_KERNAL_STATE_BOOT_EXITED, sStatus.uiState);
	AssertInt(TEST_KERNAL_PROCESS_EXITED, sStatus.uiBootResult);
	AssertInt(0, sStatus.uiExitCode);
	if (sStatus.uiExitCode != 0)
	{
		return;
	}

	for (i = 0; i < 2; i++)
	{
		szDirectory.Init(TestKernalOutput("Codabase"))->Append(aszChanged[i]);
		TestCodabaseGetStore(aszChanged[i], szDirectory.Text());
		if (i == 0)
		{
			szPC = TestCodabaseCopyInput();
			AssertInt(0, ChangeCodabaseFormat(szPC, false, IWT_No));
			TestCodabaseSame(szPC, szDirectory.Text());
		}
		pcCodabase = OpenCodabaseFormat(szDirectory.Text(), false, IWT_No);
		AssertNotNull(pcCodabase);
		if (pcCodabase != NULL)
		{
			AssertInt(0, CheckCodabaseFormatChanged(pcCodabase));
			SafeKill(pcCodabase);
		}
		szDirectory.Kill();
	}

	TestCodabaseGetStore("Written", TestKernalOutput("CodabaseWritten"));
	TestCodabaseSame(TestCodabaseCopyInput(), TestKernalOutput("CodabaseWritten"));
}
