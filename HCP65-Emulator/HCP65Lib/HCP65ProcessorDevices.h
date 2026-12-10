#ifndef __HCP65_PROCESSOR_DEVICES_H__
#define __HCP65_PROCESSOR_DEVICES_H__
#include "HCP65Device.h"


#define HCP65_PROCESSOR_FULL_DEVICE_NAME	"Processor Full Device"
#define HCP65_PROCESSOR_SMALL_DEVICE_NAME	"Processor Small Device"
#define HCP65_PROCESSOR_DEVICE_SOCKET		7		//Each processor's device 7, on Mainboard Full itself.

//The Processor Full Device's registers (the low five address bits; A3 and A4 must be 0).
#define HCP65_PROCESSOR_FULL_REQUESTS		0		//Read: D0-D2 are MPU1-MPU3 asking for MPU0's attention (their IRQ).
#define HCP65_PROCESSOR_FULL_RESETS			1		//D0-D2 hold MPU1-MPU3 in reset; all set after a reset.
#define HCP65_PROCESSOR_FULL_NMIS			2		//D0-D2 pull MPU1-MPU3's ~NMI2 low (Break 2, latched on the edge).
#define HCP65_PROCESSOR_FULL_IRQS			3		//D0-D2 pull MPU1-MPU3's device 7 interrupt line low.
//The Processor Small Device's register.
#define HCP65_PROCESSOR_SMALL_REQUEST		0		//D0 pulls MPU0's ~{MPUn IRQ}_{in} low.

#define HCP65_PROCESSOR_DEVICE_OTHERS		3		//MPU1 to MPU3 (Mainboard Full has MPU1 and MPU2 only).
#define HCP65_PROCESSOR_DEVICE_OPEN_BUS		0xFF	//A read of a register neither board has.


class CHCP65;
class CHCP65ProcessorSmallDevice;


//Mainboard Full's Processor Full Device (B13, MPU0's device 7) and its Processor Small Devices (B14 and B15, MPU1's
//and MPU2's device 7), from their schematics as intended (their faults fixed, MultiprocessingPlan.txt Q9): bit n-1
//of each register is MPUn's.  The Full Device holds the others in reset (after a reset until MPU0 releases them),
//sends them an NMI (their Break 2) or an IRQ (their device 7 interrupt line) and reads their requests; its device
//interrupt is any of them asking.  A Small Device's one register asks for MPU0's attention.  Neither has a device ROM:
//the decode is A0-A4 alone, so every 32 bytes of the slot alias the registers.  The Processor Reset Device beside
//the Full Device (offset 8) isn't emulated, as on the Small Mainboard.  The mainboard (CHCP65Mainboard) makes them
//and links them (SetProcessor) when it plugs in each processor.
//Design page: Docs/hcp65/design/hardware.md
class CHCP65ProcessorFullDevice : public CHCP65Device
{
protected:
	uint8							muiResets;
	uint8							muiNMIs;
	uint8							muiIRQs;
	CHCP65*							mapcOthers[HCP65_PROCESSOR_DEVICE_OTHERS];	//MPU1 to MPU3, NULL when not fitted.
	CHCP65ProcessorSmallDevice*		mapcSmall[HCP65_PROCESSOR_DEVICE_OTHERS];

public:
	void	Init(void);
	void	Kill(void) override;
	void	SetProcessor(int iMPU, CHCP65* pcHCP65, CHCP65ProcessorSmallDevice* pcSmall);

	uint8	Read(uint32 uiOffset) override;
	void	Write(uint32 uiOffset, uint8 uiValue) override;
	void	Reset(void) override;
	bool	IsInterrupting(void) override;

	bool	IsInterruptingOther(int iMPU) const;
	bool	IsHoldingInReset(int iMPU) const;
	void	RequestChanged(void);

protected:
	uint8	Requests(void);
	void	Change(uint8 uiResets, uint8 uiNMIs, uint8 uiIRQs);
};


//Design page: Docs/hcp65/design/hardware.md
class CHCP65ProcessorSmallDevice : public CHCP65Device
{
protected:
	bool						mbRequest;
	CHCP65ProcessorFullDevice*	mpcFull;
	int							miMPU;

public:
	void	Init(void);
	void	Kill(void) override;
	void	SetFull(CHCP65ProcessorFullDevice* pcFull, int iMPU);

	uint8	Read(uint32 uiOffset) override;
	void	Write(uint32 uiOffset, uint8 uiValue) override;
	void	Reset(void) override;
	bool	IsInterrupting(void) override;

	bool	IsRequesting(void) const;
	int		GetMPU(void) const;
};


#endif // __HCP65_PROCESSOR_DEVICES_H__
