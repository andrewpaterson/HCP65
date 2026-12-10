#include <stdio.h>
#include <string.h>
#include "BaseLib/Timer.h"
#include "StandardLib/ClassDefines.h"
#include "StandardLib/Objects.h"
#include "WindowLib/ClearCanvasDraw.h"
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
// The mainboard isn't held.  pScene can be NULL, for no picture; else it
// is eMainboard's.  The rows are eMainboard's.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::Init(Ptr<CWindow> pOwner, SDialogLook* psLook, CHCP65Mainboard* pcMainboard, Ptr<CBoardSceneDraw> pScene, EHCP65Mainboard eMainboard)
{
	Ptr<CGridContainer>	pColumns;
	Ptr<CGridContainer>	pProcessors;
	Ptr<CCanvas>		pGap;
	size				i;
	int					iProcessor;

	PreInit();

	meMainboard = eMainboard;
	meChosenMainboard = eMainboard;
	for (iProcessor = 0; iProcessor < HCP65_MAINBOARD_MAX_PROCESSORS; iProcessor++)
	{
		mapFitted[iProcessor] = NULL;
	}
	maCombos.Init();
	maiComboSockets.Init();
	maiComboProcessors.Init();
	maiComboRows.Init();
	maBreakouts.Init();
	maiBreakoutsShown.Init();
	maBreakoutBoxes.Init();
	mpcMainboard = pcMainboard;
	mpScene = pScene;
	miStartTime = -1;
	mpDialog = OMalloc<CDialog>(pOwner, psLook, "Board Configuration");

	mpRows = OMalloc<CForm>(mpDialog->GetWindow(), psLook);
	mpRows->SetDesiredSize(BOARD_SCENE_WIDTH, -1);
	mpRows->SetAlignment(CSH_Center, CSV_Top);

	pColumns = OMalloc<CGridContainer>(mpDialog->GetWindow());
	pColumns->SetAlignment(CSH_Stretch, CSV_Top);
	AddSideSpace(pColumns, 0);
	pColumns->AddComponent(mpRows, 1, 0);
	AddSideSpace(pColumns, 2);
	mpDialog->AddEditor(NULL, pColumns);
	mpSocketRows = mpRows;
	maComboForms.Init();
	if (eMainboard == HMB_Full)
	{
		pProcessors = OMalloc<CGridContainer>(mpDialog->GetWindow());
		pProcessors->SetAlignment(CSH_Center, CSV_Top);
		for (i = 0; i < 2; i++)
		{
			mapProcessorRows[i] = OMalloc<CForm>(mpDialog->GetWindow(), psLook);
			mapProcessorRows[i]->SetDesiredSize((BOARD_SCENE_WIDTH - psLook->pcTheme->GetMetric(TM_DialogLabelGap) * 2) / 2, -1);
			mapProcessorRows[i]->SetAlignment(CSH_Left, CSV_Top);
			pProcessors->AddComponent(mapProcessorRows[i], (int)i * 2, 0);
		}
		pGap = OMalloc<CCanvas>(mpDialog->GetWindow(), OMalloc<CClearCanvasDraw>(psLook->pcTheme->GetColour(TC_DialogBackground)));
		pGap->SetDesiredSize(psLook->pcTheme->GetMetric(TM_DialogLabelGap) * 2, 1);
		pProcessors->AddComponent(pGap, 1, 0);
		pColumns->AddComponent(pProcessors, 1, 1);
	}

	if (pScene.IsNotNull())
	{
		mpSceneCanvas = OMalloc<CCanvas>(mpDialog->GetWindow(), pScene);
		mpSceneCanvas->SetDesiredSize(BOARD_SCENE_WIDTH, pScene->GetHeight());
		mpSceneCanvas->SetAlignment(CSH_Center, CSV_Center);
		mpRows->AddRow(NULL, mpSceneCanvas);
		mpDialog->SetTicker(this, &CBoardConfigurationDialog::TickScene);
	}
	AddMainboard();
	if (eMainboard == HMB_Full)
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
			if (CHCP65Mainboard::HasSocket(eMainboard, 0, gaiBoardConfigurationSockets[i]))
			{
				AddSocket(0, gaiBoardConfigurationSockets[i]);
			}
		}
	}
	ShowBreakouts();

	PostInit();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::Class(void)
{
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
	U_Data(EHCP65Mainboard, meChosenMainboard);
	U_Unknown(CArrayInt, maiComboRows);
	M_Embedded(maBreakouts);
	U_Unknown(CArrayInt, maiBreakoutsShown);
	M_Embedded(maBreakoutBoxes);
	U_Pointer(mpcMainboard);
	M_Pointer(mpSceneCanvas);
	M_Pointer(mpScene);
	U_Int64(miStartTime);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::Free(void)
{
	size	i;

	if (mpDialog.IsNotNull())
	{
		mpDialog->ClearTicker();
	}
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
	maiBreakoutsShown.Kill();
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
	int64		iNow;

	GetTypes(aszTypes);
	GetFitted(abFitted);
	GetStacks(aszTypes, abStacks);
	mpScene->Load(aszTypes, abFitted, abStacks);

	iNow = GetDebugTickCount();
	if (miStartTime < 0)
	{
		miStartTime = iNow;
	}
	mpScene->SetBoards(aszTypes, abFitted, abStacks);
	mpScene->SetYaw((float32)((iNow - miStartTime) % BOARD_CONFIGURATION_TURN_MS) * 6.28318530718f / BOARD_CONFIGURATION_TURN_MS);
	mpSceneCanvas->Invalidate();
	mpDialog->GetWindow()->RequestTick(BOARD_CONFIGURATION_FRAME_MS);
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
		if (aszTypes[i] && (strcmp(aszTypes[i], HCP65_COPROCESSOR_BOARD_NAME) == 0))
		{
			szCurrent = mpcMainboard->GetBoardType(i % HCP65_NUM_DEVICE_SLOTS, i / HCP65_NUM_DEVICE_SLOTS);
			if (szCurrent && (strcmp(szCurrent, HCP65_COPROCESSOR_BOARD_NAME) == 0))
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
		mapFitted[iProcessor] = mpSocketRows->AddCheckBox("Processor Board", (mpcMainboard->GetType() == HMB_Full) && mpcMainboard->IsFitted(iProcessor));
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
// Another mainboard was chosen: the dialog closes, to be shown laid out
// for it.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::MainboardChosen(void)
{
	const char*	szChosen;
	size		i;

	szChosen = mpMainboardCombo->GetSelectedText();
	for (i = 0; i < sizeof(gaeBoardConfigurationMainboards) / sizeof(gaeBoardConfigurationMainboards[0]); i++)
	{
		if (strcmp(szChosen, gaszBoardConfigurationMainboards[i]) == 0)
		{
			meChosenMainboard = gaeBoardConfigurationMainboards[i];
		}
	}
	if (meChosenMainboard != meMainboard)
	{
		mpDialog->Close(NULL);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the dialog closed because another mainboard was chosen.
//
//////////////////////////////////////////////////////////////////////////
bool CBoardConfigurationDialog::IsMainboardChanged(void)
{
	return meChosenMainboard != meMainboard;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
EHCP65Mainboard CBoardConfigurationDialog::GetChosenMainboard(void)
{
	return meChosenMainboard;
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
		abFitted[i] = (i == 0) || (mapFitted[i].IsNotNull() && mapFitted[i]->IsTicked());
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

	szCurrent = mpcMainboard->GetBoardType(iSocket, iProcessor);
	aszItems[0] = BOARD_CONFIGURATION_EMPTY;
	uiNumItems = 1;
	iSelected = 0;
	for (i = 0; i < CHCP65Mainboard::NumBoardTypes(); i++)
	{
		szName = CHCP65Mainboard::GetBoardTypeName(i);
		if (CHCP65Mainboard::Fits(meMainboard, iProcessor, iSocket, szName))
		{
			if (szCurrent && (strcmp(szCurrent, szName) == 0))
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
	pCombo->GetSelectionEvent()->Add(this, &CBoardConfigurationDialog::ShowBreakouts);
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
// The check boxes of iSocket's VIA Breakouts, ticked where the VIA Board
// in it now has them, or all of them if there isn't one.  They aren't in
// the rows until ShowBreakouts puts them there.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::AddBreakouts(int iProcessor, int iSocket)
{
	CWindowTheme*		pcTheme;
	Ptr<CGridContainer>	pGrid;
	Ptr<CCheckBox>		pBox;
	Ptr<CCanvas>		pGap;
	CHCP65VIABoard*		pcVIA;
	const char*			szCurrent;
	char				szCaption[8];
	uint8				uiFitted;
	int					i;

	uiFitted = BOARD_CONFIGURATION_ALL_BREAKOUTS;
	szCurrent = mpcMainboard->GetBoardType(iSocket, iProcessor);
	if (szCurrent && (strcmp(szCurrent, HCP65_VIA_BOARD_NAME) == 0))
	{
		pcVIA = (CHCP65VIABoard*)mpcMainboard->GetBoard(iSocket, iProcessor);
		uiFitted = 0;
		for (i = 0; i < HCP65_VIA_NUM_BREAKOUTS; i++)
		{
			if (pcVIA->HasBreakout(i))
			{
				uiFitted |= (uint8)(1 << i);
			}
		}
		if (uiFitted == 0)
		{
			uiFitted = BOARD_CONFIGURATION_ALL_BREAKOUTS;
		}
	}

	pcTheme = mpDialog->GetLook()->pcTheme;
	pGrid = OMalloc<CGridContainer>(mpDialog->GetWindow());
	pGrid->SetAlignment(CSH_Left, CSV_Center);
	for (i = 0; i < HCP65_VIA_NUM_BREAKOUTS; i++)
	{
		pGap = OMalloc<CCanvas>(mpDialog->GetWindow(), OMalloc<CClearCanvasDraw>(pcTheme->GetColour(TC_DialogBackground)));
		pGap->SetDesiredSize(pcTheme->GetMetric(TM_DialogLabelGap), 1);
		pGrid->AddComponent(pGap, i * 2, 0);

		snprintf(szCaption, sizeof(szCaption), "%s/%s", CHCP65VIABoard::GetVIAName(i * 2), CHCP65VIABoard::GetVIAName(i * 2 + 1));
		pBox = OMalloc<CCheckBox>(mpDialog->GetWindow(), pcTheme, szCaption, (uiFitted & (1 << i)) != 0);
		pBox->SetAlignment(CSH_Left, CSV_Center);
		pBox->GetChangeEvent()->Add(this, &CBoardConfigurationDialog::BreakoutChanged);
		pGrid->AddComponent(pBox, i * 2 + 1, 0);
		maBreakoutBoxes.Add(pBox);
	}
	maBreakouts.Add(pGrid);
	maiBreakoutsShown.Add(0);
}


//////////////////////////////////////////////////////////////////////////
//
// Each combo box's breakouts are beside it while it has the VIA Board.
//
//////////////////////////////////////////////////////////////////////////
void CBoardConfigurationDialog::ShowBreakouts(void)
{
	size	i;
	bool	bWanted;
	bool	bShown;
	bool	bChanged;

	bChanged = false;
	for (i = 0; i < maCombos.NumElements(); i++)
	{
		bWanted = strcmp(maCombos.Get(i)->GetSelectedText(), HCP65_VIA_BOARD_NAME) == 0;
		bShown = maiBreakoutsShown.GetValue(i) != 0;
		if (bWanted && !bShown)
		{
			maComboForms.Get(i)->AddPair(maiComboRows.GetValue(i), NULL, maBreakouts.Get(i));
			bChanged = true;
		}
		else if (!bWanted && bShown)
		{
			maComboForms.Get(i)->RemovePair(maiComboRows.GetValue(i), maBreakouts.Get(i));
			bChanged = true;
		}
		maiBreakoutsShown.SetValue(i, bWanted ? 1 : 0);
	}
	if (bChanged)
	{
		mpDialog->GetWindow()->InvalidateLayout();
	}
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
	return mpDialog->Show(BOARD_SCENE_WIDTH + (mpDialog->GetLook()->pcTheme->GetMetric(TM_DialogInset) + BOARD_CONFIGURATION_SIDE_SPACE) * 2);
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
			if (strcmp(szChosen, CHCP65Mainboard::GetBoardTypeName(i)) == 0)
			{
				aszTypes[iIndex] = CHCP65Mainboard::GetBoardTypeName(i);
			}
		}
	}
}
