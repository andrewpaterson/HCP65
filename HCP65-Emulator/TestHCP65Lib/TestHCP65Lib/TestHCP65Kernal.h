#ifndef __TEST_HCP65_KERNAL_H__
#define __TEST_HCP65_KERNAL_H__
#include <stdio.h>
#include <string.h>
#include "BaseLib/Chars.h"
#include "BaseLib/ConstructorCall.h"
#include "HCP65Lib/HCP65.h"
#include "HCP65Lib/HCP65Mainboard.h"
#include "HCP65Lib/HCP65MemoryBoard.h"
#include "HCP65Lib/HCP65PS2.h"
#include "HCP65Lib/HCP65PS2Keyboard.h"
#include "HCP65Lib/HCP65Video.h"
#include "HCP65KernalBuilder.h"


class CDebugServer;
class CDebugClient;
class CAsmProfile;
class CHCP65VideoBoard;


//Relative to the test's directory (TestHCP65Lib/TestHCP65Lib), as Visual Studio runs it.
#define TEST_HCP65_COMMON			".." _FS_ ".." _FS_ ".." _FS_ ".." _FS_ "CommonLibraries" _FS_ "Libraries"
#define TEST_HCP65_LIBRARIES		".." _FS_ ".." _FS_ ".." _FS_ "Libraries"
#define TEST_HCP65_KERNAL			".." _FS_ ".." _FS_ ".." _FS_ "Kernal"
#define TEST_HCP65_BOOT				".." _FS_ ".." _FS_ ".." _FS_ "Boot"
#define TEST_HCP65_INPUT			".." _FS_ ".." _FS_ "HCP65Emulator" _FS_ "Input"
#define TEST_HCP65_BLANK_SD_CARD	TEST_HCP65_INPUT _FS_ "SDCard.img"	//Freshly formatted; never written.
//What the kernal tests write goes in Output, or in a part run beside others (TestFiles.h) Output/<the part's label>:
//TestKernalOutput(szName) is that folder's szName (the folder with NULL), kept for the run.
const char* TestKernalOutput(const char* szName);
#define TEST_HCP65_OUTPUT			TestKernalOutput(NULL)
#define TEST_HCP65_BOOT_CARD_IMAGE	TestKernalOutput("BootCard.img")	//TestHCP65KernalBoot's (and ModPlay's, to debug it on).
#define TEST_HCP65_SYSTEM_CARD_IMAGE	TestKernalOutput("SDCard.img")	//The emulator boots this and Boot.rom (HCP65Emulator.h).
#define TEST_HCP65_BOOT_ROM			TestKernalOutput("Boot.rom")
#define TEST_HCP65_OS_FILE			TestKernalOutput("OS.SYS")		//What each card has as \OS\OS.SYS,
#define TEST_HCP65_LATE_FILE		TestKernalOutput(HCP65_LATE_FILE)	//and as \OS\OS2.SYS and \OS\OS3.SYS (written beside it).
#define TEST_HCP65_SELDOM_FILE		TestKernalOutput(HCP65_SELDOM_FILE)
#define TEST_HCP65_STARTUP_PATH		"\\OS\\STARTUP.TXT"
#define TEST_HCP65_USER				".." _FS_ ".." _FS_ ".." _FS_ "User"
#define TEST_HCP65_BOOT_PROGRAM		".." _FS_ ".." _FS_ ".." _FS_ "BootTest" _FS_ "HCP65BootTest.vcxproj"
#define TEST_HCP65_BOOT_PROGRAM_PATH	"\\boottest.exe"
#define TEST_HCP65_SOUND_DRIVER		".." _FS_ ".." _FS_ ".." _FS_ "Drivers" _FS_ "SoundBoard" _FS_ "HCP65SoundBoard.vcxproj"
#define TEST_HCP65_SOUND_DRIVER_PATH	"\\OS\\Drivers\\SOUND.DRV"
#define TEST_HCP65_MODPLAY_PROGRAM	".." _FS_ ".." _FS_ ".." _FS_ "ModPlay" _FS_ "HCP65ModPlay.vcxproj"
#define TEST_HCP65_SONG				TEST_HCP65_INPUT _FS_ "SpaceDebris.mod"
#define TEST_HCP65_MATH_TABLES		TEST_HCP65_LIBRARIES _FS_ "Libc65" _FS_ "MathTables"
#define TEST_HCP65_UART_CARD_IMAGE	TestKernalOutput("UARTCard.img")	//UARTCard.hcp65card's image (HCP65/Cards).
#define TEST_HCP65_UART_PROGRAM		".." _FS_ ".." _FS_ ".." _FS_ "UARTTest" _FS_ "HCP65UARTTest.vcxproj"
#define TEST_HCP65_UART_PROGRAM_PATH	"\\uarttest.exe"
#define TEST_HCP65_UART_DRIVER		".." _FS_ ".." _FS_ ".." _FS_ "Drivers" _FS_ "UARTBoard" _FS_ "HCP65UARTBoard.vcxproj"
#define TEST_HCP65_UART_DRIVER_PATH	"\\OS\\Drivers\\UART.DRV"
#define TEST_HCP65_VIA_CARD_IMAGE	TestKernalOutput("VIACard.img")	//VIACard.hcp65card's image.
#define TEST_HCP65_VIA_PROGRAM		".." _FS_ ".." _FS_ ".." _FS_ "VIATest" _FS_ "HCP65VIATest.vcxproj"
#define TEST_HCP65_VIA_PROGRAM_PATH	"\\viatest.exe"
#define TEST_HCP65_VIA_DRIVER		".." _FS_ ".." _FS_ ".." _FS_ "Drivers" _FS_ "VIABoard" _FS_ "HCP65VIABoard.vcxproj"
#define TEST_HCP65_VIA_DRIVER_PATH	"\\OS\\Drivers\\VIA.DRV"
#define TEST_HCP65_COPROC_CARD_IMAGE	TestKernalOutput("CoprocCard.img")	//TestHCP65KernalCoprocessor's.
#define TEST_HCP65_COPROC_HOST			"Programs" _FS_ "CoprocHost" _FS_ "CoprocHost.vcxproj"
#define TEST_HCP65_COPROC_HOST_PATH		"\\coprochost.exe"
#define TEST_HCP65_COPROC_MATRIX_CARD_IMAGE	TestKernalOutput("CoprocMatrixCard.img")	//TestHCP65KernalCoprocessorMatrix's.
#define TEST_HCP65_COPROC_MATRIX		"Programs" _FS_ "CoprocMatrix" _FS_ "CoprocMatrix.vcxproj"
#define TEST_HCP65_COPROC_MATRIX_PATH	"\\coprocmatrix.exe"
#define TEST_HCP65_COPROC_TEMPLATE_CARD_IMAGE	TestKernalOutput("CoprocTemplateCard.img")	//TestHCP65KernalCoprocessorTemplate's.
#define TEST_HCP65_COPROC_TEMPLATE_HOST		".." _FS_ ".." _FS_ ".." _FS_ "Templates" _FS_ "Coprocessor" _FS_ "Host" _FS_ "Host.vcxproj"
#define TEST_HCP65_COPROC_TEMPLATE_HOST_PATH	"\\host.exe"
#define TEST_HCP65_COPROC_TEMPLATE_PROGRAM	".." _FS_ ".." _FS_ ".." _FS_ "Templates" _FS_ "Coprocessor" _FS_ "Squares" _FS_ "Squares.vcxproj"
#define TEST_HCP65_COPROC_TEMPLATE_IMAGE	TestKernalOutput("squares.cop")
#define TEST_HCP65_COPROC_TEMPLATE_PATH		"\\squares.cop"
#define TEST_HCP65_COPROC_DEBUG_CARD_IMAGE	TestKernalOutput("CoprocDebugCard.img")	//TestHCP65KernalCoprocessorDebug's.
#define TEST_HCP65_COPROC_KERNAL_CARD_IMAGE	TestKernalOutput("CoprocKernalCard.img")	//TestHCP65KernalCoprocessorKernal's.
#define TEST_HCP65_COPROC_KERNAL_HOST		"Programs" _FS_ "CoprocKernal" _FS_ "CoprocKernalHost.vcxproj"
#define TEST_HCP65_COPROC_KERNAL_HOST_PATH	"\\coprockernal.exe"
#define TEST_HCP65_COPROC_KERNAL_DRIVER		"Programs" _FS_ "CoprocKernal" _FS_ "CoprocKernalDriver.vcxproj"
#define TEST_HCP65_COPROC_KERNAL_VIA_SOCKET	16
#define TEST_HCP65_COPROC_MATRIX_BLITTER_SOCKET	17
#define TEST_HCP65_COPROC_MATRIX_COPIED		(2 * (4 * 2 * 1024 + 1024))	//Two products: A and B, 1KB each, to four coprocessors and C back.
#define TEST_HCP65_COPROC_SHARE_CARD_IMAGE	TestKernalOutput("CoprocShareCard.img")	//TestHCP65KernalCoprocessorShare's.
#define TEST_HCP65_COPROC_SHARE_SMALL_IMAGE	TestKernalOutput("CoprocShareSmallCard.img")	//And its Small Mainboard's.
#define TEST_HCP65_COPROC_SHARE			"Programs" _FS_ "CoprocShare" _FS_ "CoprocShare.vcxproj"
#define TEST_HCP65_COPROC_SHARE_PATH	"\\share.exe"
#define TEST_HCP65_COPROC_SHARE_RUNS	12000		//Of TEST_UART_RUN_CYCLES: two minutes.
#define TEST_HCP65_COPROC_PROGRAM		"Programs" _FS_ "CoprocTest" _FS_ "CoprocTest.vcxproj"
#define TEST_HCP65_COPROC_IMAGE			TestKernalOutput("coproc.cop")			//CHCP65CoprocessorBuilder::Write's.
#define TEST_HCP65_COPROC_IMAGE_PATH	"\\coproc.cop"
#define TEST_HCP65_COPROC_MATHS			"Programs" _FS_ "CoprocMaths" _FS_ "CoprocMaths.vcxproj"
#define TEST_HCP65_COPROC_MATHS_IMAGE	TestKernalOutput("coprocmaths.cop")
#define TEST_HCP65_COPROC_MATHS_PATH	"\\coprocmaths.cop"
#define TEST_HCP65_COPROC_DRIVER		".." _FS_ ".." _FS_ ".." _FS_ "Drivers" _FS_ "CoprocessorBoard" _FS_ "HCP65CoprocessorBoard.vcxproj"
#define TEST_HCP65_COPROC_DRIVER_PATH	"\\OS\\Drivers\\COPROC.DRV"
#define TEST_HCP65_PS2_CARD_IMAGE	TestKernalOutput("PS2Card.img")	//PS2Card.hcp65card's image.
#define TEST_HCP65_PS2_PROGRAM		".." _FS_ ".." _FS_ ".." _FS_ "PS2Test" _FS_ "HCP65PS2Test.vcxproj"
#define TEST_HCP65_PS2_PROGRAM_PATH	"\\ps2test.exe"
#define TEST_HCP65_PS2_MOUSE_ARGUMENT	0x4D05		//PS2Test.cpp's PS2_TEST_MOUSE.
#define TEST_HCP65_PS2_PLUG			0x5050		//PS2Test.cpp's PS2_TEST_PLUG: the mouse plugged in, not at boot.
#define TEST_HCP65_PS2_EVENTS_READY	0x4D01		//PS2Test.cpp's PS2_TEST_EVENTS_READY,
#define TEST_HCP65_PS2_FULL_READY	0x4D02		//PS2_TEST_FULL_READY
#define TEST_HCP65_FULL_PACKETS		36			//and PS2_TEST_FULL_PACKETS.
#define TEST_HCP65_POINTER_ARGUMENT	0x5054		//PS2Test.cpp's PS2_TEST_POINTER,
#define TEST_HCP65_POINTER_MOVE		0x5001		//PS2_TEST_POINTER_MOVE
#define TEST_HCP65_POINTER_AGAIN	0x5002		//and PS2_TEST_POINTER_AGAIN.
#define TEST_HCP65_DRAWN_ARGUMENT	0x4450		//PS2Test.cpp's PS2_TEST_DRAWN,
#define TEST_HCP65_DRAWN_SHOWN		0x4401		//PS2_TEST_DRAWN_SHOWN,
#define TEST_HCP65_DRAWN_IMAGE		0x4402		//PS2_TEST_DRAWN_IMAGE,
#define TEST_HCP65_DRAWN_FLIPPED	0x4403		//PS2_TEST_DRAWN_FLIPPED,
#define TEST_HCP65_DRAWN_HIDDEN		0x4404		//PS2_TEST_DRAWN_HIDDEN,
#define TEST_HCP65_DRAWN_AGAIN		0x4405		//PS2_TEST_DRAWN_AGAIN,
#define TEST_HCP65_DRAWN_ARROW		0x4406		//PS2_TEST_DRAWN_ARROW
#define TEST_HCP65_DRAWN_BACKGROUND	5			//and PS2_TEST_BACKGROUND, in the first palette a program is given.
#define TEST_HCP65_DRAWN_PALETTE	1
#define TEST_HCP65_POINTER_FULL_ARGUMENT	0x4655	//PS2Test.cpp's PS2_TEST_FULL,
#define TEST_HCP65_POINTER_FULL_SHOWN	0x4601		//PS2_TEST_FULL_SHOWN and PS2_TEST_FULL_LEAVE, which MPU1's program puts,
#define TEST_HCP65_POINTER_FULL_LEAVE	0x4602
#define TEST_HCP65_POINTER_FULL_HIDDEN	0x4603		//PS2_TEST_FULL_HIDDEN
#define TEST_HCP65_POINTER_FULL_AGAIN	0x4604		//and PS2_TEST_FULL_AGAIN, which MPU0's puts.
#define TEST_HCP65_FOLLOW_ARGUMENT	0x464C		//PS2Test.cpp's PS2_TEST_FOLLOW,
#define TEST_HCP65_FOLLOW_SHOWN		0x4C01		//PS2_TEST_FOLLOW_SHOWN,
#define TEST_HCP65_FOLLOW_HIDDEN	0x4C02		//PS2_TEST_FOLLOW_HIDDEN,
#define TEST_HCP65_FOLLOW_EDGE		0x4C03		//PS2_TEST_FOLLOW_EDGE,
#define TEST_HCP65_FOLLOW_AGAIN		0x4C04		//PS2_TEST_FOLLOW_AGAIN
#define TEST_HCP65_FOLLOW_SHOWN_AGAIN	0x4C05	//and PS2_TEST_FOLLOW_SHOWN_AGAIN.
#define TEST_HCP65_POINTER_FULL_CARD_IMAGE	TestKernalOutput("PointerFullCard.img")
#define TEST_HCP65_POINTER_FULL_MACHINE	TEST_HCP65_MACHINES _FS_ "PointerFull.xml"	//A Mainboard Full: these are MPU0's sockets.
#define TEST_HCP65_POINTER_FULL_PS2		5
#define TEST_HCP65_POINTER_FULL_VIDEO	17
#define TEST_HCP65_POINTER_FULL_RUNS	3000		//Of TEST_UART_RUN_CYCLES: 30 seconds at most.
#define TEST_HCP65_WINDOW_CARD_IMAGE	TestKernalOutput("WindowCard.img")
#define TEST_HCP65_WINDOW_PROGRAM	"Programs" _FS_ "WindowTest" _FS_ "WindowTest.vcxproj"
#define TEST_HCP65_WINDOW_PATH		"\\wintest.exe"
#define TEST_HCP65_WINDOW_HEAP		0x100000	//The window's canvas and the screen's planes.
#define TEST_HCP65_PS2_DRIVER		".." _FS_ ".." _FS_ ".." _FS_ "Drivers" _FS_ "PS2Board" _FS_ "HCP65PS2Board.vcxproj"
#define TEST_HCP65_PS2_DRIVER_PATH	"\\OS\\Drivers\\PS2.DRV"
#define TEST_HCP65_INIT_PROGRAM		".." _FS_ ".." _FS_ ".." _FS_ "Init" _FS_ "HCP65Init.vcxproj"
#define TEST_HCP65_INIT_PATH		"\\OS\\INIT.EXE"
#define TEST_HCP65_SHELL_PROGRAM	".." _FS_ ".." _FS_ ".." _FS_ "Shell" _FS_ "HCP65Shell.vcxproj"
#define TEST_HCP65_SHELL_PATH		"\\OS\\SHELL.EXE"
#define TEST_HCP65_SPRITES_PROGRAM	".." _FS_ ".." _FS_ ".." _FS_ "Sprites" _FS_ "HCP65Sprites.vcxproj"
#define TEST_HCP65_SPRITES_PATH		"\\SPRITES.EXE"
#define TEST_HCP65_SPRITES_HEAP		0x80000		//The stage and Maki's frames.
#define TEST_HCP65_SPRITES_IMAGES	".." _FS_ ".." _FS_ ".." _FS_ "Sprites" _FS_ "Images"
#define TEST_HCP65_STAGE_IMAGE		TEST_HCP65_SPRITES_IMAGES _FS_ "Fighting320.png"
#define TEST_HCP65_MAKI_STAND_IMAGE	TEST_HCP65_SPRITES_IMAGES _FS_ "MakiStand.png"
#define TEST_HCP65_MAKI_WALK_IMAGE	TEST_HCP65_SPRITES_IMAGES _FS_ "MakiWalk.png"
#define TEST_HCP65_MAKI_WALK_FRAMES	6			//Side by side in MakiWalk.png.
#define TEST_HCP65_FLOWER_IMAGE		TEST_HCP65_SPRITES_IMAGES _FS_ "Flower.png"	//The stage's flower (MakeFlower.py).
#define TEST_HCP65_FLOWER_FILE		TestKernalOutput("FLOWER.SFT")
#define TEST_HCP65_FLOWER_PATH		"\\SPRITES\\FLOWER.SFT"
#define TEST_HCP65_STAGE_FILE		TestKernalOutput("STAGE.SFT")
#define TEST_HCP65_MAKI_FILE		TestKernalOutput("MAKI.SFT")
#define TEST_HCP65_STAGE_PATH		"\\SPRITES\\STAGE.SFT"
#define TEST_HCP65_MAKI_PATH		"\\SPRITES\\MAKI.SFT"
#define TEST_HCP65_SPRITES_SCALE	2			//The images are drawn twice as big as they are.
#define TEST_HCP65_EXCEPTIONS_CARD_IMAGE	TestKernalOutput("ExceptionsCard.img")
#define TEST_HCP65_EXCEPTIONS_PROGRAM	"Programs" _FS_ "ExceptionsTest" _FS_ "ExceptionsTest.vcxproj"
#define TEST_HCP65_EXCEPTIONS_PATH	"\\excepts.exe"
#define TEST_HCP65_EXCEPTIONS_EXIT	77		//ExceptionsTest.cpp's terminate handler's.
#define TEST_HCP65_EXCEPTIONS_DEBUG	TestKernalOutput("excepts.debug")	//TestKernalPutExe's.
#define TEST_HCP65_LARGE_CARD_IMAGE	TestKernalOutput("LargeCard.img")
#define TEST_HCP65_LARGE_PROGRAM	"Programs" _FS_ "LargeTest" _FS_ "LargeTest.vcxproj"
#define TEST_HCP65_LARGE_PATH		"\\large.exe"
#define TEST_HCP65_LARGE_MISSING	"\\missing.exe"	//Not on the card: the boot fails just as it would start loading.
#define TEST_HCP65_LARGE_HEAP		0x10000		//LargeTest.cpp's LARGE_HEAP_SIZE.
#define TEST_HCP65_LARGE_STEP		100000		//Cycles a run, to see when the program starts.
#define TEST_HCP65_PRINT_CARD_IMAGE	TestKernalOutput("PrintCard.img")
#define TEST_HCP65_PRINT_PROGRAM	"Programs" _FS_ "PrintTest" _FS_ "PrintTest.vcxproj"
#define TEST_HCP65_PRINT_PATH		"\\print.exe"
#define TEST_HCP65_PRINT_TEXT		"Total Failed: 0\nLine 1 of 3\nLine 2 of 3\nLine 3 of 3\nputs\nstderr\n"	//PrintTest.cpp's lines,
#define TEST_HCP65_PRINT_LAST		"No newline at the end"												//then 150 letters.
#define TEST_HCP65_PRINT_BREAK_TEXT	"Failing a check\nNot flushed yet"		//Its lines with argument 1.
#define TEST_HCP65_PROGRAM_TEMPLATE		".." _FS_ ".." _FS_ ".." _FS_ "Templates" _FS_ "Program" _FS_ "Hello" _FS_ "Hello.vcxproj"	//TestHCP65KernalProgramTemplate's.
#define TEST_HCP65_PROGRAM_TEMPLATE_PATH	"\\hello.exe"
#define TEST_HCP65_PROGRAM_TEMPLATE_TEXT	"Hello from hello.exe.\n"	//Hello.cpp's line.
#define TEST_HCP65_MULTI_CARD_IMAGE	TestKernalOutput("MultiCard.img")
#define TEST_HCP65_MULTI_PROGRAM	"Programs" _FS_ "MultitaskTest" _FS_ "MultitaskTest.vcxproj"
#define TEST_HCP65_MULTI_PATH		"\\multi.exe"
#define TEST_HCP65_MULTI_NO_BOARD	"14"			//MultitaskTest.cpp's MULTI_NO_BOARD.
#define TEST_HCP65_MULTI_TEXT		"Start\nShared\nKey\nEnd\n"	//MultitaskTest.cpp's lines and its shared child's.
#define TEST_HCP65_MULTI_KEY_TEXT	"Key\n"		//Where it waits for a key, which the test types.
#define TEST_HCP65_THREADS_CARD_IMAGE	TestKernalOutput("ThreadsCard.img")
#define TEST_HCP65_THREADS_PROGRAM	"Programs" _FS_ "ThreadsTest" _FS_ "ThreadsTest.vcxproj"
#define TEST_HCP65_THREADS_PATH		"\\threads.exe"
#define TEST_HCP65_STANDARD_CARD_IMAGE	TestKernalOutput("StandardCard.img")
#define TEST_HCP65_STANDARD_PROGRAM	".." _FS_ ".." _FS_ ".." _FS_ "Tests" _FS_ "TestStandardLibHCP65" _FS_ "TestStandardLibHCP65" _FS_ "TestStandardLibHCP65.vcxproj"
#define TEST_HCP65_STANDARD_PATH	"\\TESTSTD\\TESTSTD.EXE"
#define TEST_HCP65_STANDARD_FOLDER	"\\TESTSTD"
#define TEST_HCP65_STANDARD_SOURCE	TEST_HCP65_COMMON _FS_ ".." _FS_ "Tests" _FS_ "TestStandardLib" _FS_ "TestStandardLib"	//Its Input folder goes on the card.
#define TEST_HCP65_STANDARD_MAX_RUNS	2000000		//Of TEST_UART_RUN_CYCLES: 500 billion cycles, far more than it takes.
#define TEST_HCP65_STANDARD_PARTS	4			//TESTSTD runs in quarters, StandardLib1 to 3 (-part p/4), the first halved: StandardLib0 and 4 (-part 0/8 and 4/8).
#define TEST_HCP65_BASE_CARD_IMAGE	TestKernalOutput("TestBaseCard.img")
#define TEST_HCP65_BASE_PROGRAM		".." _FS_ ".." _FS_ ".." _FS_ "Tests" _FS_ "TestBaseLibHCP65" _FS_ "TestBaseLibHCP65" _FS_ "TestBaseLibHCP65.vcxproj"
#define TEST_HCP65_BASE_PATH		"\\TESTBASE\\TESTBASE.EXE"
#define TEST_HCP65_BASE_FOLDER		"\\TESTBASE"
#define TEST_HCP65_BASE_SOURCE		TEST_HCP65_COMMON _FS_ ".." _FS_ "Tests" _FS_ "TestBaseLib" _FS_ "TestBaseLib"	//The folders and files TestBaseLibHCP65.hcp65card lists go on the card.
#define TEST_HCP65_BASE_PARTS		2			//TESTBASE runs in two groups, BaseLib0 and 1 (-part p/2).
#define TEST_HCP65_MAIN_STACK		0xA000		//KernalScheduler.h's kernal stacks: the main one,
#define TEST_HCP65_MAIN_STACK_SIZE	0x2000
#define TEST_HCP65_STACK_SIZE		0x0C00		//a process's, from $FF's below the main one down,
#define TEST_HCP65_FILE_STACK		0xD000		//the file stack,
#define TEST_HCP65_FILE_STACK_SIZE	0x2F00
#define TEST_HCP65_STACK_CANARY		8			//with this canary at each's bottom.
#define TEST_HCP65_BANK0_SIZE		0x10000
#define TEST_HCP65_PROFILE_ARGUMENT	5			//print.exe's argument for TestHCP65KernalProfile: its exit code too.
#define TEST_HCP65_PROFILE_DEBUG	TestKernalOutput("print.debug")	//TestKernalPutExe's,
#define TEST_HCP65_PROFILE_MAP		TestKernalOutput("print.map")		//and its map.
#define TEST_HCP65_FILES_CARD_IMAGE	TestKernalOutput("FilesCard.img")
#define TEST_HCP65_FILES_PROGRAM	"Programs" _FS_ "FileTest" _FS_ "FileTest.vcxproj"
#define TEST_HCP65_FILES_PATH		"\\FILETEST\\FILETEST.EXE"	//In a folder: its current directory is /FILETEST.
#define TEST_HCP65_FILES_KEPT		"\\FILETEST\\Output\\Kept.txt"
#define TEST_HCP65_FILES_COUNT		"\\FILETEST\\Output\\Count.bin"	//170,000 bytes of FileTest.cpp's pattern.
#define TEST_HCP65_FILES_UNCLOSED	"\\FILETEST\\Output\\Unclosed.txt"	//Libc65 writes a FILE's buffer when the program ends.
#define TEST_HCP65_FILES_NAME		"Fran\xC3\xA7" "ais.txt"		//An accented letter, in UTF-8 here and Latin-1 on the card.
#define TEST_HCP65_FILES_NAME_COPY	"\\FILETEST\\Output\\\xC3\x89t\xC3\xA9\\" TEST_HCP65_FILES_NAME
#define TEST_HCP65_FILES_SAVED		TestKernalOutput("FilesSaved.img")	//CHCP65SDCard::SaveCard's copy, deleted once compared.
#define TEST_HCP65_LOW_CARD_IMAGE	TestKernalOutput("LowBanksCard.img")
#define TEST_HCP65_LOW_PROGRAM		"Programs" _FS_ "LowBanksTest" _FS_ "LowBanksTest.vcxproj"
#define TEST_HCP65_LOW_PATH			"\\lowbanks.exe"
#define TEST_HCP65_LOW_NAMED		"\\LOWNAMED.TXT"		//LowBanksTest.cpp writes it with its path in low banks.
#define TEST_HCP65_LOW_READY		'U'			//lowbanks.exe sends it on the UART's RS232 port when it is ready for the bytes
#define TEST_HCP65_LOW_UART_BYTES	200			//the test sends while it reads files into low banks (LOW_UART_BYTES).
#define TEST_HCP65_IRQ_ENTRY		0x00FF14	//Start.asm's IrqStub, the native IRQ vector's (text.Stubs at $FF00).
#define TEST_HCP65_COPIER_PROCESS	0xFB		//The kernal's copier's process ID (KERNAL_COPIER_PROCESS_ID, KernalCopier.h).
#define TEST_HCP65_LOW_RUN_DEBUG	8			//lowbanks.exe's argument for TestHCP65KernalLowDebug and TestHCP65KernalLowWatch (LOW_RUN_DEBUG), and
#define TEST_HCP65_LOW_SOURCE		"Programs" _FS_ "LowBanksTest" _FS_ "LowBanksTest.cpp"	//the lines it marks:
#define TEST_HCP65_LOW_STEP_OVER	"TestHCP65KernalLowDebug steps over this line."
#define TEST_HCP65_LOW_STEP_INTO	"TestHCP65KernalLowDebug steps into the copier here."
#define TEST_HCP65_LOW_DEBUG_FILE	TestKernalOutput("lowbanks.debug")		//TestKernalPutExe's.
#define TEST_HCP65_LOW_WATCHED_INFO	"gpsLowWatchedInfo"		//Where lowbanks.exe says its call's result in low banks is,
#define TEST_HCP65_LOW_WATCHED_READ	"gpuiLowWatchedRead"	//and the buffer a file is read into (LowBanksTest.cpp).
#define TEST_HCP65_LOW_WATCH_INFO	2			//TestHCP65KernalLowWatch watches the result's bytes from here, this many:
#define TEST_HCP65_LOW_WATCH_BYTES	4			//it starts 3 bytes before a bank's end, so two banks'.
#define TEST_HCP65_LOW_WATCH_READ	0x10		//The buffer's byte it watches.
#define TEST_HCP65_LOW_DMA_WATCH	0x20		//The byte of the next block read's DMA it watches (the file read is
											//LOW_WATCH_READ_SIZE, 32KB, more than a cluster).
#define TEST_HCP65_LOW_BANK_END		0x20		//Physical banks below this are low banks.
#define TEST_HCP65_LOW_RUN_COST	16			//lowbanks.exe's argument for TestHCP65KernalLowCost (LOW_RUN_COST), and the
#define TEST_HCP65_LOW_COST_MARK	"TestHCP65KernalLowCost: "	//lines it marks, each this and a phase's number.
#define TEST_HCP65_LOW_COST_PHASES	4
#define TEST_HCP65_LOW_COST_CALLS	100			//The calls each of the first two phases makes (LOW_COST_CALLS), and the reads
#define TEST_HCP65_LOW_COST_READS	20			//of LOW_COST_READ_SIZE each of the last two makes.
#define TEST_HCP65_LOW_COST_READ_SIZE	0x8000
#define TEST_HCP65_COPIER_CODE		0x000400	//Where the copier's code is in its own bank 0 (KERNAL_COPIER_CODE).
#define TEST_HCP65_LOW_BOARDS_IMAGE	TestKernalOutput("LowBoardsCard.img")
#define TEST_HCP65_LOW_RUN_BOARDS	2			//lowbanks.exe's argument on the Boards machine (LOW_RUN_BOARDS).
#define TEST_HCP65_LOW_SAMPLES		0x1000		//Where it puts its samples in each of the Sound Board's RAMs, and how many
#define TEST_HCP65_LOW_SAMPLES_SIZE	0x6000		//(LOW_SAMPLES_OFFSET and LOW_SAMPLES_SIZE).
#define TEST_HCP65_KERNAL_DEBUG		TestKernalOutput("Kernal.debug")	//TestKernalBuild's.
#define TEST_HCP65_LCD_PROGRAM		".." _FS_ ".." _FS_ ".." _FS_ "LCDTest" _FS_ "HCP65LCDTest.vcxproj"
#define TEST_HCP65_LCD_PROGRAM_PATH	"\\LCDTEST.EXE"
#define TEST_HCP65_HELLO_PATH		"\\HELLO.TXT"
#define TEST_HCP65_HELLO_TEXT		"Hello from the SD card.\n"
#define TEST_HCP65_SHELL_PROMPT		" $ "			//After the current directory.
#define TEST_HCP65_SHELL_BANNER		"HCP65 shell 1.  Type help for the commands."
#define TEST_HCP65_SHELL_HELP_END	"background, as a job.\n/ $\n"	//help's last line (Shell.cpp's ShellHelp), then the prompt.
#define TEST_HCP65_SHELL_MAX_RUNS	3000		//Of TEST_UART_RUN_CYCLES, for a command.
#define TEST_HCP65_SHELL_KILL_TRIES	16			//jobs typed until a killed job shows it has ended.
#define TEST_HCP65_FONT				".." _FS_ ".." _FS_ ".." _FS_ "Fonts" _FS_ "CONSOLE.SFT"
#define TEST_HCP65_FONT_PATH		"\\OS\\Fonts\\CONSOLE.SFT"
#define TEST_HCP65_FONT_SIZE		4096		//Its 256 glyphs, a row a byte, to read the screen with.
#define TEST_HCP65_SCREEN_COLUMNS	128			//The most the console has: 1024x768's.
#define TEST_HCP65_CONSOLE_INK		0xFFAAAAAA	//Light grey on black.
#define TEST_HCP65_CONSOLE_PAPER	0xFF000000
#define TEST_HCP65_VIDEO_CARD_IMAGE	TestKernalOutput("VideoCard.img")	//The emulator's Machines/Video.xml boots it.
#define TEST_HCP65_VIDEO_PROGRAM	".." _FS_ ".." _FS_ ".." _FS_ "VideoTest" _FS_ "HCP65VideoTest.vcxproj"
#define TEST_HCP65_VIDEO_IMAGES_X	300			//VideoTest.cpp's VIDEO_TEST_IMAGES_X and _Y.
#define TEST_HCP65_VIDEO_IMAGES_Y	150
#define TEST_KERNAL_SCREEN_MAX_IMAGES	64		//HCP65/User/HCP65User.h's KERNAL_SCREEN_MAX_IMAGES.
#define TEST_KERNAL_SCREEN_IMAGE_SIZE	14		//Kernal/KernalDriver.h's SKernalImage on the W65C816 (no padding: it pads to 2 at most).
#define TEST_HCP65_VIDEO_RED		0x08000		//The Video Board's palettes in its slot (HCP65Video.h).
#define TEST_HCP65_VIDEO_GREEN		0x10000
#define TEST_HCP65_VIDEO_BLUE		0x18000
#define TEST_HCP65_VIDEO_PROGRAM_PATH	"\\vidtest.exe"
#define TEST_HCP65_VIDTEST_PATH		"\\VIDTEST.EXE"		//On the system card, for the Blitter test's shell.
#define TEST_HCP65_VIDEO_DRIVER		".." _FS_ ".." _FS_ ".." _FS_ "Drivers" _FS_ "VideoBoard" _FS_ "HCP65VideoBoard.vcxproj"
#define TEST_HCP65_VIDEO_DRIVER_PATH	"\\OS\\Drivers\\VIDEO.DRV"
#define TEST_HCP65_BLITTER_DRIVER	".." _FS_ ".." _FS_ ".." _FS_ "Drivers" _FS_ "BlitterBoard" _FS_ "HCP65BlitterBoard.vcxproj"
#define TEST_HCP65_BLITTER_DRIVER_PATH	"\\OS\\Drivers\\BLITTER.DRV"
#define TEST_HCP65_GRAPHICS_DRIVER	".." _FS_ ".." _FS_ ".." _FS_ "Drivers" _FS_ "GraphicsBoard" _FS_ "HCP65GraphicsBoard.vcxproj"
#define TEST_HCP65_GRAPHICS_DRIVER_PATH	"\\OS\\Drivers\\GRAPHICS.DRV"
#define TEST_HCP65_LCD_DRIVER		".." _FS_ ".." _FS_ ".." _FS_ "Drivers" _FS_ "LCDBoard" _FS_ "HCP65LCDBoard.vcxproj"
#define TEST_HCP65_LCD_DRIVER_PATH	"\\OS\\Drivers\\LCD.DRV"

//The test's machine is fast enough that modplay.exe never runs out of samples, so what it plays is exactly what the host
//renders.
#define TEST_HCP65_CLOCK_RATE		4000000000ULL
#define TEST_HCP65_RUN_CYCLES		20000000
#define TEST_HCP65_MAX_RUNS			2000

//TestKernalBootVectors: starts of the machine, an NMI in each further through the boot loader's copy of OS.SYS's first
//page (256 bytes at 7 cycles) than in the last.
#define TEST_HCP65_VECTORS_PAGE			0xFF00	//Kernal.h's KERNAL_OS_ADDRESS.
#define TEST_HCP65_VECTORS_NMIS			8
#define TEST_HCP65_VECTORS_NMI_CYCLES	250
#define TEST_HCP65_VECTORS_RUN_CYCLES	20000
#define TEST_HCP65_VECTORS_STEP_CYCLES	20
#define TEST_HCP65_VECTORS_STEPS		5000000
#define TEST_MODPLAY_SECONDS		1			//boottest.exe's argument, in the test's card's STARTUP.TXT.
//The tests' machines are Small Mainboards (sockets 3, 4 and 16 to 19), described in Machines; these say where the
//descriptions put the boards.
#define TEST_HCP65_MACHINES			"Machines"
#define TEST_HCP65_BOOT_MACHINE		TEST_HCP65_MACHINES _FS_ "Boot.xml"
#define TEST_HCP65_UART_MACHINE		TEST_HCP65_MACHINES _FS_ "UART.xml"
#define TEST_HCP65_VIA_MACHINE		TEST_HCP65_MACHINES _FS_ "VIA.xml"
#define TEST_HCP65_COPROC_MACHINE	TEST_HCP65_MACHINES _FS_ "Coprocessor.xml"
#define TEST_HCP65_COPROC_MATRIX_MACHINE	TEST_HCP65_MACHINES _FS_ "CoprocessorMatrix.xml"
#define TEST_HCP65_COPROC_KERNAL_MACHINE	TEST_HCP65_MACHINES _FS_ "CoprocessorKernal.xml"
#define TEST_HCP65_COPROC_SHARE_MACHINE	TEST_HCP65_MACHINES _FS_ "CoprocessorShare.xml"	//Mainboard Full.
#define TEST_HCP65_COPROC_SHARE_TWO_MACHINE	TEST_HCP65_MACHINES _FS_ "CoprocessorShareTwo.xml"	//With two Coprocessor Boards.
#define TEST_HCP65_PS2_MACHINE		TEST_HCP65_MACHINES _FS_ "PS2.xml"
#define TEST_HCP65_POINTER_MACHINE	TEST_HCP65_MACHINES _FS_ "Pointer.xml"
#define TEST_HCP65_SHELL_MACHINE	TEST_HCP65_MACHINES _FS_ "Shell.xml"
#define TEST_HCP65_CLOCK_MACHINE	TEST_HCP65_MACHINES _FS_ "Clock.xml"
#define TEST_HCP65_CLOCK_FLAT_MACHINE	TEST_HCP65_MACHINES _FS_ "ClockFlat.xml"
#define TEST_HCP65_CLOCK_NONE_MACHINE	TEST_HCP65_MACHINES _FS_ "ClockNone.xml"
#define TEST_HCP65_CLOCK_DATED_IMAGE	TestKernalOutput("ClockDated.img")	//The Clock group's card, saved to read its dates.
#define TEST_HCP65_CLOCK_DATE			((2026 - 1980) << 9 | 12 << 5 | 11)		//FAT's 2026-12-11,
#define TEST_HCP65_CLOCK_HOUR_MINUTE	(14 << 6 | 35)							//and 14:35 (its time without the seconds).
#define TEST_HCP65_CLOCK_FLOOR_DATE		(1 << 5 | 1)							//1980-01-01, the date with no clock.
#define TEST_HCP65_CARDS_MACHINE		TEST_HCP65_MACHINES _FS_ "Cards.xml"
#define TEST_HCP65_DAMAGED_MACHINE	TEST_HCP65_MACHINES _FS_ "Damaged.xml"
#define TEST_HCP65_CARDS_PROGRAM		"Programs" _FS_ "CardsTest" _FS_ "CardsTest.vcxproj"
#define TEST_HCP65_CARDS_PATH			"\\CARDSTST\\CARDS.EXE"
#define TEST_HCP65_CARDS_DATA_IMAGE		TestKernalOutput("CardsData.img")		//Socket 1 of the first SD Card Board: \DATA.TXT.
#define TEST_HCP65_CARDS_OTHER_IMAGE	TestKernalOutput("CardsOther.img")		//Put in socket 1 after it is unmounted: \OTHER.TXT.
#define TEST_HCP65_CARDS_BLANK_IMAGE	TestKernalOutput("CardsBlank.img")		//Socket 3: no volume.
#define TEST_HCP65_CARDS_SECOND_IMAGE	TestKernalOutput("CardsSecond.img")		//Socket 1 of the second board: empty.
#define TEST_HCP65_CARDS_SAVED_IMAGE	TestKernalOutput("CardsSaved.img")		//The second board's card, saved to read.
#define TEST_HCP65_CARDS_SPACE_IMAGE	TestKernalOutput("CardsSpace.img")		//A card saved to count its space (df).
#define TEST_HCP65_CARDS_FAT16_IMAGE	TestKernalOutput("CardsFat16.img")		//Put in socket 3 to format: FAT16,
#define TEST_HCP65_CARDS_FAT16_SIZE		0x1000000								//as 16MB is too small for FAT32.
#define TEST_HCP65_CARDS_FAT32_IMAGE	TestKernalOutput("CardsFat32.img")		//Put in socket 3 to format: FAT32.
#define TEST_HCP65_CARDS_FAT32_SIZE		0x2800000								//40MB.
#define TEST_HCP65_CARDS_FORMAT_RUNS	30000		//Of TEST_UART_RUN_CYCLES (5 minutes): far more than formatting a card takes.
#define TEST_HCP65_CARDS_BUSY_CLOCKS	5000		//SD clocks a card is busy after a sector: about 5ms.
#define TEST_HCP65_CARDS_BUSY_FOREVER	0xFFFFFFFF
#define TEST_HCP65_CARDS_LARGE_SIZE		30000		//A file of many sectors, as cp copies 32KB at most.
#define TEST_HCP65_CARDS_SECOND_BOARD	17			//The second SD Card Board's device socket (after the first's, 4),
#define TEST_HCP65_CARDS_SECOND_SOCKET	1			//and its card's socket.
#define TEST_HCP65_CARDS_HEAP			2500		//The most of the kernal's heap a mounted card may take.
#define TEST_HCP65_CONSOLE_MACHINE	TEST_HCP65_MACHINES _FS_ "Console.xml"
#define TEST_HCP65_BLITTER_MACHINE	TEST_HCP65_MACHINES _FS_ "Blitter.xml"
#define TEST_HCP65_LCD_MACHINE		TEST_HCP65_MACHINES _FS_ "LCD.xml"
#define TEST_HCP65_VIDEO_MACHINE	TEST_HCP65_MACHINES _FS_ "Video.xml"
#define TEST_HCP65_EXCEPTIONS_MACHINE	TEST_HCP65_MACHINES _FS_ "Exceptions.xml"
#define TEST_HCP65_NO_MEMORY_MACHINE	TEST_HCP65_MACHINES _FS_ "NoMainMemory.xml"
#define TEST_HCP65_LARGE_MACHINE	TEST_HCP65_MACHINES _FS_ "Large.xml"
#define TEST_HCP65_LARGE_SD_SOCKET	3
#define TEST_HCP65_LARGE_UART_SOCKET	4
#define TEST_HCP65_PRINT_MACHINE	TEST_HCP65_MACHINES _FS_ "Print.xml"
#define TEST_HCP65_MULTI_MACHINE	TEST_HCP65_MACHINES _FS_ "Multitask.xml"
#define TEST_HCP65_THREADS_MACHINE	TEST_HCP65_MACHINES _FS_ "Threads.xml"
#define TEST_HCP65_STANDARD_MACHINE	TEST_HCP65_MACHINES _FS_ "StandardLib.xml"
#define TEST_HCP65_BASE_MACHINE		TEST_HCP65_MACHINES _FS_ "BaseLib.xml"
#define TEST_HCP65_FULL_MACHINE		TEST_HCP65_MACHINES _FS_ "Full.xml"		//Mainboard Full: MPU0, MPU1 and MPU2 fitted,
#define TEST_HCP65_FULL_TWO_MACHINE	TEST_HCP65_MACHINES _FS_ "FullTwo.xml"	//and only MPU0 and MPU1.
#define TEST_HCP65_FULL_UART_SOCKET	16			//MPU1's UART Board.
#define TEST_HCP65_FILES_MACHINE	TEST_HCP65_MACHINES _FS_ "Files.xml"
#define TEST_HCP65_LOW_MACHINE		TEST_HCP65_MACHINES _FS_ "LowBanks.xml"
#define TEST_HCP65_LOW_BOARDS_MACHINE	TEST_HCP65_MACHINES _FS_ "LowBoards.xml"	//An Any Mainboard: these are its sockets.
#define TEST_HCP65_WINDOW_MACHINE	TEST_HCP65_MACHINES _FS_ "Window.xml"	//An Any Mainboard: these are its sockets.
#define TEST_HCP65_WINDOW_SD		2
#define TEST_HCP65_WINDOW_VIDEO		16
#define TEST_HCP65_WINDOW_GRAPHICS	17
#define TEST_HCP65_WINDOW_PS2		18
#define TEST_HCP65_WINDOW_UART		5
#define TEST_HCP65_LOW_BOARDS_SD	2
#define TEST_HCP65_LOW_BOARDS_GRAPHICS	17
#define TEST_HCP65_LOW_BOARDS_SOUND	18
#define TEST_HCP65_STRAY_TYPE		"Test Stray Device"		//CTestMainboard's own boards.
#define TEST_HCP65_PRIVATE_TYPE		"Test Private Board"
#define TEST_HCP65_SD_SOCKET		4
#define TEST_HCP65_CARD_SOCKET		2			//The SD Card Board's socket with the volume; socket 0 has a card without one.
#define TEST_HCP65_BLANK_CARD_IMAGE	TestKernalOutput("BlankCard.img")	//Socket 0's card in the boot machine: zeros.
#define TEST_HCP65_BLANK_CARD_SIZE	0x100000
#define TEST_HCP65_STRAY_SOCKET		3			//A device with no driver that interrupts.
#define TEST_HCP65_AUDIO_SOCKET		16
#define TEST_HCP65_AUDIO2_SOCKET	17			//A second sound board, which the same driver drives.
#define TEST_HCP65_UART_SOCKET		16
#define TEST_HCP65_VIA_SOCKET		3
#define TEST_HCP65_COPROC_SOCKET	3
#define TEST_HCP65_PS2_SOCKET		3
#define TEST_HCP65_VIDEO_SOCKET		16
#define TEST_HCP65_BLITTER_SOCKET	17
#define TEST_HCP65_GRAPHICS_SOCKET	19
#define TEST_HCP65_LCD_SOCKET		17
#define TEST_HCP65_MEMORY_SOCKET	18			//The Memory Board (socket V): window 1, $400000 to $7FFFFF.
#define TEST_HCP65_BOOT_COPROC_SOCKET	19		//TestHCP65KernalBoot's Coprocessor Board, whose coprocessor runs squares.cop.
#define TEST_HCP65_PRIVATE_SOCKET	3			//A private board (socket X), scanned before the Memory Board.
#define TEST_HCP65_SOCKET_U			2			//The main memory channel's sockets, S to Z.
#define TEST_HCP65_SOCKET_V			3
#define TEST_HCP65_SOCKET_X			5
#define TEST_HCP65_SOCKET_Y			6
#define TEST_HCP65_SOCKET_Z			7
#define TEST_HCP65_LARGE_MAIN_BANKS	191			//Windows 1 and 2's 64 banks each, and window 0's 63 (bank 0 is never used):
													//its lower 2MB are low banks.

//UARTTest.cpp's: what it sends and what the far end sends it.
#define TEST_UART_SENT				1000
#define TEST_UART_RECEIVED			2000
#define TEST_UART_ECHOES			50
#define TEST_UART_CLOCK_RATE		HCP65_DEFAULT_CLOCK_RATE	//The real board's: the driver must keep up at 115200 baud.
#define TEST_UART_RUN_CYCLES		250000						//10ms.
#define TEST_UART_MAX_RUNS			3000

//The kernal's states (Kernal/Kernal.h, which is W65C816 code).
#define TEST_KERNAL_STATE_DEVICES_SCANNED	2
#define TEST_KERNAL_STATE_MOUNTED			6
#define TEST_KERNAL_STATE_BOOT_FAILED		7
#define TEST_KERNAL_STATE_BOOT_EXITED		8
#define TEST_KERNAL_STATE_NO_MAIN_MEMORY	9
#define TEST_KERNAL_STATE_NO_OS				10
#define TEST_KERNAL_STATE_OS_STARTED		11
#define TEST_KERNAL_STATE_NO_LATE			12
#define TEST_KERNAL_STATE_SATELLITE			15	//MPU1's or MPU2's kernal is up (Kernal/KernalProcessors.h).
#define TEST_KERNAL_STATE_NO_SELDOM			16	//OS3.SYS couldn't be loaded: uiBootResult is the KERNAL_LOAD_* that says why.
#define TEST_KERNAL_LOAD_NOT_FOUND			1	//Kernal/KernalDriverLoader.h's KERNAL_LOAD_*.
#define TEST_KERNAL_LOAD_BAD_FILE			2
#define TEST_KERNAL_LOAD_NO_MEMORY			3
#define TEST_KERNAL_LOAD_MISSING_EXPORT		4
#define TEST_KERNAL_LOAD_BAD_RELOCATION		5
#define TEST_KERNAL_OS_NO_BOOT_BLOCK		5	//uiBootResult: a satellite's boot loader found no boot block.
#define TEST_KERNAL_STATUS_ADDRESS			0x00C000	//Kernal/Kernal.h's KERNAL_STATUS_ADDRESS.
#define TEST_KERNAL_MPU_HEAP_SIZE			0x10000		//Kernal/KernalMemory.h's.
#define TEST_KERNAL_PROCESS_NOT_FOUND		1
#define TEST_KERNAL_PROCESS_EXITED			5
#define TEST_KERNAL_BREAK_EXIT_CODE			0xFFFF		//Kernal/KernalProcess.h's KERNAL_BREAK_EXIT_CODE.
#define TEST_KERNAL_PROCESS_BAD_ADDRESS		7
#define TEST_KERNAL_PROCESS_BAD_ARGUMENTS	22		//Kernal/KernalProcess.h's KERNAL_PROCESS_BAD_ARGUMENTS.
#define TEST_HCP65_MISPLACED_CARD		TestKernalOutput("Misplaced.img")	//The card with a misplaced modplay.exe.
#define TEST_HCP65_NO_SELDOM_CARD		TestKernalOutput("NoSeldom.img")	//Cards without OS3.SYS, or a bad one.
#define TEST_HCP65_MISPLACED_AT			0xFB0000	//In the maths tables' banks, where no code may go.
#define TEST_KERNAL_FAT32					3


#define TEST_HCP65_COP_ENTRIES		4			//A function's stack entry and the register entries it may have.


//The two builds the tests boot: the boot loader's ROM and the kernal, OS.SYS, which every card has.
struct STestKernal
{
	CHCP65KernalBuilder	cBoot;
	CHCP65KernalBuilder	cOS;
	uint32				uiKernalEnd;	//The kernal's __end: its compiler is released once it is built (TestKernalBuild).
	uint32				uiSeldomBanks;	//The main memory banks its seldom code (OS3.SYS) takes,
	uint32				uiSeldomJump;	//and _KernalCallProgram.ax's trampoline (a jml) into it.
	uint32				auiHeapBanks[2][TEST_HCP65_COP_ENTRIES];	//KernalMapHeapBanks' and KernalUnmapHeapBanks' entries (0 if
																	//none), for TEST_HCP65_TIME_COP.
	uint32				uiScreenImages;		//gasKernalScreenImages (KernalScreen.h), in MPU RAM.
	uint32				uiCopCall;			//KernalCopCall, where each kernal call goes once Start.asm's KernalCop has saved
											//the process's registers.
	uint32				uiEnterUser;		//KernalEnterUser (Start.asm), which enters a process, or the copier.
	uint32				uiMainCopy;			//KernalMainCopy
	uint32				uiMainCopyRows;		//and KernalMainCopyRows (KernalCopy.asm), for TestHCP65KernalCopies.
	uint32				uiTicks;			//guiKernalTicks,
	uint32				uiNmiCopies;		//and a satellite's gbKernalCopies (KernalCopyShare.h), for TestHCP65KernalSharedCopies.
};


//The kernal's SKernalStatus (Kernal/Kernal.h), read from MPU RAM by TestKernalReadStatus: the same members in the same
//order.  uiClockRate, the last, is checked after a boot, so a member added to one and not the other is noticed.
struct STestKernalStatus
{
	uint16	uiState;
	uint16	uiSDError;
	uint16	uiFatCode;
	uint16	uiFileSystem;
	uint32	uiNumSectors;
	uint32	uiNumClusters;
	uint32	uiFreeClusters;
	uint16	uiBootResult;
	uint16	uiExitCode;
	uint16	uiUserValue;
	uint16	uiBootArguments;
	uint16	uiSDCards;
	uint16	uiSDSocket;
	uint32	uiStrayInterrupts;
	uint32	uiDevices;
	uint32	uiBadDevices;
	uint32	uiLoadedDrivers;
	uint16	uiDriverError;
	uint32	uiHeapPeak;
	uint32	uiMainHeapPeak;
	uint16	uiMainBanks;
	uint16	uiProcessors;
	uint16	uiMessages;
	uint16	uiSatelliteDrivers;
	uint16	uiTables;
	uint16	uiClock;
	uint32	uiClockRate;
};

//Its uiClock: the kernal's KERNAL_CLOCK_* (Kernal/KernalClock.h).
#define TEST_KERNAL_CLOCK_NONE		0
#define TEST_KERNAL_CLOCK_SET		1
#define TEST_KERNAL_CLOCK_NOT_SET	2


//A board the kernal knows nothing of that starts interrupting once armed (and enabled): the kernal has no handler for it,
//so it resets it, which quietens it for good.  Its ROM is blank ($00), so the kernal's scan finds it unrecognised.
class CTestStrayDevice : public CHCP65Device
{
protected:
	bool	mbArmed;
	bool	mbQuiet;

public:
	void	Init(void)						{ CHCP65Device::Init(HCP65_SMALL_SLOT_SIZE); mbArmed = false; mbQuiet = false; }
	uint8	Read(uint32 uiOffset) override	{ return (uiOffset < DEVICE_ROM_SIZE) ? 0x00 : 0xFF; }
	void	Write(uint32 uiOffset, uint8 uiValue) override {}
	void	Reset(void) override			{ mbQuiet = mbArmed; }
	bool	IsInterrupting(void) override	{ return mbArmed && !mbQuiet && !mbHeldInReset; }
	void	Arm(void)						{ mbArmed = true; }
	bool	IsQuiet(void)					{ return mbQuiet; }
};


//A board in a memory socket whose 4MB is its own (as a coprocessor board's is): its ROM says it provides windows A and B
//and is private.  It answers its window as the Memory Board does, so a process or the kernal's tables put there would
//change its memory from what reset left in it (HCP65_DEBUG_FILL_BYTE in fill mode, else zeros).
class CTestPrivateBoard : public CHCP65MemoryBoard
{
public:
	void	Init(void)
	{
		CHCP65MemoryBoard::Init();
		mcROM.Init("Private Board", "Tester", 0, DEVICE_BUS_32KB, DEVICE_MAIN_BUS_WINDOW_A | DEVICE_MAIN_BUS_WINDOW_B | DEVICE_MAIN_BUS_PRIVATE, "");
	}

	uint32	FirstChanged(uint8 uiReset)	//The offset of its first byte that isn't uiReset (chip A then B), 2 * HCP65_MEMORY_CHIP_SIZE if none.
	{
		uint8*	puiChip;
		uint32	i;
		int		iChip;

		for (iChip = 0; iChip < 2; iChip++)
		{
			puiChip = GetMemoryChip(iChip);
			for (i = 0; i < HCP65_MEMORY_CHIP_SIZE; i++)
			{
				if (puiChip[i] != uiReset)
				{
					return (uint32)iChip * HCP65_MEMORY_CHIP_SIZE + i;
				}
			}
		}
		return 2 * HCP65_MEMORY_CHIP_SIZE;
	}
};


//The tests' mainboards: the HCP65's boards and the tests' own (TEST_HCP65_STRAY_TYPE and TEST_HCP65_PRIVATE_TYPE).
class CTestMainboard : public CHCP65Mainboard
{
protected:
	CHCP65Device* CreateBoard(const char* szType, const char** pszType) override
	{
		CTestStrayDevice*	pcStray;
		CTestPrivateBoard*	pcPrivate;

		if (strcmp(szType, TEST_HCP65_STRAY_TYPE) == 0)
		{
			pcStray = NewMalloc<CTestStrayDevice>();
			pcStray->Init();
			*pszType = TEST_HCP65_STRAY_TYPE;
			return pcStray;
		}
		if (strcmp(szType, TEST_HCP65_PRIVATE_TYPE) == 0)
		{
			pcPrivate = NewMalloc<CTestPrivateBoard>();
			pcPrivate->Init();
			*pszType = TEST_HCP65_PRIVATE_TYPE;
			return pcPrivate;
		}
		return CHCP65Mainboard::CreateBoard(szType, pszType);
	}
};


//The console's machine: the shell on the Video Board's text and the PS2 Board's keyboard.
struct STestConsole
{
	CHCP65				cHCP65;
	CTestMainboard		cMainboard;
	CHCP65VideoBoard*	pcVideo;
	CHCP65PS2Board*		pcPS2;
	CHCP65PS2Keyboard	cKeyboard;
	uint8				auiFont[TEST_HCP65_FONT_SIZE];
	uint32*				puiFrame;
	uint32				uiStatus;
};


#define TEST_SPRITES_STAGE_Y		40			//Sprites.cpp's picture: the stage's top,
#define TEST_SPRITES_MAKI_Y			246			//Maki's,
#define TEST_SPRITES_MAKI_START_X	278			//her left to start with,
#define TEST_SPRITES_MAKI_WIDTH		84
#define TEST_SPRITES_MAKI_ROW		(TEST_SPRITES_MAKI_Y + 60)	//and a row through her.
#define TEST_SPRITES_FLOWER_X		554			//The flower in front of her: its top left.
#define TEST_SPRITES_FLOWER_Y		346
#define TEST_SPRITES_SMALL_X		500			//Maki small (with a Graphics Board): the right facing one's top left,
#define TEST_SPRITES_SMALL_Y		2
#define TEST_SPRITES_SMALL_WIDTH	17			//its size; the left facing one is 4 to its right.
#define TEST_SPRITES_SMALL_HEIGHT	36


//The kernal tests' helpers (TestHCP65Kernal.cpp), which the boards' kernal tests use too.

//The boards szMachine describes, plugged into pcHCP65.
bool TestKernalPlugIn(CTestMainboard* pcMainboard, CHCP65* pcHCP65, const char* szMachine);

//The board in iSocket, which must be of szType.
CHCP65Device* TestKernalBoard(CTestMainboard* pcMainboard, int iSocket, const char* szType);

//The kernal's status as the W65C816 compiler lays SKernalStatus out: its members one after the other, none padded (each
//is 2 or 4 bytes, and a member is aligned to 2 bytes at most).
uint32 TestKernalClockRate(uint64 uiClockRate);
void TestKernalReadStatus(uint8* puiRAM, uint32 uiAddress, STestKernalStatus* psStatus);

//Whether the start up has finished: the start up program ran (or couldn't), or the boot loader or the kernal stopped
//short (no main memory, no card, no volume, no OS.SYS).  Until the boot loader has cleared the status it is whatever
//MPU RAM held ($CC in fill mode, or what the last boot left before a reset).
bool TestKernalIsDone(STestKernalStatus* psStatus);

//Builds an executable from its project, szProjectFile (as HCP65-IDE builds it; bMathTables as its MathTables), and puts
//it on the SD card image szImage as szName.
bool TestKernalPutExe(const char* szImage, const char* szName, const char* szProjectFile, const char** aszLibraries, uint32 uiHeapSize, bool bMathTables, bool bExceptions = false);

//Builds a driver from its project, szProjectFile, and puts it on the SD card image szImage as szName, and in Output by
//its file name (to compare with hcp65build's: Drivers\<Board>\<Board>.sln builds the same bytes).
bool TestKernalPutDriver(const char* szImage, const char* szName, const char* szProjectFile);

//A build that started at iStart (GetDebugMicroseconds) has ended: TEST_HCP65_TIMES counts its time in its kernal test's.
void TestKernalBuilt(int64 iStart);

//The build cache (TestHCP65Kernal.cpp): szFile kept for the build szKey, as szExtension; and that file copied to szDest
//(false if there is none).
void TestKernalCacheStore(const char* szFile, const char* szKey, const char* szExtension);
bool TestKernalCacheFetch(const char* szKey, const char* szExtension, const char* szDest);
//Whether another process kept the build szKey while this one waited, else this one claims it to build, then releases.
bool TestKernalCacheClaim(const char* szKey, const char* szExtension);
void TestKernalCacheRelease(const char* szKey);

//Output/szImage, a copy of the emulator's blank SD card image, with the kernal on it (Output/OS.SYS, OS2.SYS and OS3.SYS
//as \OS\OS.SYS, \OS\OS2.SYS and \OS\OS3.SYS) for the boot loader and the kernal to load.
bool TestKernalCopyBlankCard(const char* szImage);

//Makes szProgram, with uiArgument, the start up program of the SD card image szImage (its \OS\STARTUP.TXT), and gives
//where the status is (the boot loader's and then the kernal's: KERNAL_STATUS_ADDRESS).
void TestKernalSetStartUp(const char* szImage, const char* szProgram, uint16 uiArgument, uint32* puiStatus);

//Ticks the debug server and polls the client until it has stopped once more, going on past the stops for a process
//started or a driver loaded.  False if it didn't stop.
bool TestKernalDebugWait(CDebugServer* pcServer, CDebugClient* pcClient);

struct STestLowInterrupts;

//Boots the Large machine (szMachine, whose card is szImage) with szStartUp in the card's STARTUP.TXT, and runs it until
//the start up has finished.  The cycles to when the start up program started go in *puiStarted, and its status in
//*psStatus.  With bWriteBack what the kernal wrote to the card is written back to szImage.
bool TestKernalBootLarge(STestKernal* psKernal, const char* szStartUp, uint64* puiStarted, STestKernalStatus* psStatus, const char* szImage = TEST_HCP65_LARGE_CARD_IMAGE, const char* szMachine = TEST_HCP65_LARGE_MACHINE, bool bWriteBack = false, STestLowInterrupts* psInterrupts = NULL);

//Writes a profile's call tree under uiNode, a line a node (its depth, cycles with its callees', calls, own cycles and
//function), leaving out what is less than ulliLeast cycles.
void TestKernalWriteProfileTree(FILE* pFile, CAsmProfile* pcProfile, uint32 uiNode, int iDepth, uint64 ulliLeast);

//Watches the debug port, loads the boot loader's ROM and resets the machine, its boards in place.  Fill mode: memory
//nothing wrote reads $CC (the kernal doesn't clear the banks it gives processes), so a program that relied on zeroed
//memory would fail.
void TestKernalStart(CHCP65* pcHCP65, STestKernal* psKernal);

//Copies the blank SD card image to Output/SDCard.img, the system card the emulator boots: \OS\INIT.EXE (HCP65/Init) and
//\OS\SHELL.EXE (HCP65/Shell), the programs, the drivers, the console's font, sprites' images (TestKernalMakeSprites),
//the maths tables and \HELLO.TXT.  It has no \OS\STARTUP.TXT: the kernal runs INIT.EXE.
bool TestKernalPutSystemFiles(void);

//The console's font (an SFT container of 256 transparent images of 8 by 16: SupportLib/SFTCommon.h) as each glyph's 16
//rows, a row a byte with its leftmost pixel bit 7.
bool TestConsoleReadFont(uint8* puiFont);

//What the Video Board shows, read back a cell at a time, each row a line without its trailing spaces.  False if it
//isn't showing 80 by 30 text.
bool TestConsoleScreen(STestConsole* psConsole, CChars* pszScreen);

//Runs the machine until szText is on the screen, which is then in *pszScreen.  False if it isn't in
//TEST_HCP65_SHELL_MAX_RUNS.
bool TestConsoleRunUntil(STestConsole* psConsole, const char* szText, CChars* pszScreen);

//szText typed on the keyboard, a key at a time: lower case letters, digits, spaces, '\\', '.' and '\r' (Enter).
void TestConsoleType(STestConsole* psConsole, const char* szText);

//Output/STAGE.SFT (TestKernalMakeSprites), to free; NULL if it can't be read.
uint8* TestSpritesReadStage(void);

//The screen's last frame, and where Maki is in it (TestSpritesFindMaki).
bool TestSpritesFrame(STestConsole* psConsole, const uint8* puiStage, int* piLeft, int* piRight);

//How many of the flower's pixels (Output/FLOWER.SFT, a transparent SFT image, at its place on the screen) the frame
//shows as the stage, and in *piPixels how many it has; -1 if it can't be read.  All of them is the flower in front of
//whatever was drawn there.
int TestSpritesFlowerShown(const uint32* puiFrame, const uint8* puiStage, int* piPixels);

//sprites typed at the prompt, and its picture checked: black, with the stage from y 40 (Sprites.cpp) and Maki standing
//on it in the middle.  It is left running, waiting for Escape: a key that isn't doesn't end it.
void TestConsoleSprites(STestConsole* psConsole, const uint8* puiStage, bool bGraphics);


//The boards' kernal tests (TestHCP65KernalUART.cpp and the others), which TestHCP65Kernal runs.
void TestHCP65KernalUART(STestKernal* psKernal);
void TestHCP65KernalVIA(STestKernal* psKernal);
void TestHCP65KernalCoprocessor(STestKernal* psKernal);
bool TestKernalPutCoprocessorFiles(const char* szCard, const char* szHostPath, const char* szHost, const char* szProgram, const char* szProgramImage, const char* szProgramPath, const char* szDriver, const char* szDriverPath);
bool TestKernalPutTables(const char* szImage);
bool TestKernalReadTables(uint8* puiDest);
bool TestKernalMakeCoprocessorImage(const char* szProject, const char* szFile, bool bMathTables);
void TestHCP65KernalCoprocessorMatrix(STestKernal* psKernal);
void TestHCP65KernalCoprocessorTemplate(STestKernal* psKernal);
void TestHCP65KernalCoprocessorKernal(STestKernal* psKernal);
void TestHCP65KernalCoprocessorDebug(STestKernal* psKernal);
void TestHCP65KernalCoprocessorShare(STestKernal* psKernal);
void TestHCP65KernalDRGView(STestKernal* psKernal);
void TestHCP65KernalPS2(STestKernal* psKernal);
void TestHCP65KernalMouse(STestKernal* psKernal);
void TestHCP65KernalPointer(STestKernal* psKernal);
void TestHCP65KernalPointerDrawn(STestKernal* psKernal);
void TestHCP65KernalPointerFull(STestKernal* psKernal);
void TestHCP65KernalPointerFollow(STestKernal* psKernal);
void TestHCP65KernalWindow(STestKernal* psKernal);
//The window palette's edges of smooth text, as a frame's pixels have them, read from the Video Board while the window
//palette is loaded (a program that ends gives the console its own); and how many pixels of a 640 by 480 frame's 320 by
//240 picture, in the rectangle from xStart, yStart to xEnd, yEnd (not included), are one of them.
#define TEST_KERNAL_EDGE_COLOURS	192		//256 - VIDEO_WINDOW_FIRST_EDGE.
void TestKernalWindowEdgeColours(CHCP65VideoBoard* pcVideo, uint32* puiEdgeColours);
uint32 TestKernalWindowEdges(const uint32* puiEdgeColours, uint32* puiFrame, int xStart, int yStart, int xEnd, int yEnd);
void TestHCP65KernalVideo(STestKernal* psKernal);
void TestHCP65KernalBlitter(STestKernal* psKernal);
void TestHCP65KernalLCD(STestKernal* psKernal);
void TestHCP65KernalFull(STestKernal* psKernal);
void TestHCP65KernalCodabase(STestKernal* psKernal);

class CHCP65Machine;

//What watches a Mainboard Full machine that TestKernalRunFull runs: Attach is given it as it starts (pacHCP65 its
//HCP65_MAINBOARD_MAX_PROCESSORS processors, those that aren't fitted not made), Run takes the place of
//CHCP65Machine::Run, and Detach is told before the machine is killed, to take out what it plugged into it.
class CTestKernalFullWatch
{
public:
	virtual void	Attach(CHCP65Mainboard* pcMainboard, CHCP65* pacHCP65) =0;
	virtual void	Run(CHCP65Machine* pcMachine, uint64 uiCycles) =0;
	virtual void	Detach(void) {}
};


//Boots szMachine, a Mainboard Full whose MPU0 has the SD Card Board in socket 3 and the UART Board in 4 and whose MPU1,
//if it is fitted, has a UART Board in 16, until MPU0's start up program has exited, what it wrote to the console ("console
//uart") going to pfFile: its exit code, every processor asserted to have run without contention.  iMaxRuns is the most it
//takes, of TEST_UART_RUN_CYCLES.
//pcWatch runs the machine, if it isn't NULL.
uint16 TestKernalRunFull(STestKernal* psKernal, const char* szMachine, FILE* pfFile, int iMaxRuns, CTestKernalFullWatch* pcWatch);
void TestHCP65KernalCopies(STestKernal* psKernal);
void TestHCP65KernalSharedCopies(STestKernal* psKernal);
void TestHCP65KernalFullDebug(STestKernal* psKernal);


#endif // __TEST_HCP65_KERNAL_H__

