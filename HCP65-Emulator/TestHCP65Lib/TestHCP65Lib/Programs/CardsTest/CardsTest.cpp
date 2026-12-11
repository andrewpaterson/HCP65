//cards.exe, TestHCP65KernalCards's program: every SD card a volume (Kernal/SeldomCodePlan.txt E), through UserLib's
//calls.  Cards.xml's machine boots from the card in socket 0 of its first SD Card Board; socket 1 has a card with
//\DATA.TXT, socket 2 none, socket 3 a card without a volume, and socket 1 of its second board an empty card.  The
//system card's root has a directory SD1 too, which the card hides.  It checks itself, says so on the console, and
//exits with the line of the first check that failed (0 if none did); it leaves \DIR\KEPT.TXT on the second board's
//card for the test to read off it.
#include <stdio.h>
#include <string.h>
#include "HCP65User.h"


#define CHECK(b)			do { if (!(b)) { printf("cards.exe: check on line %d failed\n", __LINE__); return __LINE__; } } while (0)
#define CARDS_DATA			"On card 1\n"
#define CARDS_WRITTEN		"Written\n"


//How many times the root lists szName, each a directory.
static int RootLists(const char* szName)
{
	SKernalDirectoryEntry	sEntry;
	uint16					i;
	int						iCount;

	iCount = 0;
	for (i = 0; KernalDirectoryEntry("\\", i, &sEntry) == KERNAL_RESULT_SUCCESS; i++)
	{
		if ((strcmp(sEntry.szName, szName) == 0) && (sEntry.uiAttributes & KERNAL_FILE_DIRECTORY))
		{
			iCount++;
		}
	}
	return iCount;
}


static int TestCards(void)
{
	SKernalDirectoryEntry	sEntry;
	char					szText[16];
	uint16					uiHandle;
	uint16					uiFound;
	uint32					uiSize;
	uint32					uiDone;

	//The root lists the cards that came up after its own entries, without mounting them (the system card's SD1 hidden
	//by the card): socket 1, the second board's socket 1 and socket 3, whose card has no volume, until a path into it
	//finds none; not the empty socket or the system card's own socket.
	CHECK(RootLists("SD1") == 1);
	CHECK(RootLists("SD1.1") == 1);
	CHECK(RootLists("SD0") == 0);
	CHECK(RootLists("SD2") == 0);
	CHECK(RootLists("SD3") == 1);
	CHECK(RootLists("OS") == 1);
	CHECK(KernalFileSize("\\SD3\\NONE.TXT") == KERNAL_FILE_NOT_FOUND);
	CHECK(RootLists("SD3") == 0);
	CHECK(RootLists("SD1") == 1);

	//A card's file by path and by handle, in any case; the system card's \SD1\HIDDEN.TXT is hidden.
	CHECK(KernalFileSize("\\SD1\\DATA.TXT") == strlen(CARDS_DATA));
	CHECK(KernalFileSize("\\SD1\\HIDDEN.TXT") == KERNAL_FILE_NOT_FOUND);
	CHECK(KernalFileOpen("\\sd1\\data.txt", KERNAL_FILE_READ, &uiHandle) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileReadHandle(uiHandle, szText, sizeof(szText), &uiDone) == KERNAL_RESULT_SUCCESS);
	CHECK((uiDone == strlen(CARDS_DATA)) && (memcmp(szText, CARDS_DATA, uiDone) == 0));

	//Not unmounted or formatted while a file on it is open; the system card is never formatted, nor a socket with no card.
	CHECK(KernalUnmount("\\SD1") == KERNAL_RESULT_IN_USE);
	CHECK(KernalFormat("\\SD1", "GONE") == KERNAL_RESULT_IN_USE);
	CHECK(KernalFormat("\\", NULL) == KERNAL_RESULT_NOT_FOUND);
	CHECK(KernalFormat("\\SD0", NULL) == KERNAL_RESULT_NOT_FOUND);
	CHECK(KernalFormat("\\SD2", NULL) == KERNAL_RESULT_NOT_FOUND);
	CHECK(KernalFormat("\\SD1", "TWELVE CHARS") == KERNAL_RESULT_BAD_FILE);
	CHECK(KernalFileClose(uiHandle) == KERNAL_RESULT_SUCCESS);

	//The second board's card written: a directory, and a file in it by handle, renamed on the card but not to another.
	CHECK(KernalMakeDirectory("\\SD1.1\\DIR") == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileOpen("\\SD1.1\\DIR\\NEW.TXT", KERNAL_FILE_WRITE | KERNAL_FILE_CREATE | KERNAL_FILE_TRUNCATE, &uiHandle) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileWriteHandle(uiHandle, CARDS_WRITTEN, strlen(CARDS_WRITTEN), &uiDone) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileClose(uiHandle) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileRename("\\SD1.1\\DIR\\NEW.TXT", "\\SD1.1\\DIR\\KEPT.TXT") == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileRename("\\SD1.1\\DIR\\KEPT.TXT", "\\KEPT.TXT") == KERNAL_RESULT_BAD_FILE);
	CHECK(KernalFileSize("\\KEPT.TXT") == KERNAL_FILE_NOT_FOUND);
	CHECK(KernalFileSize("\\SD1.1\\DIR\\KEPT.TXT") == strlen(CARDS_WRITTEN));

	//A card is a directory; a socket without a card, or with one without a volume, is nothing.
	CHECK(KernalFileFind("\\SD1.1", &uiFound, &uiSize) == KERNAL_RESULT_SUCCESS);
	CHECK(uiFound == KERNAL_FIND_DIRECTORY);
	CHECK(KernalFileFind("\\SD2", &uiFound, &uiSize) == KERNAL_RESULT_SUCCESS);
	CHECK(uiFound == KERNAL_FIND_NONE);
	CHECK(KernalDirectoryEntry("\\SD3", 0, &sEntry) == KERNAL_RESULT_NOT_FOUND);
	CHECK(KernalFileSize("\\SD3\\DATA.TXT") == KERNAL_FILE_NOT_FOUND);

	//Only a card can be unmounted: not the system card, nor a socket there isn't.
	CHECK(KernalUnmount("\\") == KERNAL_RESULT_NOT_FOUND);
	CHECK(KernalUnmount("\\SD0") == KERNAL_RESULT_NOT_FOUND);
	CHECK(KernalUnmount("\\SD4") == KERNAL_RESULT_NOT_FOUND);
	CHECK(KernalUnmount("\\SD0.1") == KERNAL_RESULT_NOT_FOUND);
	CHECK(KernalUnmount("\\SD1.1\\DIR") == KERNAL_RESULT_NOT_FOUND);

	//Unmounted, the card isn't listed; a path that reaches it mounts it again.
	CHECK(KernalUnmount("\\SD1.1") == KERNAL_RESULT_SUCCESS);
	CHECK(RootLists("SD1.1") == 0);
	CHECK(KernalFileSize("\\SD1.1\\DIR\\KEPT.TXT") == strlen(CARDS_WRITTEN));
	CHECK(RootLists("SD1.1") == 1);
	CHECK(KernalUnmount("\\SD1.1\\") == KERNAL_RESULT_SUCCESS);
	return 0;
}


int main(void)
{
	int		iLine;

	iLine = TestCards();
	if (iLine == 0)
	{
		printf("cards.exe: every check passed\n");
	}
	return iLine;
}
