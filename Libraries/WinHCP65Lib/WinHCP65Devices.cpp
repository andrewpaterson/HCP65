#include "InputLib/InputActions.h"
#include "InputLib/InputCategory.h"
#include "InputLib/InputChordDesc.h"
#include "InputLib/InputChordDescs.h"
#include "InputLib/InputDataFormat.h"
#include "InputLib/InputDeviceDesc.h"
#include "InputLib/InputDeviceVariableDesc.h"
#include "InputLib/InputDeviceVariableValueDesc.h"
#include "InputLib/InputSourceDesc.h"
#include "InputLib/InputSourceValue.h"
#include "WinHCP65Devices.h"


#define WIN_HCP65_VALUE_ZERO	0	//A value's kinds: the number 0, the number 1, or a channel of the format.
#define WIN_HCP65_VALUE_ONE		1
#define WIN_HCP65_VALUE_CHANNEL	2


struct SWinHCP65Channel
{
	EPrimitiveType	eType;
	const char*		szName;
};


//One test of a value: the format's channel against a number.
struct SWinHCP65Test
{
	uint8	uiChannel;
	uint8	uiComparator;	//EInputSourceChannelComparator.
	uint16	uiTest;
};


//A source's value (a <State> or a <Delta> of the XML) and how many of the tests that follow are its.
struct SWinHCP65Value
{
	uint8	uiKind;
	uint8	uiChannel;		//WIN_HCP65_VALUE_CHANNEL's.
	int8	iSensitivity;	//A delta's.
	uint8	uiNumTests;
};


struct SWinHCP65Source
{
	const char*			szFriendly;
	const char*			szGeneric1;		//NULL for none.
	const char*			szGeneric2;
	EInputSourceType	eType;
	uint8				uiNumValues;	//Of the values that follow.
	bool				bEmitRest;
};


struct SWinHCP65Device
{
	const char*				szID;
	const char*				szFriendly;
	const char*				szCategory;
	const char*				szFormat;
	const char* const*		paszGenerics;	//The category's.
	size					uiNumGenerics;
	const SWinHCP65Channel*	pasChannels;	//The format's.
	size					uiNumChannels;
	const SWinHCP65Source*	pasSources;
	size					uiNumSources;
	const SWinHCP65Value*	pasValues;
	const SWinHCP65Test*	pasTests;
	void					(*fVariables)(CInputDeviceDesc* pcDesc);	//NULL for none.
};


#include "WinHCP65DeviceTables.h"


//////////////////////////////////////////////////////////////////////////
//
// The device's category with its generics, made if pcDevices hasn't it.
//
//////////////////////////////////////////////////////////////////////////
static CInputCategory* WinHCP65Category(CInputDevices* pcDevices, const SWinHCP65Device* psDevice)
{
	CInputCategory*	pcCategory;
	size			i;

	pcCategory = pcDevices->GetCategory(psDevice->szCategory);
	if (pcCategory)
	{
		return pcCategory;
	}
	pcCategory = pcDevices->AddCategory(psDevice->szCategory);
	if (pcCategory)
	{
		for (i = 0; i < psDevice->uiNumGenerics; i++)
		{
			pcCategory->AddGeneric(psDevice->paszGenerics[i]);
		}
	}
	return pcCategory;
}


//////////////////////////////////////////////////////////////////////////
//
// The device's format with its channels, made if pcDevices hasn't it.
//
//////////////////////////////////////////////////////////////////////////
static CInputDataFormat* WinHCP65Format(CInputDevices* pcDevices, const SWinHCP65Device* psDevice)
{
	CInputDataFormat*	pcFormat;
	size				i;

	pcFormat = pcDevices->mcDataFormats.Get(psDevice->szFormat);
	if (pcFormat)
	{
		return pcFormat;
	}
	pcFormat = pcDevices->mcDataFormats.Add(psDevice->szFormat);
	if (pcFormat)
	{
		for (i = 0; i < psDevice->uiNumChannels; i++)
		{
			pcFormat->Add(psDevice->pasChannels[i].eType, psDevice->pasChannels[i].szName);
		}
		pcFormat->Done();
	}
	return pcFormat;
}


//////////////////////////////////////////////////////////////////////////
//
// The device's sources, each with its generics, its values and their
// tests, in the calls CInputDevicesReader's ReadSource makes.
//
//////////////////////////////////////////////////////////////////////////
static void WinHCP65Sources(CInputDeviceDesc* pcDesc, const SWinHCP65Device* psDevice)
{
	const SWinHCP65Source*	psSource;
	const SWinHCP65Value*	psValue;
	const SWinHCP65Test*	psTest;
	CInputSourceDesc*		pcSource;
	CInputSourceValue*		pcValue;
	CInputCategory*			pcCategory;
	uint8					auiTest[8];
	size					i;
	size					j;
	size					k;

	pcCategory = pcDesc->GetCategory();
	psValue = psDevice->pasValues;
	psTest = psDevice->pasTests;
	for (i = 0; i < psDevice->uiNumSources; i++)
	{
		psSource = &psDevice->pasSources[i];
		pcSource = pcDesc->AddInput(psSource->eType, psSource->szFriendly);
		if (psSource->szGeneric1)
		{
			pcSource->GetGenerics()->Add(pcCategory->GetGeneric(psSource->szGeneric1));
		}
		if (psSource->szGeneric2)
		{
			pcSource->GetGenerics()->Add(pcCategory->GetGeneric(psSource->szGeneric2));
		}
		for (j = 0; j < psSource->uiNumValues; j++)
		{
			if (psValue->uiKind == WIN_HCP65_VALUE_CHANNEL)
			{
				pcValue = pcSource->AddValue((size)psValue->uiChannel);
			}
			else
			{
				pcValue = pcSource->AddValue((psValue->uiKind == WIN_HCP65_VALUE_ONE) ? 1.0f : 0.0f);
			}
			if (psSource->eType == ISET_State)
			{
				pcValue->SetStateDetail(1.0f, 0.0f);
			}
			else
			{
				pcValue->SetDeltaDetail((float)psValue->iSensitivity, 0.0f);
			}
			for (k = 0; k < psValue->uiNumTests; k++)
			{
				memset(auiTest, 0, sizeof(auiTest));
				auiTest[0] = (uint8)psTest->uiTest;
				auiTest[1] = (uint8)(psTest->uiTest >> 8);
				pcValue->AddChannel(psTest->uiChannel, (EInputSourceChannelComparator)psTest->uiComparator, auiTest);
				psTest++;
			}
			psValue++;
		}
		pcSource->SetRest(0.0f, psSource->bEmitRest, true);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool WinHCP65DescribeDevices(CInputDevices* pcDevices)
{
	const SWinHCP65Device*	psDevice;
	CInputCategory*			pcCategory;
	CInputDataFormat*		pcFormat;
	CInputDeviceDesc*		pcDesc;
	size					i;

	for (i = 0; i < sizeof(gasDevices) / sizeof(gasDevices[0]); i++)
	{
		psDevice = &gasDevices[i];
		if (pcDevices->GetDescription(psDevice->szID) == NULL)
		{
			pcCategory = WinHCP65Category(pcDevices, psDevice);
			pcFormat = WinHCP65Format(pcDevices, psDevice);
			if ((pcCategory == NULL) || (pcFormat == NULL))
			{
				return false;
			}
			pcDesc = pcDevices->CreateDescription(psDevice->szID, psDevice->szFriendly, pcCategory, true);
			if (pcDesc == NULL)
			{
				return false;
			}
			pcDesc->SetDataFormat(pcFormat);
			WinHCP65Sources(pcDesc, psDevice);
			pcDesc->CreateDefaultVirtualDesc();
			if (psDevice->fVariables)
			{
				psDevice->fVariables(pcDesc);
			}
		}
	}
	return true;
}
