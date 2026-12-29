#include "Kernal.h"
#include "KernalDevices.h"
#include "KernalInterrupts.h"


#define KERNAL_REGISTER_BAD_ACCESS		1
#define KERNAL_REGISTER_TIMER_SPEED		6
#define KERNAL_REGISTER_NMI_STATE		7
#define KERNAL_NMI_CLEAR_SOURCES		0x0F
#define KERNAL_NMI_ENABLE				0x10
#define KERNAL_NMI_DISABLE				0x20
#define KERNAL_REGISTER_BOARD_STATE		10
#define KERNAL_NO_BAD_ACCESS			0x01		//Bad Access's D0: 0 once there has been one.
#define KERNAL_BOARD_STATE_HALF			0x03		//Board State's D0 and D1: which half of the presence bits was read,
#define KERNAL_BOARD_STATE_LOW			0x01		//S0 to S5
#define KERNAL_BOARD_STATE_HIGH			0x02		//or S6 to S11, on D2 to D7.
#define KERNAL_BOARD_STATE_BAD_ACCESS	0x80		//The high half's S11: the Bad Access board is fitted.


SKernalInterrupt	gasKernalInterrupts[KERNAL_NUM_DEVICE_SLOTS];
volatile uint8		gbKernalMainBusBusy;
volatile uint32		guiKernalTicks;
volatile uint32		guiKernalInterrupts;
uint32				guiKernalClockRate;
static bool			gbKernalBadAccessBoard;		//The Bad Access board is fitted (KernalHasBadAccessBoard).

//Start.asm's KernalIrq and KernalNmi save registers here (without the stack).
extern "C" uint16	gauiKernalIrqSave[5];
extern "C" uint16	guiKernalNmiSave;
extern "C" uint16	guiKernalNmiSaveD;
extern "C" uint8	guiKernalNmiClaim;
extern "C" uint16	guiKernalNmiReleaseA;
extern "C" uint16	guiKernalNmiNext;	//The next NMI's direct page's offset from KERNAL_NMI_PAGE (Start.asm).
uint16				gauiKernalIrqSave[5];
uint16				guiKernalNmiSave;
uint16				guiKernalNmiSaveD;
uint8				guiKernalNmiClaim;		//Start.asm's NMI handler: register 4 as it found it, until its slot has it.
uint16				guiKernalNmiReleaseA;	//Its A, while it lets bank 0 go before its RTI (KernalNmiRestore).
uint16				guiKernalNmiNext;


//////////////////////////////////////////////////////////////////////////
//
// The processor's clock in Hz, to the nearest kHz: the cycles of
// KernalCountClockLoops over KERNAL_CLOCK_TICKS of the timer's ticks
// (KernalInterrupts.h), at KERNAL_TICKS_PER_SECOND.  The timer must be at
// KERNAL_TICK_SPEED, and its NMIs are masked while it counts.
//
//////////////////////////////////////////////////////////////////////////
static uint32 KernalMeasureClockRate(void)
{
	uint32	uiLoops;
	uint64	uiCycles;
	uint64	uiRate;

	uiLoops = KernalCountClockLoops();
	uiCycles = KERNAL_CLOCK_START_CYCLES + (uint64)uiLoops * KERNAL_CLOCK_LOOP_CYCLES + (uint64)(uiLoops >> 16) * KERNAL_CLOCK_WRAP_CYCLES +
			   (uint64)(KERNAL_CLOCK_TICKS - 1) * KERNAL_CLOCK_TICK_CYCLES;
	uiRate = ((uiCycles * KERNAL_TICKS_PER_SECOND / KERNAL_CLOCK_TICKS + 500) / 1000) * 1000;
	return (uiRate > 0xFFFFFFFFULL) ? 0xFFFFFFFF : (uint32)uiRate;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the Bad Access board is fitted: Board State gives one half of the
// presence bits at each read, then the other, and says which.  Without a
// board, or a Board Presence board that changes halves, nothing sure drives
// register 1's D0, so it isn't believed.
//
//////////////////////////////////////////////////////////////////////////
static bool KernalHasBadAccessBoard(void)
{
	uint8	uiLow;
	uint8	uiHigh;
	uint8	uiSwap;

	uiLow = KernalReadRegister(KERNAL_REGISTER_BOARD_STATE);
	uiHigh = KernalReadRegister(KERNAL_REGISTER_BOARD_STATE);
	if ((uiLow & KERNAL_BOARD_STATE_HALF) == KERNAL_BOARD_STATE_HIGH)
	{
		uiSwap = uiLow;
		uiLow = uiHigh;
		uiHigh = uiSwap;
	}
	if (((uiLow & KERNAL_BOARD_STATE_HALF) != KERNAL_BOARD_STATE_LOW) || ((uiHigh & KERNAL_BOARD_STATE_HALF) != KERNAL_BOARD_STATE_HIGH) ||
		!(uiHigh & KERNAL_BOARD_STATE_BAD_ACCESS))
	{
		return false;
	}
	KernalWriteRegister(KERNAL_REGISTER_BAD_ACCESS, 0);
	return (KernalReadRegister(KERNAL_REGISTER_BAD_ACCESS) & KERNAL_NO_BAD_ACCESS) != 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the program that was running has written to a bank it hasn't
// since this was last asked.  The board's flag is cleared even if
// the board wasn't found, as it would hold IRQ low for good.
//
//////////////////////////////////////////////////////////////////////////
bool KernalTakeBadAccess(void)
{
	uint8	uiFlag;

	uiFlag = KernalReadRegister(KERNAL_REGISTER_BAD_ACCESS);
	if (uiFlag & KERNAL_NO_BAD_ACCESS)
	{
		return false;
	}
	KernalWriteRegister(KERNAL_REGISTER_BAD_ACCESS, 0);
	return gbKernalBadAccessBoard;
}


//////////////////////////////////////////////////////////////////////////
//
// No handlers yet (the table is bss), the processor's clock measured
// against the timer (guiKernalClockRate, and the status's), and the NMI
// timer ticking every 3.90625ms: KernalNmi counts the ticks, and they end
// a wait.  And whether the Bad Access board is fitted.
//
//////////////////////////////////////////////////////////////////////////
void KernalInitInterrupts(void)
{
	gbKernalMainBusBusy = 0;
	gbKernalBadAccessBoard = KernalHasBadAccessBoard();
	KernalWriteRegister(KERNAL_REGISTER_TIMER_SPEED, KERNAL_TICK_SPEED);
	guiKernalClockRate = KernalMeasureClockRate();
	gsKernalStatus.uiClockRate = guiKernalClockRate;
	KernalWriteRegister(KERNAL_REGISTER_NMI_STATE, KERNAL_NMI_CLEAR_SOURCES | KERNAL_NMI_ENABLE);
}


//////////////////////////////////////////////////////////////////////////
//
// IRQs disabled and the NMI timer's NMI off, its pending NMIs cleared: the
// boot loader stops them before it overwrites the vectors.  Every
// handler must be gone already (KernalStopDrivers).
//
//////////////////////////////////////////////////////////////////////////
void KernalStopInterrupts(void)
{
	KernalInterruptsOff();
	KernalWriteRegister(KERNAL_REGISTER_NMI_STATE, KERNAL_NMI_CLEAR_SOURCES | KERNAL_NMI_DISABLE);
}


//////////////////////////////////////////////////////////////////////////
//
// The device in uiSlot interrupts through fHandler (given pvContext).
// puiFlags is its Flags register (Flags & Interrupt board), or NULL if it
// hasn't one (then its handler must be trusted).
//
//////////////////////////////////////////////////////////////////////////
void KernalSetInterruptHandler(uint16 uiSlot, KernalInterruptHandler fHandler, void* pvContext, volatile uint8* puiFlags, bool bTrusted)
{
	SKernalInterrupt*	psInterrupt;

	if (uiSlot >= KERNAL_NUM_DEVICE_SLOTS)
	{
		return;
	}
	KernalInterruptsOff();
	psInterrupt = &gasKernalInterrupts[uiSlot];
	psInterrupt->pvContext = pvContext;
	psInterrupt->puiFlags = puiFlags;
	psInterrupt->uiTrusted = bTrusted ? 1 : 0;
	psInterrupt->uiPending = 0;
	psInterrupt->fHandler = fHandler;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void KernalClearInterruptHandler(uint16 uiSlot)
{
	if (uiSlot >= KERNAL_NUM_DEVICE_SLOTS)
	{
		return;
	}
	KernalInterruptsOff();
	gasKernalInterrupts[uiSlot].fHandler = NULL;
	gasKernalInterrupts[uiSlot].uiPending = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The tick count, read until two reads agree (an NMI can count it between
// its two words).
//
//////////////////////////////////////////////////////////////////////////
uint32 KernalTicks(void)
{
	uint32	uiTicks;

	do
	{
		uiTicks = guiKernalTicks;
	}
	while (uiTicks != guiKernalTicks);
	return uiTicks;
}
