#include <string.h>
#include "HCP65User.h"


//\OS\INIT.EXE: the HCP65's start up program, which the kernal runs when the card has no \OS\STARTUP.TXT.  It is built
//without the maths tables (MathTables="false") because it is what loads them, for everything after it.  Then it runs the
//shell, and runs it again each time it exits, so that there is always a command line.  It only exits if the tables
//can't be loaded or there is no shell, with INIT_NO_TABLES or INIT_NO_SHELL plus why.
//
//STARTUP.TXT can name INIT too, with a "run" setting (INIT_RUN_SETTING): then INIT runs that program, with the
//argument after its path, in place of the shell, and exits with its exit code (INIT_NO_RUN plus why if it can't be
//run).  A program that uses the tables starts that way, as a test suite run from the IDE does (HCP65-IDE's
//TestBaseLibOnHCP65Plan.txt T6).
#define INIT_SHELL			"\\OS\\SHELL.EXE"
#define INIT_STARTUP		"\\OS\\STARTUP.TXT"
#define INIT_STARTUP_READ	256			//STARTUP.TXT's bytes read, as the kernal reads (KERNAL_STARTUP_READ).
#define INIT_RUN_SETTING	"run "		//A setting: the program to run, its path then its argument (decimal), if any.
#define INIT_RUN_LENGTH		128			//The longest path it may have.
#define INIT_NO_TABLES		100
#define INIT_NO_SHELL		200
#define INIT_NO_RUN			300


//////////////////////////////////////////////////////////////////////////
//
// szText on the console.
//
//////////////////////////////////////////////////////////////////////////
static void InitWrite(const char* szText)
{
	KernalDeviceWrite(KERNAL_STANDARD_OUTPUT, 0, szText, (uint32)strlen(szText), NULL);
}


//////////////////////////////////////////////////////////////////////////
//
// MULT, and INVERT's upper half, from the SD card into main memory where
// every process has them (HCP65User.h's KERNAL_MATH_*).
//
//////////////////////////////////////////////////////////////////////////
static uint16 InitLoadTables(void)
{
	uint16	uiResult;

	uiResult = KernalFileLoad(KERNAL_MATH_MULT_PATH, (void*)KERNAL_MATH_MULT_ADDRESS, KERNAL_MATH_MULT_SIZE);
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		return uiResult;
	}
	return KernalFileRead(KERNAL_MATH_INVERT_PATH, KERNAL_MATH_INVERT_OFFSET, (void*)KERNAL_MATH_INVERT_ADDRESS, KERNAL_MATH_INVERT_SIZE);
}


//////////////////////////////////////////////////////////////////////////
//
// STARTUP.TXT's "run" setting, a line after its first: the path in szPath
// (which holds INIT_RUN_LENGTH) and the argument after it in
// *puiArgument.  False if there is none (or no STARTUP.TXT).
//
//////////////////////////////////////////////////////////////////////////
static bool InitFindRun(char* szPath, uint16* puiArgument)
{
	char		szText[INIT_STARTUP_READ];
	uint32		uiSize;
	const char*	pc;
	uint16		uiLength;

	uiSize = KernalFileSize(INIT_STARTUP);
	if ((uiSize == KERNAL_FILE_NOT_FOUND) || (uiSize == 0))
	{
		return false;
	}
	if (uiSize > INIT_STARTUP_READ - 1)
	{
		uiSize = INIT_STARTUP_READ - 1;
	}
	if (KernalFileRead(INIT_STARTUP, 0, szText, uiSize) != KERNAL_RESULT_SUCCESS)
	{
		return false;
	}
	szText[uiSize] = '\0';

	//The lines after the first, each without the spaces before it.
	pc = strchr(szText, '\n');
	while (pc)
	{
		pc++;
		while ((*pc == ' ') || (*pc == '\t') || (*pc == '\r'))
		{
			pc++;
		}
		if (strncmp(pc, INIT_RUN_SETTING, strlen(INIT_RUN_SETTING)) == 0)
		{
			pc += strlen(INIT_RUN_SETTING);
			while ((*pc == ' ') || (*pc == '\t'))
			{
				pc++;
			}
			uiLength = 0;
			while ((pc[uiLength] != '\0') && (pc[uiLength] != '\r') && (pc[uiLength] != '\n') && (pc[uiLength] != ' ') && (pc[uiLength] != '\t'))
			{
				uiLength++;
			}
			if ((uiLength == 0) || (uiLength >= INIT_RUN_LENGTH))
			{
				return false;
			}
			memcpy(szPath, pc, uiLength);
			szPath[uiLength] = '\0';
			pc += uiLength;
			while ((*pc == ' ') || (*pc == '\t'))
			{
				pc++;
			}
			*puiArgument = 0;
			while ((*pc >= '0') && (*pc <= '9'))
			{
				*puiArgument = (uint16)(*puiArgument * 10 + (*pc - '0'));
				pc++;
			}
			return true;
		}
		pc = strchr(pc, '\n');
	}
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	uint16	uiResult;
	uint16	uiExitCode;
	char	szRun[INIT_RUN_LENGTH];
	uint16	uiArgument;

	uiResult = InitLoadTables();
	if (uiResult != KERNAL_RESULT_SUCCESS)
	{
		InitWrite("INIT: the maths tables (\\OS\\Math) couldn't be loaded.\n");
		return INIT_NO_TABLES + uiResult;
	}

	if (InitFindRun(szRun, &uiArgument))
	{
		uiExitCode = 0;
		uiResult = KernalExecute(szRun, uiArgument, &uiExitCode);
		if (uiResult != KERNAL_RESULT_EXITED)
		{
			InitWrite("INIT: STARTUP.TXT's run program couldn't be run.\n");
			return INIT_NO_RUN + uiResult;
		}
		return uiExitCode;
	}

	for (;;)
	{
		uiExitCode = 0;
		uiResult = KernalExecute(INIT_SHELL, 0, &uiExitCode);
		if (uiResult != KERNAL_RESULT_EXITED)
		{
			InitWrite("INIT: " INIT_SHELL " couldn't be run.\n");
			return INIT_NO_SHELL + uiResult;
		}
	}
}
