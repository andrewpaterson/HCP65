#ifndef __KERNAL_PROCESSORS_H__
#define __KERNAL_PROCESSORS_H__
#include "BaseLib/PrimitiveTypes.h"
#include "KernalDevices.h"


//Mainboard Full's three processors (MultiprocessingPlan.txt part C).  Every Processor Board has the same ROM and runs the
//same OS.SYS: MPU0 as the master, MPU1 and MPU2 as satellites, each told which it is by NMI State's D6 and D7 (the
//mainboard's straps; 0 on the Small Mainboard).  MPU0's device 7 is the Processor Full Device, which holds MPU1 and MPU2
//in reset until MPU0 releases them (HCP65Lib/Docs/hcp65/hardware.md); it has no device ROM, so MPU0 finds it by probing
//(KernalIsMainboardFull, Q20).
//
//A satellite can't read the SD card, so MPU0 puts OS.SYS and OS2.SYS in main memory as the boot block before it releases
//them, at a fixed place (Q14): the start of the first memory board's window that kernel mode reaches, the tables' first
//bank (KernalMemory.h), which the tables don't fill until the start up program loads them, after the satellites are up.
//A satellite's boot loader looks for it where the kernal can put it (KernalFindBootBlock: windows 1, 2, 3 and then
//window 0's upper half, the order memory boards are given windows), checks its magic and checksum, copies each part to
//where it runs and starts OS.SYS as MPU0's boot loader does.  Its kernal marks itself up in the block (auiUp), and MPU0
//waits for that, putting a satellite that doesn't answer back in reset (C8).
//Design page: Docs/hcp65/design/kernal.md
#define KERNAL_MAX_PROCESSORS			3
#define KERNAL_NMI_STATE_ADDRESS		(KERNAL_REGISTERS + 7)
#define KERNAL_PROCESSOR_SHIFT			6			//NMI State's D6 and D7: which processor reads it.

#define KERNAL_PROCESSOR_DEVICE_SLOT	7			//MPU0's Processor Full Device; MPU1's and MPU2's Processor Small Device.
#define KERNAL_PROCESSOR_FULL_REQUESTS	0			//Read: D0 and D1, MPU1 and MPU2 asking (their Small Devices' requests).
#define KERNAL_PROCESSOR_FULL_RESETS	1			//D0 and D1 hold MPU1 and MPU2 in reset; D2 is MPU3's, which isn't fitted.
#define KERNAL_PROCESSOR_FULL_NMIS		2
#define KERNAL_PROCESSOR_FULL_IRQS		3
#define KERNAL_PROCESSOR_ALL_HELD		0x07		//The resets after a reset.

#define KERNAL_BOOT_BLOCK_MAGIC			0x31423648	//"H6B1".
#define KERNAL_BOOT_BLOCK_PARTS			2			//OS.SYS (from KERNAL_OS_ADDRESS) and OS2.SYS (from KERNAL_LATE_START).
#define KERNAL_BOOT_BLOCK_HEADER		0x100		//The parts' bytes follow it.
#define KERNAL_BOOT_BLOCK_BANKS			4			//At most: the tables' banks (KERNAL_NUM_TABLE_BANKS).
#define KERNAL_SATELLITE_TIMEOUT		512			//Ticks (2 seconds) MPU0 waits for the satellites to be up.


struct SKernalBootPart
{
	uint32	uiAddress;		//Where it runs (the satellite's MPU RAM).
	uint32	uiOffset;		//From the block's start.
	uint32	uiSize;
};


//At the boot block's start: its parts' bytes follow it.  uiSum is the parts' bytes added up, as KernalBootBlockSum adds
//them.  The magic is written last and cleared once the satellites are up.
struct SKernalBootBlock
{
	uint32			uiMagic;
	uint16			uiSum;
	uint16			uiNumParts;
	SKernalBootPart	asParts[KERNAL_BOOT_BLOCK_PARTS];
	volatile uint8	auiUp[KERNAL_MAX_PROCESSORS];	//A satellite's kernal sets its own to 1 once it is up.
};


//Which processor this is: 0 (MPU0, the master, and the Small Mainboard's) to 2.
inline uint8 KernalProcessorNumber(void)
{
	return (uint8)(*(volatile uint8*)KERNAL_NMI_STATE_ADDRESS >> KERNAL_PROCESSOR_SHIFT);
}


SKernalBootBlock*	KernalFindBootBlock(bool bSum);
uint16				KernalBootBlockSum(SKernalBootBlock* psBlock);
void				KernalStartSatellites(void);
void				KernalSatellite(void);


#endif // __KERNAL_PROCESSORS_H__
