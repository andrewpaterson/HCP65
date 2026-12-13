; threads.exe's I flag (ThreadsTest.cpp): extern "C" void ThreadsInterruptsOff(void) and ThreadsInterruptsOn(void), sei
; and cli, for its check of the timer's turns with I set (Kernal/ThreadsPlan.txt T5).

		.section text.ThreadsInterrupts
		.global _ThreadsInterruptsOff, _ThreadsInterruptsOn
_ThreadsInterruptsOff:
		.dfunction "ThreadsInterruptsOff"
		.width (A, X), 16
		sei
		rtl

_ThreadsInterruptsOn:
		.dfunction "ThreadsInterruptsOn"
		.width (A, X), 16
		cli
		rtl
