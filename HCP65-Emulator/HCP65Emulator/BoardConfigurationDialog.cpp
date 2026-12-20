#include <stdio.h>
#include <string.h>
#include "BaseLib/StringHelper.h"
#include "BaseLib/Timer.h"
#include "StandardLib/ClassDefines.h"
#include "StandardLib/Objects.h"
#include "WindowLib/ClearCanvasDraw.h"
#include "WindowLib/FillContainer.h"
#include "WindowLib/Label.h"
#include "HCP65Lib/HCP65Coprocessor.h"
#include "BoardConfigurationDialog.h"


//The order of the rows, which is the order of the sockets along the Small Mainboard: 3 and 4, then 18, 19, 17 and 16.  The
//sockets it hasn't got are skipped.  Any socket the Small Mainboard or the Any mainboard can have must be here.
static const int gaiBoardConfigurationSockets[] = { 2, 3, 4, 5, 6, 7, 18, 19, 17, 16 };

//Mainboard Full's, each processor's along the mainboard in the same direction.
static const int gaiBoardConfigurationFullSockets[] = { 3, 4, 5, 18, 6, 19, 17, 16 };
static const int gaiBoardConfigurationFullMPU1Sockets[] = { 17, 16 };
static const int gaiBoardConfigurationFullMPU2Sockets[] = { 16, 17 };

//The Mainboard combo box's items: Any only when the machine has it.
static const char*		gaszBoardConfigurationMainboards[] = { "Small", "Full", "Any" };
static const EHCP65Mainboard	gaeBoardConfigurationMainboards[] = { HMB_Small, HMB_Full, HMB_Any };


//////////////////////////////////////////////////////////////////////////
//
// The mainboard isn't held, and its boards start the choices.  pScene can
// be NULL, for no picture; it is switched to whichever mainboard is
// chosen, and shown while that one has a model.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::Init(Ptr<CWindow> pOwner, SDialogLook* psLook, CHCP65Mainboard* pcMainboard, Ptr<CBoardSceneDraw> pScene)
{
	Ptr<CCanvas>		pGap;
	Ptr<CGridContainer>	pColumn;
	Ptr<CFillContainer>	pUnder;
	size				i;
	int					iProcessor;

	PreInit();

	meMainboard = pcMainboard->GetType();
	for (iProcessor = 0; iProcessor < HCP65_MAINBOARD_MAX_PROCESSORS; iProcessor++)
	{
		mapFitted[iProcessor] = NULL;
	}
	maCombos.Init();
	maiComboSockets.Init();
	maiComboProcessors.Init();
	maiComboRows.Init();
	maBreakouts.Init();
	maiBreakoutRows.Init();
	maiBreakoutsShown.Init();
	maBreakoutBoxes.Init();
	mpcMainboard = pcMainboard;
	mpScene = pScene;
	mcSpin.Init();
	miWidth = 0;
	mbSceneShown = false;
	InitChoices();
	OMallocHeld<CDialog>(mpDialog, pOwner, psLook, "Board Configuration");

	OMallocHeld<CForm>(mpRows, mpDialog->GetWindow(), psLook);
	mpRows->SetDesiredSize(BOARD_SCENE_WIDTH, -1);
	mpRows->SetAlignment(CSH_Center, CSV_Top);

	OMallocHeld<CGridContainer>(mpColumns, mpDialog->GetWindow());
	mpColumns->SetAlignment(CSH_Stretch, CSV_Top);
	AddSideSpace(mpColumns, 0);
	mpColumns->AddComponent(mpRows, 1, 0);
	AddSideSpace(mpColumns, 2);
	mpDialog->AddEditor(NULL, mpColumns);
	mpSocketRows = mpRows;
	maComboForms.Init();

	//Mainboard Full's two columns of sockets, under mpRows while it's chosen.  What the taller needs over the other is
	//under the other's rows, so both start at the top.
	OMallocHeld<CGridContainer>(mpProcessors, mpDialog->GetWindow());
	mpProcessors->SetAlignment(CSH_Center, CSV_Top);
	for (i = 0; i < 2; i++)
	{
		mapProcessorRows[i] = OMalloc<CForm>(mpDialog->GetWindow(), psLook);
		mapProcessorRows[i]->SetDesiredSize((BOARD_SCENE_WIDTH - psLook->pcTheme->GetMetric(TM_DialogLabelGap) * 2) / 2, -1);
		mapProcessorRows[i]->SetAlignment(CSH_Left, CSV_Top);
		pColumn = OMalloc<CGridContainer>(mpDialog->GetWindow());
		pColumn->AddComponent(mapProcessorRows[i], 0, 0);
		pUnder = OMalloc<CFillContainer>(mpDialog->GetWindow());
		pUnder->SetDesiredSize(1, 0);
		pColumn->AddComponent(pUnder, 0, 1, 1, 1, 0, 1);
		mpProcessors->AddComponent(pColumn, (int)i * 2, 0);
	}
	pGap = OMalloc<CCanvas>(mpDialog->GetWindow(), OMalloc<CClearCanvasDraw>(psLook->pcTheme->GetColour(TC_DialogBackground)));
	pGap->SetDesiredSize(psLook->pcTheme->GetMetric(TM_DialogLabelGap) * 2, 1);
	mpProcessors->AddComponent(pGap, 1, 0);
	mbProcessorsShown = false;

	if (pScene.IsNotNull())
	{
		OMallocHeld<CCanvas>(mpSceneCanvas, mpDialog->GetWindow(), pScene);
		mpSceneCanvas->SetAlignment(CSH_Center, CSV_Center);
		mpSceneCanvas->SetCursor(NC_Hand);
		mpSceneCanvas->SetCanGetFocus(true);  //Only what has the focus can be dragged (CFocus::StartDrag).
		mpSceneCanvas->AddInputAction(CIC_ActivateComponent, this, &CBoardConfigurationDialog::ScenePressed)->SetKeepsLayout(true);
		mpSceneCanvas->AddInputAction(CIC_ExecuteComponent, this, &CBoardConfigurationDialog::SceneLetGo)->SetKeepsLayout(true);
		mpSceneCanvas->AddInputAction(CIC_ContDragSelect, this, &CBoardConfigurationDialog::SceneDragged)->SetKeepsLayout(true);
		mpSceneCanvas->AddInputAction(CIC_StopDragSelect, this, &CBoardConfigurationDialog::SceneReleased)->SetKeepsLayout(true);
		mpDialog->SetTicker(this, &CBoardConfigurationDialog::TickScene);
	}
	LayOut();

	PostInit();
}


//////////////////////////////////////////////////////////////////////////
//
// The choices start as the mainboard's boards: each processor's sockets,
// whether it's fitted, and each VIA Board's breakouts.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::InitChoices(void)
{
	CHCP65VIABoard*	pcVIA;
	const char*		szType;
	int				iProcessor;
	int				iSocket;
	int				iIndex;
	int				i;

	for (iProcessor = 0; iProcessor < HCP65_MAINBOARD_MAX_PROCESSORS; iProcessor++)
	{
		mabFitted[iProcessor] = (iProcessor == 0) || ((meMainboard == HMB_Full) && mpcMainboard->IsFitted(iProcessor));
		for (iSocket = 0; iSocket < HCP65_NUM_DEVICE_SLOTS; iSocket++)
		{
			iIndex = iProcessor * HCP65_NUM_DEVICE_SLOTS + iSocket;
			maszChosen[iIndex] = NULL;
			mauiBreakouts[iIndex] = BOARD_CONFIGURATION_ALL_BREAKOUTS;
			szType = mpcMainboard->GetBoardType(iSocket, iProcessor);
			if (szType == NULL)
			{
				continue;
			}
			maszChosen[iIndex] = KnownType(szType);
			if (StringCompare(szType, HCP65_VIA_BOARD_NAME) == 0)
			{
				pcVIA = (CHCP65VIABoard*)mpcMainboard->GetBoard(iSocket, iProcessor);
				mauiBreakouts[iIndex] = 0;
				for (i = 0; i < HCP65_VIA_NUM_BREAKOUTS; i++)
				{
					if (pcVIA->HasBreakout(i))
					{
						mauiBreakouts[iIndex] |= (uint8)(1 << i);
					}
				}
				if (mauiBreakouts[iIndex] == 0)
				{
					mauiBreakouts[iIndex] = BOARD_CONFIGURATION_ALL_BREAKOUTS;
				}
			}
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// CHCP65Mainboard's own name for szType, which outlasts the dialog and any
// board; NULL if it's none of them.
//
//////////////////////////////////////////////////////////////////////////
const char* CBoardConfigurationDialog::KnownType(const char* szType)
{
	size	i;

	for (i = 0; i < CHCP65Mainboard::NumBoardTypes(); i++)
	{
		if (StringCompare(szType, CHCP65Mainboard::GetBoardTypeName(i)) == 0)
		{
			return CHCP65Mainboard::GetBoardTypeName(i);
		}
	}
	return NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// The rows' choices kept, for the rows made next: the sockets', MPU1's and
// MPU2's Processor Board check boxes and the VIA Breakouts.  A socket or a
// processor without a row now keeps what it had.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::KeepChoices(void)
{
	const char*	aszTypes[BOARD_SCENE_NUM_TYPES];
	size		uiCombo;
	int			iIndex;
	int			iProcessor;

	GetTypes(aszTypes);
	for (uiCombo = 0; uiCombo < maCombos.NumElements(); uiCombo++)
	{
		iProcessor = maiComboProcessors.GetValue(uiCombo);
		iIndex = iProcessor * HCP65_NUM_DEVICE_SLOTS + maiComboSockets.GetValue(uiCombo);
		maszChosen[iIndex] = aszTypes[iIndex];
		mauiBreakouts[iIndex] = GetBreakouts(iProcessor, maiComboSockets.GetValue(uiCombo));
	}
	for (iProcessor = 1; iProcessor < HCP65_MAINBOARD_MAX_PROCESSORS; iProcessor++)
	{
		if (mapFitted[iProcessor].IsNotNull())
		{
			mabFitted[iProcessor] = mapFitted[iProcessor]->IsTicked();
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Every row taken out, and its components' events with it.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::RemoveRows(void)
{
	int		i;

	RemoveEvents();
	maCombos.RemoveAll();
	maComboForms.RemoveAll();
	maiComboSockets.Kill();
	maiComboSockets.Init();
	maiComboProcessors.Kill();
	maiComboProcessors.Init();
	maiComboRows.Kill();
	maiComboRows.Init();
	maBreakouts.RemoveAll();
	maiBreakoutRows.Kill();
	maiBreakoutRows.Init();
	maiBreakoutsShown.Kill();
	maiBreakoutsShown.Init();
	maBreakoutBoxes.RemoveAll();
	mpMainboardCombo = NULL;
	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		mapFitted[i] = NULL;
	}
	mpRows->RemoveAllRows();
	for (i = 0; i < 2; i++)
	{
		mapProcessorRows[i]->RemoveAllRows();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The rows for meMainboard, from the choices: the picture while the
// mainboard has a model, the Mainboard row, then its sockets (on Mainboard
// Full each processor's, in two columns under the rest).
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::LayOut(void)
{
	size	i;
	int		iProcessor;
	bool	bFull;

	RemoveRows();

	mbSceneShown = mpScene.IsNotNull() && CBoardSceneDraw::HasMainboardModel(meMainboard);
	if (mbSceneShown)
	{
		mpScene->SetMainboard(meMainboard);
		mpSceneCanvas->SetDesiredSize(BOARD_SCENE_WIDTH, mpScene->GetHeight());
		mpRows->AddRow(NULL, mpSceneCanvas);
	}
	AddMainboard();

	bFull = meMainboard == HMB_Full;
	if (bFull && !mbProcessorsShown)
	{
		mpColumns->AddComponent(mpProcessors, 1, 1);
	}
	else if (!bFull && mbProcessorsShown)
	{
		mpColumns->RemoveComponent(mpProcessors);
	}
	mbProcessorsShown = bFull;

	mpSocketRows = mpRows;
	if (bFull)
	{
		for (iProcessor = 0; iProcessor < HCP65_MAINBOARD_MAX_PROCESSORS; iProcessor++)
		{
			AddProcessor(iProcessor);
		}
	}
	else
	{
		for (i = 0; i < sizeof(gaiBoardConfigurationSockets) / sizeof(int); i++)
		{
			if (CHCP65Mainboard::HasSocket(meMainboard, 0, gaiBoardConfigurationSockets[i]))
			{
				AddSocket(0, gaiBoardConfigurationSockets[i]);
			}
		}
	}
	ShowBreakouts();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::Class(void)
{
	Transient();  //The UI is built by code: never saved.
	M_Pointer(mpDialog);
	M_Pointer(mpRows);
	M_Pointer(mapProcessorRows[0]);
	M_Pointer(mapProcessorRows[1]);
	M_Pointer(mpSocketRows);
	M_Embedded(maComboForms);
	M_Embedded(maCombos);
	U_Unknown(CArrayInt, maiComboSockets);
	U_Unknown(CArrayInt, maiComboProcessors);
	M_Pointer(mpMainboardCombo);
	M_Pointer(mapFitted[0]);
	M_Pointer(mapFitted[1]);
	M_Pointer(mapFitted[2]);
	U_Data(EHCP65Mainboard, meMainboard);
	M_Pointer(mpColumns);
	M_Pointer(mpProcessors);
	U_Bool(mbProcessorsShown);
	U_Bool(mbSceneShown);
	U_SInt(miWidth);
	U_Data(const char*[BOARD_SCENE_NUM_TYPES], maszChosen);
	U_Data(uint8[BOARD_SCENE_NUM_TYPES], mauiBreakouts);
	U_Data(bool[HCP65_MAINBOARD_MAX_PROCESSORS], mabFitted);
	U_Unknown(CArrayInt, maiComboRows);
	M_Embedded(maBreakouts);
	U_Unknown(CArrayInt, maiBreakoutRows);
	U_Unknown(CArrayInt, maiBreakoutsShown);
	M_Embedded(maBreakoutBoxes);
	U_Pointer(mpcMainboard);
	M_Pointer(mpSceneCanvas);
	M_Pointer(mpScene);
	U_Unknown(CBoardSpin, mcSpin);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::Free(void)
{
	if (mpDialog.IsNotNull())
	{
		mpDialog->ClearTicker();
	}
	RemoveEvents();
	maiBreakoutsShown.Kill();
	maiBreakoutRows.Kill();
	maiComboRows.Kill();
	maiComboProcessors.Kill();
	maiComboSockets.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CBoardConfigurationDialog::Save(CObjectWriter* pcFile)
{
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CBoardConfigurationDialog::Load(CObjectReader* pcFile)
{
	return false;
}


//////////////////////////////////////////////////////////////////////////
//
// The dialog's ticker.  Each tick has the scene load the models that are
// wanted and aren't yet, which it does on threads of its own, and moves
// the picture on: what's chosen appears in its socket as soon as its
// model is read, and what's there turns meanwhile.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::TickScene(void)
{
	const char*	aszTypes[BOARD_SCENE_NUM_TYPES];
	bool		abStacks[BOARD_SCENE_NUM_TYPES];
	bool		abFitted[HCP65_MAINBOARD_MAX_PROCESSORS];

	if (!mbSceneShown)
	{
		return;
	}
	GetTypes(aszTypes);
	GetFitted(abFitted);
	GetStacks(aszTypes, abStacks);
	mpScene->Load(aszTypes, abFitted, abStacks);

	mpScene->SetBoards(aszTypes, abFitted, abStacks);
	mpScene->SetYaw(mcSpin.Advance(GetDebugTickCount()));
	mpSceneCanvas->Invalidate();
	mpDialog->GetWindow()->RequestTick((mcSpin.IsHeld() || mcSpin.IsFast()) ? BOARD_CONFIGURATION_FAST_FRAME_MS : BOARD_CONFIGURATION_FRAME_MS);
}


//////////////////////////////////////////////////////////////////////////
//
// The left button is down on the picture, which stops and is the
// pointer's to turn until the drag ends (SceneReleased).
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::ScenePressed(int x, int y)
{
	mpDialog->GetWindow()->GetFocus()->StartDrag(FD_Select, x, y);  //Which stops any drag there was, so only then is it held.
	mcSpin.Hold(x, mpSceneCanvas->GetInputTime());
	mpDialog->GetWindow()->RequestTick(0);
}


//////////////////////////////////////////////////////////////////////////
//
// The button's come up.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::SceneLetGo(int x, int y)
{
	if (mcSpin.IsHeld())
	{
		mpDialog->GetWindow()->GetFocus()->StopDrag(FD_Select);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The next tick, which is soon while it's held, draws it.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::SceneDragged(int x, int y)
{
	mcSpin.Drag(x, mpSceneCanvas->GetInputTime());
}


//////////////////////////////////////////////////////////////////////////
//
// The drag has ended.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::SceneReleased(int x, int y)
{
	mcSpin.Release(mpSceneCanvas->GetInputTime());
}


//////////////////////////////////////////////////////////////////////////
//
// Whether each socket's board of aszTypes has the board that stacks on
// it: a Coprocessor Board has its Additional board while more than two
// coprocessors are fitted, as the board of that type in the socket, or
// in another socket, has; otherwise four, as a new one has.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::GetStacks(const char** aszTypes, bool* abStacks)
{
	CHCP65CoprocessorBoard*	pcCoprocessor;
	const char*				szCurrent;
	int						i;

	for (i = 0; i < BOARD_SCENE_NUM_TYPES; i++)
	{
		abStacks[i] = true;
		if (aszTypes[i] && (StringCompare(aszTypes[i], HCP65_COPROCESSOR_BOARD_NAME) == 0))
		{
			szCurrent = mpcMainboard->GetBoardType(i % HCP65_NUM_DEVICE_SLOTS, i / HCP65_NUM_DEVICE_SLOTS);
			if (szCurrent && (StringCompare(szCurrent, HCP65_COPROCESSOR_BOARD_NAME) == 0))
			{
				pcCoprocessor = (CHCP65CoprocessorBoard*)mpcMainboard->GetBoard(i % HCP65_NUM_DEVICE_SLOTS, i / HCP65_NUM_DEVICE_SLOTS);
			}
			else
			{
				pcCoprocessor = (CHCP65CoprocessorBoard*)mpcMainboard->FindBoard(HCP65_COPROCESSOR_BOARD_NAME);
			}
			abStacks[i] = !pcCoprocessor || (pcCoprocessor->NumFitted() > 2);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The Mainboard row.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::AddMainboard(void)
{
	const char*	aszItems[3];
	size		uiNumItems;
	size		i;
	int			iSelected;

	uiNumItems = 0;
	iSelected = 0;
	for (i = 0; i < sizeof(gaeBoardConfigurationMainboards) / sizeof(gaeBoardConfigurationMainboards[0]); i++)
	{
		if ((gaeBoardConfigurationMainboards[i] != HMB_Any) || (meMainboard == HMB_Any) || (mpcMainboard->GetType() == HMB_Any))
		{
			if (gaeBoardConfigurationMainboards[i] == meMainboard)
			{
				iSelected = (int)uiNumItems;
			}
			aszItems[uiNumItems] = gaszBoardConfigurationMainboards[i];
			uiNumItems++;
		}
	}
	mpMainboardCombo = mpRows->AddComboBox("Mainboard", aszItems, uiNumItems, iSelected);
	mpMainboardCombo->GetSelectionEvent()->Add(this, &CBoardConfigurationDialog::MainboardChosen);
}


//////////////////////////////////////////////////////////////////////////
//
// Mainboard Full's iProcessor: its divider, whether it's fitted (MPU0
// always is) and its sockets' rows.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::AddProcessor(int iProcessor)
{
	const int*	aiSockets;
	size		uiSockets;
	size		i;
	char		szTitle[8];

	snprintf(szTitle, sizeof(szTitle), "MPU%d", iProcessor);
	mpSocketRows = mapProcessorRows[(iProcessor == 0) ? 0 : 1];
	mpSocketRows->AddDivider(szTitle);
	if (iProcessor == 0)
	{
		aiSockets = gaiBoardConfigurationFullSockets;
		uiSockets = sizeof(gaiBoardConfigurationFullSockets) / sizeof(int);
	}
	else
	{
		mapFitted[iProcessor] = mpSocketRows->AddCheckBox("Processor Board", mabFitted[iProcessor]);
		aiSockets = (iProcessor == 1) ? gaiBoardConfigurationFullMPU1Sockets : gaiBoardConfigurationFullMPU2Sockets;
		uiSockets = 2;
	}
	for (i = 0; i < uiSockets; i++)
	{
		AddSocket(iProcessor, aiSockets[i]);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Another mainboard was chosen: the dialog is laid out for it, once the
// combo box's event is over (the combo box is one of the rows made again).
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::MainboardChosen(void)
{
	if (ChosenMainboard() != meMainboard)
	{
		mpDialog->GetWindow()->Post(this, &CBoardConfigurationDialog::MainboardChanged);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The mainboard the Mainboard combo box has, meMainboard if it has none.
//
//////////////////////////////////////////////////////////////////////////
EHCP65Mainboard CBoardConfigurationDialog::ChosenMainboard(void)
{
	const char*	szChosen;
	size		i;

	if (mpMainboardCombo.IsNull())
	{
		return meMainboard;
	}
	szChosen = mpMainboardCombo->GetSelectedText();
	for (i = 0; i < sizeof(gaeBoardConfigurationMainboards) / sizeof(gaeBoardConfigurationMainboards[0]); i++)
	{
		if (StringCompare(szChosen, gaszBoardConfigurationMainboards[i]) == 0)
		{
			return gaeBoardConfigurationMainboards[i];
		}
	}
	return meMainboard;
}


//////////////////////////////////////////////////////////////////////////
//
// The rows made again for the mainboard chosen, with the choices so far,
// and the dialog sized to them where it is (CDialog::Fit).  The Mainboard
// combo box keeps the focus.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::MainboardChanged(void)
{
	EHCP65Mainboard	eChosen;

	eChosen = ChosenMainboard();
	if (eChosen == meMainboard)
	{
		return;
	}
	KeepChoices();
	meMainboard = eChosen;
	LayOut();
	FitRows();
	mpDialog->GetWindow()->GetFocus()->SetFocus(mpMainboardCombo);
	if (mbSceneShown)
	{
		mpDialog->GetWindow()->RequestTick(BOARD_CONFIGURATION_FRAME_MS);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The mainboard chosen, which the rows are laid out for.
//
//////////////////////////////////////////////////////////////////////////
EHCP65Mainboard CBoardConfigurationDialog::GetMainboard(void)
{
	return meMainboard;
}


//////////////////////////////////////////////////////////////////////////
//
// The combo boxes', check boxes' and Mainboard combo box's events.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::RemoveEvents(void)
{
	size	i;

	for (i = 0; i < maCombos.NumElements(); i++)
	{
		maCombos.Get(i)->GetSelectionEvent()->Remove(this);
	}
	for (i = 0; i < maBreakoutBoxes.NumElements(); i++)
	{
		maBreakoutBoxes.Get(i)->GetChangeEvent()->Remove(this);
	}
	if (mpMainboardCombo.IsNotNull())
	{
		mpMainboardCombo->GetSelectionEvent()->Remove(this);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Which processors are fitted: MPU0, and on Mainboard Full MPU1 and MPU2
// where ticked.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::GetFitted(bool* abFitted)
{
	int		i;

	for (i = 0; i < HCP65_MAINBOARD_MAX_PROCESSORS; i++)
	{
		abFitted[i] = (i == 0) || ((meMainboard == HMB_Full) && mapFitted[i].IsNotNull() && mapFitted[i]->IsTicked());
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A row for iProcessor's iSocket: Empty and the boards that fit it, with
// the one in it chosen.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::AddSocket(int iProcessor, int iSocket)
{
	CWindowTheme*	pcTheme;
	Ptr<CComboBox>	pCombo;
	const char*	aszItems[HCP65_NUM_DEVICE_SLOTS];
	const char*	szName;
	const char*	szCurrent;
	char		szLabel[32];
	size		uiNumItems;
	size		i;
	int			iSelected;
	int32		iRow;

	szCurrent = maszChosen[iProcessor * HCP65_NUM_DEVICE_SLOTS + iSocket];
	aszItems[0] = BOARD_CONFIGURATION_EMPTY;
	uiNumItems = 1;
	iSelected = 0;
	for (i = 0; i < CHCP65Mainboard::NumBoardTypes(); i++)
	{
		szName = CHCP65Mainboard::GetBoardTypeName(i);
		if (CHCP65Mainboard::Fits(meMainboard, iProcessor, iSocket, szName))
		{
			if (szCurrent && (StringCompare(szCurrent, szName) == 0))
			{
				iSelected = (int)uiNumItems;
			}
			aszItems[uiNumItems] = szName;
			uiNumItems++;
		}
	}

	snprintf(szLabel, sizeof(szLabel), "Socket %d (%dKB)", iSocket, (int)(CHCP65Mainboard::GetSocketSize(iSocket) / 1024));
	pcTheme = mpDialog->GetLook()->pcTheme;

	pCombo = OMalloc<CComboBox>(mpDialog->GetWindow(), pcTheme);
	for (i = 0; i < uiNumItems; i++)
	{
		pCombo->AddItem(aszItems[i]);
	}
	pCombo->Select(iSelected);
	pCombo->SetAlignment(CSH_Stretch, CSV_Center);
	pCombo->GetSelectionEvent()->Add(this, &CBoardConfigurationDialog::BoardChosen);
	iRow = mpSocketRows->AddRow(szLabel, pCombo);

	maCombos.Add(pCombo);
	maComboForms.Add(mpSocketRows);
	maiComboSockets.Add(iSocket);
	maiComboProcessors.Add(iProcessor);
	maiComboRows.Add(iRow);
	AddBreakouts(iProcessor, iSocket);
}


//////////////////////////////////////////////////////////////////////////
//
// The check boxes of iSocket's VIA Breakouts, ticked as the choices have
// them (the VIA Board in it now's, or all four).  ShowBreakouts puts them
// in the socket's row; Mainboard Full's columns are too narrow for that,
// so there they're a row of their own under it, hidden until wanted.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::AddBreakouts(int iProcessor, int iSocket)
{
	CWindowTheme*		pcTheme;
	Ptr<CGridContainer>	pGrid;
	Ptr<CCheckBox>		pBox;
	Ptr<CCanvas>		pGap;
	char				szCaption[8];
	uint8				uiFitted;
	int					i;
	int32				iRow;
	bool				bOwnRow;

	bOwnRow = meMainboard == HMB_Full;
	uiFitted = mauiBreakouts[iProcessor * HCP65_NUM_DEVICE_SLOTS + iSocket];

	pcTheme = mpDialog->GetLook()->pcTheme;
	pGrid = OMalloc<CGridContainer>(mpDialog->GetWindow());
	pGrid->SetAlignment(CSH_Left, CSV_Center);
	for (i = 0; i < HCP65_VIA_NUM_BREAKOUTS; i++)
	{
		if (!bOwnRow || (i > 0))
		{
			pGap = OMalloc<CCanvas>(mpDialog->GetWindow(), OMalloc<CClearCanvasDraw>(pcTheme->GetColour(TC_DialogBackground)));
			pGap->SetDesiredSize(pcTheme->GetMetric(TM_DialogLabelGap), 1);
			pGrid->AddComponent(pGap, i * 2, 0);
		}

		snprintf(szCaption, sizeof(szCaption), "%s/%s", CHCP65VIABoard::GetVIAName(i * 2), CHCP65VIABoard::GetVIAName(i * 2 + 1));
		pBox = OMalloc<CCheckBox>(mpDialog->GetWindow(), pcTheme, szCaption, (uiFitted & (1 << i)) != 0);
		pBox->SetAlignment(CSH_Left, CSV_Center);
		pBox->GetChangeEvent()->Add(this, &CBoardConfigurationDialog::BreakoutChanged);
		pGrid->AddComponent(pBox, i * 2 + 1, 0);
		maBreakoutBoxes.Add(pBox);
	}
	iRow = -1;
	if (bOwnRow)
	{
		iRow = mpSocketRows->AddRow(NULL, pGrid);
		mpSocketRows->HideRow(iRow);
	}
	maBreakouts.Add(pGrid);
	maiBreakoutRows.Add(iRow);
	maiBreakoutsShown.Add(0);
}


//////////////////////////////////////////////////////////////////////////
//
// A socket's board was chosen.  Mainboard Full's breakouts take a row when
// shown, so its dialog is sized to its rows once the combo box's event is
// over.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::BoardChosen(void)
{
	if (ShowBreakouts() && (meMainboard == HMB_Full))
	{
		mpDialog->GetWindow()->Post(this, &CBoardConfigurationDialog::FitRows);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The dialog as tall as its rows need now, where it is (CDialog::Fit).
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::FitRows(void)
{
	if (miWidth > 0)
	{
		mpDialog->Fit(miWidth);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Each combo box's breakouts are beside it, or in their own row under it,
// while it has the VIA Board.  True if any came or went.
//
//////////////////////////////////////////////////////////////////////////
bool CBoardConfigurationDialog::ShowBreakouts(void)
{
	size	i;
	int32	iOwnRow;
	bool	bWanted;
	bool	bShown;
	bool	bChanged;

	bChanged = false;
	for (i = 0; i < maCombos.NumElements(); i++)
	{
		bWanted = StringCompare(maCombos.Get(i)->GetSelectedText(), HCP65_VIA_BOARD_NAME) == 0;
		bShown = maiBreakoutsShown.GetValue(i) != 0;
		iOwnRow = maiBreakoutRows.GetValue(i);
		if (bWanted && !bShown)
		{
			if (iOwnRow >= 0)
			{
				maComboForms.Get(i)->ShowRow(iOwnRow);
			}
			else
			{
				maComboForms.Get(i)->AddPair(maiComboRows.GetValue(i), NULL, maBreakouts.Get(i));
			}
			bChanged = true;
		}
		else if (!bWanted && bShown)
		{
			if (iOwnRow >= 0)
			{
				maComboForms.Get(i)->HideRow(iOwnRow);
			}
			else
			{
				maComboForms.Get(i)->RemovePair(maiComboRows.GetValue(i), maBreakouts.Get(i));
			}
			bChanged = true;
		}
		maiBreakoutsShown.SetValue(i, bWanted ? 1 : 0);
	}
	if (bChanged)
	{
		mpDialog->GetWindow()->InvalidateLayout();
	}
	return bChanged;
}


//////////////////////////////////////////////////////////////////////////
//
// A VIA Board has at least one breakout: pcBox, just unticked, is ticked
// again if it was the last.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::BreakoutChanged(CCheckBox* pcBox)
{
	size	i;
	size	j;
	bool	bAny;

	for (i = 0; i < maCombos.NumElements(); i++)
	{
		bAny = false;
		for (j = 0; j < HCP65_VIA_NUM_BREAKOUTS; j++)
		{
			bAny |= maBreakoutBoxes.Get(i * HCP65_VIA_NUM_BREAKOUTS + j)->IsTicked();
		}
		if (!bAny)
		{
			pcBox->SetTicked(true);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The VIA Breakouts ticked for iSocket's VIA Board: bit n for breakout n.
// Every one for a socket without a row.
//
//////////////////////////////////////////////////////////////////////////
uint8 CBoardConfigurationDialog::GetBreakouts(int iProcessor, int iSocket)
{
	uint8	uiFitted;
	size	i;
	size	j;

	for (i = 0; i < maCombos.NumElements(); i++)
	{
		if ((maiComboSockets.GetValue(i) == iSocket) && (maiComboProcessors.GetValue(i) == iProcessor))
		{
			uiFitted = 0;
			for (j = 0; j < HCP65_VIA_NUM_BREAKOUTS; j++)
			{
				if (maBreakoutBoxes.Get(i * HCP65_VIA_NUM_BREAKOUTS + j)->IsTicked())
				{
					uiFitted |= (uint8)(1 << j);
				}
			}
			return uiFitted;
		}
	}
	return BOARD_CONFIGURATION_ALL_BREAKOUTS;
}


//////////////////////////////////////////////////////////////////////////
//
// A column that takes its share of whatever the middle one doesn't need.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::AddSideSpace(Ptr<CGridContainer> pGrid, int iColumn)
{
	Ptr<CCanvas>	pSpace;

	pSpace = OMalloc<CCanvas>(mpDialog->GetWindow(), OMalloc<CClearCanvasDraw>(mpDialog->GetLook()->pcTheme->GetColour(TC_DialogBackground)));
	pSpace->SetDesiredSize(1, 1);
	pGrid->AddComponent(pSpace, iColumn, 0, 1, 1, 1, 0);
}


//////////////////////////////////////////////////////////////////////////
//
// Shows the dialog modally (from a tick, see CWindow::ShowModal).  True if
// OK closed it.
//
//////////////////////////////////////////////////////////////////////////
bool CBoardConfigurationDialog::Show(void)
{
	//The rows are inside a grid, which the dialog can't see to give the first of them the focus.
	if (maCombos.NumElements() > 0)
	{
		mpDialog->GetWindow()->GetFocus()->SetFocus(maCombos.Get(0));
	}
	miWidth = BOARD_SCENE_WIDTH + (mpDialog->GetLook()->pcTheme->GetMetric(TM_DialogInset) + BOARD_CONFIGURATION_SIDE_SPACE) * 2;
	return mpDialog->Show(miWidth);
}


//////////////////////////////////////////////////////////////////////////
//
// What was chosen for each of HCP65_NUM_DEVICE_SLOTS sockets, NULL for
// empty.  The names are CHCP65Mainboard's own, so they outlast the dialog.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::GetTypes(const char** aszTypes)
{
	const char*	szChosen;
	size		uiCombo;
	size		i;
	int			iIndex;

	for (iIndex = 0; iIndex < BOARD_SCENE_NUM_TYPES; iIndex++)
	{
		aszTypes[iIndex] = NULL;
	}

	for (uiCombo = 0; uiCombo < maCombos.NumElements(); uiCombo++)
	{
		iIndex = maiComboProcessors.GetValue(uiCombo) * HCP65_NUM_DEVICE_SLOTS + maiComboSockets.GetValue(uiCombo);
		szChosen = maCombos.Get(uiCombo)->GetSelectedText();
		for (i = 0; i < CHCP65Mainboard::NumBoardTypes(); i++)
		{
			if (StringCompare(szChosen, CHCP65Mainboard::GetBoardTypeName(i)) == 0)
			{
				aszTypes[iIndex] = CHCP65Mainboard::GetBoardTypeName(i);
			}
		}
	}
}
