#ifndef __BOARD_CONFIGURATION_DIALOG_H__
#define __BOARD_CONFIGURATION_DIALOG_H__
#include "StandardLib/Array.h"
#include "BaseLib/ArrayInt.h"
#include "WindowLib/Canvas.h"
#include "WindowLib/CheckBox.h"
#include "WindowLib/Dialog.h"
#include "WindowLib/GridContainer.h"
#include "HCP65Lib/HCP65Mainboard.h"
#include "HCP65Lib/HCP65VIA.h"
#include "BoardScene.h"
#include "BoardSpin.h"


#define BOARD_CONFIGURATION_EMPTY		"Empty"		//A socket with no board, in its combo box.
#define BOARD_CONFIGURATION_FRAME_MS	50			//Between one picture and the next,
#define BOARD_CONFIGURATION_FAST_FRAME_MS	16		//and while it's held or turning fast.
#define BOARD_CONFIGURATION_SIDE_SPACE	160			//Each side of the picture and the rows when the dialog opens.
#define BOARD_CONFIGURATION_ALL_BREAKOUTS	0x0F	//GetBreakouts: every VIA Breakout fitted.


//Which mainboard, and which board is in each of its device sockets: a combo box for each, of the boards that fit it and
//Empty, starting at the board there now, under a turning picture of the mainboard with what's chosen in its sockets, if
//it has one.  It only asks: GetTypes is what was chosen, for each processor's CHCP65Mainboard::ChangeBoards.
//
//It starts laid out for the machine's mainboard.  Choosing another in the Mainboard combo box lays the dialog out again
//for that one, where it is (CDialog::Fit), the choices so far kept for each processor's sockets (a socket the other
//mainboard hasn't got keeps its choice for when it's chosen again); GetMainboard is the one chosen.  On Mainboard Full
//each processor's sockets follow its own divider, and MPU1's and MPU2's a check box for whether the processor is fitted
//(GetFitted).
//
//While a socket's combo box has the VIA Board, a check box for each of its VIA Breakouts is beside it (AB/CD is breakout
//0), starting at the breakouts of the VIA Board in the socket now, or all four.  At least one stays ticked: unticking
//the last ticks it again.  GetBreakouts is what was ticked.  On Mainboard Full, whose columns are too narrow for them
//beside it, they are in a row of their own under it, and the dialog grows if its column has no room left for that.
//
//The picture's models are read while the dialog is up, on threads of the scene's (CBoardSceneDraw), as each can take
//seconds the first time: a board appears in its socket when its model has been read, and the dialog answers meanwhile.
//
//The left button holds the picture: it stops turning, and turns with the pointer until it's let go, from when it slows (or
//gets going again) to its own slow turn (CBoardSpin).
//
//The picture and the rows are in a column of BOARD_SCENE_WIDTH in the middle of the dialog, with what's left over shared out
//either side, so they keep their size however wide the dialog is.  Mainboard Full's sockets are in two such columns under
//it, MPU0's and then MPU1's and MPU2's, side by side in the same width, so the dialog fits a screen 1000 pixels high.
//
//A dialog is an object: make it with OMalloc and keep it in the root, or an object that is, while it's shown.
class CBoardConfigurationDialog : public CObject
{
CONSTRUCTABLE(CBoardConfigurationDialog);
DESTRUCTABLE(CBoardConfigurationDialog);
protected:
	Ptr<CDialog>			mpDialog;
	Ptr<CForm>				mpRows;			//The middle column: the picture, the mainboard, then (but on Mainboard Full) a socket's label and combo box a row, its VIA Breakouts the row's right part (Mainboard Full's the row under).
	Ptr<CForm>				mapProcessorRows[2];	//Mainboard Full's two columns of sockets under mpRows: MPU0's, then MPU1's and MPU2's.
	Ptr<CGridContainer>		mpColumns;		//The side spaces, mpRows, and mpProcessors under it while Mainboard Full is chosen.
	Ptr<CGridContainer>		mpProcessors;	//mapProcessorRows side by side.
	bool					mbProcessorsShown;
	Ptr<CForm>				mpSocketRows;	//The form AddProcessor and AddSocket add to.
	CArray<CForm>			maComboForms;	//Each combo box's form.
	CArray<CComboBox>		maCombos;		//One for each of the mainboard's sockets, in the order of the rows.
	CArrayInt				maiComboSockets;	//Each combo box's socket.
	CArrayInt				maiComboProcessors;	//And its processor.
	Ptr<CComboBox>			mpMainboardCombo;
	Ptr<CCheckBox>			mapFitted[HCP65_MAINBOARD_MAX_PROCESSORS];	//MPU1's and MPU2's on Mainboard Full, else NULL.
	EHCP65Mainboard			meMainboard;		//The mainboard chosen and laid out.
	const char*				maszChosen[BOARD_SCENE_NUM_TYPES];	//Each processor's sockets' boards as last chosen (CHCP65Mainboard's names), NULL for empty.
	uint8					mauiBreakouts[BOARD_SCENE_NUM_TYPES];	//And their VIA Breakouts.
	bool					mabFitted[HCP65_MAINBOARD_MAX_PROCESSORS];	//And whether MPU1 and MPU2 are fitted.
	int32					miWidth;		//What the dialog was shown at, kept when it is laid out again.
	bool					mbSceneShown;	//The chosen mainboard has a model, and mpScene shows it.
	CArrayInt				maiComboRows;		//Each combo box's row of mpRows (CForm::AddRow's).
	CArray<CGridContainer>	maBreakouts;		//Each combo box's breakouts' check boxes, shown while it has the VIA Board.
	CArrayInt				maiBreakoutRows;	//The row of its form they have to themselves on Mainboard Full, -1 for the right part of the combo box's.
	CArrayInt				maiBreakoutsShown;	//Each combo box's breakouts are shown.
	CArray<CCheckBox>		maBreakoutBoxes;	//HCP65_VIA_NUM_BREAKOUTS for each combo box.
	CHCP65Mainboard*		mpcMainboard;
	Ptr<CCanvas>			mpSceneCanvas;
	Ptr<CBoardSceneDraw>	mpScene;		//NULL for no picture.
	CBoardSpin				mcSpin;			//How the mainboard turns.

public:
	void		Init(Ptr<CWindow> pOwner, SDialogLook* psLook, CHCP65Mainboard* pcMainboard, Ptr<CBoardSceneDraw> pScene);
	void		Class(void) override;
	void		Free(void) override;

	bool		Save(CObjectWriter* pcFile) override;
	bool		Load(CObjectReader* pcFile) override;

	bool		Show(void);
	void		GetTypes(const char** aszTypes);
	void		GetFitted(bool* abFitted);
	uint8		GetBreakouts(int iProcessor, int iSocket);
	EHCP65Mainboard	GetMainboard(void);

	void		TickScene(void);

protected:
	void		ScenePressed(int x, int y);
	void		SceneLetGo(int x, int y);
	void		SceneDragged(int x, int y);
	void		SceneReleased(int x, int y);
	void		AddMainboard(void);
	void		AddProcessor(int iProcessor);
	void		AddSocket(int iProcessor, int iSocket);
	void		MainboardChosen(void);
	void		MainboardChanged(void);
	EHCP65Mainboard	ChosenMainboard(void);
	void		InitChoices(void);
	void		KeepChoices(void);
	void		RemoveRows(void);
	void		RemoveEvents(void);
	void		LayOut(void);
	static const char*	KnownType(const char* szType);
	void		AddSideSpace(Ptr<CGridContainer> pGrid, int iColumn);
	void		AddBreakouts(int iProcessor, int iSocket);
	void		BoardChosen(void);
	void		FitRows(void);
	bool		ShowBreakouts(void);
	void		GetStacks(const char** aszTypes, bool* abStacks);
	void		BreakoutChanged(CCheckBox* pcBox);
};


#endif // __BOARD_CONFIGURATION_DIALOG_H__
