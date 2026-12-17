#ifndef __HCP65_EMULATOR_H__
#define __HCP65_EMULATOR_H__


//Relative to the emulator's directory (HCP65Emulator/HCP65Emulator), as Visual Studio runs it.  TestHCP65Lib's
//TestHCP65Kernal builds the boot loader's ROM, and the SD card images the machine descriptions name (copies of the blank
//Input/SDCard.img with the kernal, \OS\OS.SYS, and the programs on them), into its Output: run it first.
#define HCP65_EMULATOR_BOOT_ROM			"../TestHCP65Lib/TestHCP65Lib/Output/Boot.rom"
#define HCP65_EMULATOR_MACHINE			"Machines/Mainboard.xml"	//The boards (CHCP65Mainboard) without --machine.
#define HCP65_EMULATOR_ARGUMENT_MACHINE	"--machine"		//The mainboard description: which boards are in which sockets.
#define HCP65_EMULATOR_ARGUMENT_FILL	"--fill-memory"	//Fill mode (CHCP65::SetMemoryFill): memory nothing wrote reads $CC.
#define HCP65_EMULATOR_ARGUMENT_EXIT	"--exit-when-done"	//Close once the start up program and all it ran have ended, with its exit code.
#define HCP65_EMULATOR_ARGUMENT_KEEP	"--keep-card"	//A file the first SD Card Board's card 0 is written to as the emulator closes.
#define HCP65_EMULATOR_ARGUMENT_FAST	"--fast"		//The HCP65 runs as fast as the host can, not at its clock rate.
#define HCP65_EMULATOR_ARGUMENT_GDI		"--gdi"			//The window drawn and presented through GDI (X11Lib on Linux), not Vulkan.
#define HCP65_EMULATOR_SNES_MAPPINGS	"SNESMappings.xml"	//The SNES controllers' key mappings (CSNESKeys).
#define HCP65_EMULATOR_CONTROLLER_WIDTH	180		//Pixels, a controller's combo box,
#define HCP65_EMULATOR_CONTROLLER_GAP	24		//and between the LCD and them.


#include "StandardLib/Object.h"
#include "StandardLib/Pointer.h"
#include "InputLib/Input.h"
#include "InputLib/NativeInput.h"
#include "WindowLib/Window.h"
#include "WindowLib/MenuBar.h"
#include "WindowLib/WindowInputSource.h"
#include "WindowLib/ComponentInput.h"
#include "WindowLib/NativeWindowFactory.h"
#include "WindowLib/NativeSoundFactory.h"
#include "HCP65Lib/HCP65.h"
#include "HCP65Lib/HCP65PS2Keyboard.h"
#include "HCP65Lib/HCP65PS2Mouse.h"
#include "HCP65Lib/HCP65UARTPrinter.h"
#include "EmulatorLib/EmulatorScreenDraw.h"
#include "HCP65LCDDraw.h"
#include "WindowLib/ComboBox.h"
#include "WindowLib/GridContainer.h"
#include "HCP65Lib/HCP65Mainboard.h"
#include "HCP65Lib/HCP65Machine.h"
#include "FileMenuListener.h"
#include "HCP65MenuListener.h"
#include "BoardConfigurationDialog.h"
#include "EmulatorLib/SNESMappingDialog.h"
#include "EmulatorLib/SNESKeys.h"
#include "HCP65SoundVoice.h"
#include "HCP65EmulatorTick.h"
#include "EmulatorDebugLib/EmulatorDebugger.h"
#include "HCP65Lib/HCP65DebugTarget.h"
#include "HCP65EmulatorRunner.h"


//The emulator: the HCP65 (its boot loader's ROM, and the boards HCP65_EMULATOR_MACHINE or --machine's description puts in its
//sockets; --card's image replaces the first SD Card Board's card in its card socket 0, and --keep-card writes what the
//HCP65 made of that card to a file of its own as the emulator closes, the card's file left as it was) in a window with
//a menu bar, and
//the input that drives it.  The first Sound Board is heard.  HCP65EmulatorRun makes it, adds it to the root, runs it and
//removes it from the root.  The command line can make it debuggable (CEmulatorDebugger).  The HCP65 runs on a
//thread of its own (CHCP65EmulatorRunner) while the window shows, and anything else that changes it pauses that first.
//
//A keyboard (CHCP65PS2Keyboard) is plugged into port 1 of the first PS2 Board, if there is one, and a mouse
//(CHCP65PS2Mouse) into port 2: while there is a picture the mouse moves as far as the host's pointer does in it (the
//picture's nearest pixel while the pointer is outside it), and while the kernal shows its pointer the mouse keeps it
//under the host's (CHCP65PS2Mouse::Follow, from MPU0's debug port), which isn't shown over the picture then
//(UpdatePointer); the host's buttons and wheel are its.  The HCP65's screen shows the first Video Board's picture (CEmulatorScreenDraw); it takes the host's keys while it has
//the focus, which it has from the start, and gives each going down and up to the keyboard, and to a SNES controller
//whose keys have it (CSNESKeys) as well: a program reading a controller sees its keys typed too.  Under it, while
//there is an LCD and SNES Board, is the first one's display (CHCP65LCDDraw) with a combo box for each of its
//controllers to its right: the controller's key mapping, or that it isn't plugged in.  Choosing one writes the
//description, with the board, and gives the screen the focus back; the HCP65 isn't reset.  The key mappings are read
//from HCP65_EMULATOR_SNES_MAPPINGS as the emulator starts (the three it has without it otherwise); the HCP65 menu's SNES
//Key Mappings makes or changes one, over a picture of the controller, and on OK writes them all there.
//
//The HCP65 menu's Board Configuration changes the boards: on OK the description is written and the HCP65 is reset.  It
//runs on while the dialog is up.
//Design page: Docs/hcp65/design/emulator.md
class CHCP65EmulatorApp : public CObject
{
CONSTRUCTABLE(CHCP65EmulatorApp);
DESTRUCTABLE(CHCP65EmulatorApp);
protected:
	CHCP65					mcHCP65;
	CHCP65Mainboard			mcMainboard;
	CHCP65					macOthers[HCP65_MAINBOARD_MAX_PROCESSORS - 1];	//Mainboard Full's MPU1 and MPU2.
	CHCP65Machine			mcMachine;
	bool					mbMachine;		//Mainboard Full: mcMachine runs mcHCP65 and the others fitted.
	CHCP65DebugTarget		mcDebugTarget;
	CEmulatorDebugger		mcDebugger;
	CHCP65EmulatorRunner	mcRunner;
	Ptr<CWindow>			mpWindow;
	Ptr<CMenuBar>			mpMenuBar;
	CFileMenuListener		mcFileMenuListener;
	CHCP65MenuListener		mcHCP65MenuListener;
	Ptr<CHCP65EmulatorTick>	mpTick;
	Ptr<CHCP65SoundVoice>	mpSoundVoice;
	Ptr<CWindowTheme>		mpTheme;
	SDialogLook				msDialogLook;
	Ptr<CBoardConfigurationDialog>	mpBoardDialog;	//While it's shown.
	Ptr<CBoardSceneDraw>	mpBoardScene;	//Made when the dialog is first shown and kept, as it holds the models; the dialog switches its mainboard.  NULL if no mainboard has a model.
	CChars					mszMachine;		//The mainboard description the boards were read from.
	CChars					mszKeepCard;	//--keep-card's file, or empty.
	Ptr<CInput>				mpInput;
	Ptr<CWindowInputSource>	mpInputSource;
	CComponentInput			mcComponentInput;
	CHCP65PS2Keyboard		mcKeyboard;
	CHCP65PS2Mouse			mcMouse;
	CSNESKeys				mcSNESKeys;		//The host's keys on the first LCD and SNES Board's controllers.
	CHCP65UARTPrinter		mcUARTPrinter;	//What the first UART Board's TTL port sends, to standard output.
	Ptr<CSNESMappingDialog>		mpMappingDialog;	//While it's shown.
	Ptr<CEmulatorScreenDraw>	mpScreenDraw;
	Ptr<CHCP65LCDDraw>		mpLCDDraw;		//The first LCD and SNES Board's display, under the screen,
	Ptr<CGridContainer>		mpLCDRow;		//in this row with the controllers' combo boxes to its right.
	Ptr<CComboBox>			mapControllers[SNES_CONTROLLERS];
	Ptr<CGridContainer>		mpMain;
	Ptr<CCanvas>			mpScreen;
	SInt32Vec2				msPointer;		//Where the host's pointer last was over mpScreen,
	bool					mbPointer;		//once it has been.
	bool					mbLCDRowShown;
	bool					mbFillingControllers;	//The combo boxes' items are being put in, not chosen.
	bool					mbValid;
	bool					mbInputs;  //The menu listener and the component input are initialised.

public:
	void	Init(void);
	bool	Setup(CNativeWindowFactory* pcNativeFactory, CNativeSoundFactory* pcSoundFactory, CNativeInput* pcNativeInput, const char* szInputDirectory, int argc, char* argv[]);
	void	Class(void) override;
	void	Free(void) override;

	bool	Save(CObjectWriter* pcFile) override;
	bool	Load(CObjectReader* pcFile) override;

	bool	Run(void);
	int		GetExitCode(void);

	void	ShowBoardConfiguration(void);
	void	ShowSNESMappings(void);
	void	UpdatePointer(void);

protected:
	void	KeepCard(void);
	void	ChangeBoards(EHCP65Mainboard eMainboard, const char** aszTypes, const bool* abFitted, const uint8* auiBreakouts);
	void	TakeDownMachine(void);
	CHCP65*	GetProcessor(int iProcessor);
	void	PlugInDevices(void);
	bool	SetUpMachine(void);
	void	MakeLCDRow(void);
	void	ShowLCDRow(void);
	void	FillControllers(void);
	void	ControllerChosen(CComboBox* pcCombo);
	void	WriteMachine(void);
	void	KeyDownAction(SComponentInputEvent* psEvent);
	void	KeyUpAction(SComponentInputEvent* psEvent);
	bool	MouseButton(const char* szName, bool bDown);
	void	MovementAction(SComponentInputEvent* psEvent);
	void	WheelAction(SComponentInputEvent* psEvent);
};


bool HCP65EmulatorRun(CNativeWindowFactory* pcNativeFactory, CNativeSoundFactory* pcSoundFactory, CNativeInput* pcNativeInput, const char* szInputDirectory, int argc, char* argv[], int* piExitCode);


#endif // __HCP65_EMULATOR_H__
