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


#define BOARD_CONFIGURATION_EMPTY		"Empty"		//A socket with no board, in its combo box.
#define BOARD_CONFIGURATION_FRAME_MS	50			//Between one picture and the next.
#define BOARD_CONFIGURATION_TURN_MS		30000		//How long the mainboard takes to go right round.
#define BOARD_CONFIGURATION_SIDE_SPACE	160			//Each side of the picture and the rows when the dialog opens.
#define BOARD_CONFIGURATION_ALL_BREAKOUTS	0x0F	//GetBreakouts: every VIA Breakout fitted.


//Which mainboard, and which board is in each of its device sockets: a combo box for each, of the boards that fit it and
//Empty, starting at the board there now, under a turning picture of the mainboard with what's chosen in its sockets, if
//it has one.  It only asks: GetTypes is what was chosen, for each processor's CHCP65Mainboard::ChangeBoards.
//
//The dialog is laid out for one mainboard, eMainboard, which may not be the one the machine has yet.  Choosing another
//in the Mainboard combo box closes it (IsMainboardChanged, GetChosenMainboard), for the emulator to show it again laid
//out for that one, nothing changed meanwhile; a socket starts at the board in the same processor's socket now, if the
//mainboard has it.  On Mainboard Full each processor's sockets follow its own divider, and MPU1's and MPU2's a check box
//for whether the processor is fitted (GetFitted).
//
//While a socket's combo box has the VIA Board, a check box for each of its VIA Breakouts is beside it (AB/CD is breakout
//0), starting at the breakouts of the VIA Board in the socket now, or all four.  At least one stays ticked: unticking
//the last ticks it again.  GetBreakouts is what was ticked.  They go beside the combo box, not under it, as the dialog's
//height is set when it is shown.
//
//The picture's models are read while the dialog is up, on threads of the scene's (CBoardSceneDraw), as each can take
//seconds the first time: a board appears in its socket when its model has been read, and the dialog answers meanwhile.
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
	Ptr<CForm>				mpRows;			//The middle column: the picture, the mainboard, then (but on Mainboard Full) a socket's label and combo box a row, its VIA Breakouts the row's right part.
	Ptr<CForm>				mapProcessorRows[2];	//Mainboard Full's two columns of sockets under mpRows: MPU0's, then MPU1's and MPU2's.
	Ptr<CForm>				mpSocketRows;	//The form AddProcessor and AddSocket add to.
	CArray<CForm>			maComboForms;	//Each combo box's form.
	CArray<CComboBox>		maCombos;		//One for each of the mainboard's sockets, in the order of the rows.
	CArrayInt				maiComboSockets;	//Each combo box's socket.
	CArrayInt				maiComboProcessors;	//And its processor.
	Ptr<CComboBox>			mpMainboardCombo;
	Ptr<CCheckBox>			mapFitted[HCP65_MAINBOARD_MAX_PROCESSORS];	//MPU1's and MPU2's on Mainboard Full, else NULL.
	EHCP65Mainboard			meMainboard;		//The mainboard laid out.
	EHCP65Mainboard			meChosenMainboard;	//The one chosen in the Mainboard combo box.
	CArrayInt				maiComboRows;		//Each combo box's row of mpRows (CForm::AddRow's).
	CArray<CGridContainer>	maBreakouts;		//Each combo box's breakouts' check boxes, in column 2 of its row while it has the VIA Board.
	CArrayInt				maiBreakoutsShown;	//Each combo box's breakouts are in mpRows.
	CArray<CCheckBox>		maBreakoutBoxes;	//HCP65_VIA_NUM_BREAKOUTS for each combo box.
	CHCP65Mainboard*		mpcMainboard;
	Ptr<CCanvas>			mpSceneCanvas;
	Ptr<CBoardSceneDraw>	mpScene;		//NULL for no picture.
	int64					miStartTime;	//When the mainboard started turning, -1 before it has.

public:
	void		Init(Ptr<CWindow> pOwner, SDialogLook* psLook, CHCP65Mainboard* pcMainboard, Ptr<CBoardSceneDraw> pScene, EHCP65Mainboard eMainboard);
	void		Class(void) override;
	void		Free(void) override;

	bool		Save(CObjectWriter* pcFile) override;
	bool		Load(CObjectReader* pcFile) override;

	bool		Show(void);
	void		GetTypes(const char** aszTypes);
	void		GetFitted(bool* abFitted);
	uint8		GetBreakouts(int iProcessor, int iSocket);
	bool		IsMainboardChanged(void);
	EHCP65Mainboard	GetChosenMainboard(void);

	void		TickScene(void);

protected:
	void		AddMainboard(void);
	void		AddProcessor(int iProcessor);
	void		AddSocket(int iProcessor, int iSocket);
	void		MainboardChosen(void);
	void		AddSideSpace(Ptr<CGridContainer> pGrid, int iColumn);
	void		AddBreakouts(int iProcessor, int iSocket);
	void		ShowBreakouts(void);
	void		GetStacks(const char** aszTypes, bool* abStacks);
	void		BreakoutChanged(CCheckBox* pcBox);
};


#endif // __BOARD_CONFIGURATION_DIALOG_H__
