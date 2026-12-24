; The Processor Board's registers and memory in kernal mode before the Native Latch is set, for the machines' programs.


MPU_RAM				= 0x080000
DEVICE_RESET_1_7	= 0x100003
DEVICE_RESET_16_19	= 0x100005
TIMER_SPEED			= 0x100006
NMI_STATE			= 0x100007
PROCESS_ID			= 0x100008

NMI_ENABLE			= 0x10		; Written.
NMI_DISABLE			= 0x20
NMI_CLEAR			= 0x0F		; The timer's flag and the three breaks'.
NMI_ENABLED			= 0x10		; Read.

RESETS_1_7			= 0xA8		; What the programs write, for the machines' tests to look for.
RESETS_16_19		= 0x05

PASSED				= 0xA5		; The Process ID once every step has passed.
FAILED				= 0x80		; Or this and the first step that went wrong.
