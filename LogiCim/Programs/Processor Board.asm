; Tests the Processor Board's own memory and registers, from MPU ROM, for LogiCim's tests of the machines.
;
; It stays in emulation mode, so the Native Latch is never set: kernal mode is forced, MPU ROM is at $000000 and MPU RAM
; at $080000.  It needs no stack, no interrupts and no main memory.
;
; Each step's number goes to the Process ID register before the step, where the machine's test sees it on the Kernal Mode
; board's PID pins.  X keeps the first step that went wrong, and the rest are still run.  At the end the Process ID is
; PASSED, or FAILED plus that step.  An interrupt or a BRK stops the processor, so the number of its step stays.


		.include "Registers.inc"


		.section rodata.EmulationVectors, at 0xFFF4, keep
		.word Stopped				; $FFF4 COP
		.word 0						; $FFF6
		.word Stopped				; $FFF8 ABORT
		.word Stopped				; $FFFA NMI
		.word Start					; $FFFC RESET
		.word Stopped				; $FFFE IRQ and BRK


		.section text.Start, at 0x8000, keep
Start:
		.width (A, X), 8
		sei
		cld
		ldx 0

		; 1: MPU ROM's data, read with the bank byte in the address.
		lda 1
		sta [PROCESS_ID]:24
		lda [Pattern]:24
		cmp 0x5A
		bne Step1Failed
		lda [Pattern + 1]:24
		cmp 0xA5
		beq Step2
Step1Failed:
		ldx 1

		; 2: MPU RAM, its first and last bytes and two whose addresses are each other's inverse.
Step2:
		lda 2
		sta [PROCESS_ID]:24
		lda 0x3C
		sta [MPU_RAM]:24
		lda 0xC3
		sta [MPU_RAM + 0x7FFFF]:24
		lda 0x96
		sta [MPU_RAM + 0x2AAAA]:24
		lda 0x69
		sta [MPU_RAM + 0x55555]:24
		lda [MPU_RAM]:24
		cmp 0x3C
		bne Step2Failed
		lda [MPU_RAM + 0x7FFFF]:24
		cmp 0xC3
		bne Step2Failed
		lda [MPU_RAM + 0x2AAAA]:24
		cmp 0x96
		bne Step2Failed
		lda [MPU_RAM + 0x55555]:24
		cmp 0x69
		beq Step3
Step2Failed:
		cpx 0
		bne Step3
		ldx 2

		; 3: the Process ID reads back.
Step3:
		lda 3
		sta [PROCESS_ID]:24
		lda [PROCESS_ID]:24
		cmp 3
		beq Step4
		cpx 0
		bne Step4
		ldx 3

		; 4: the timer's speed, three bits.
Step4:
		lda 4
		sta [PROCESS_ID]:24
		lda 5
		sta [TIMER_SPEED]:24
		lda [TIMER_SPEED]:24
		and 7
		cmp 5
		beq Step5
		cpx 0
		bne Step5
		ldx 4

		; 5: the devices' resets, read back as they were written, as the kernal changes one by reading them all.  D0 has no
		; device in the first and reads as 1.  The machine's test looks at the Device Reset board's pins as well.
Step5:
		lda 5
		sta [PROCESS_ID]:24
		lda RESETS_1_7
		sta [DEVICE_RESET_1_7]:24
		lda RESETS_16_19
		sta [DEVICE_RESET_16_19]:24
		lda [DEVICE_RESET_1_7]:24
		and 0xFE
		cmp RESETS_1_7
		bne Step5Failed
		lda [DEVICE_RESET_16_19]:24
		and 0x0F
		cmp RESETS_16_19
		beq Step6
Step5Failed:
		cpx 0
		bne Step6
		ldx 5

		; 6: NMIs disabled and enabled.  Their flags are cleared first: they can be set at power-up, which would
		; interrupt as soon as NMIs are enabled.
Step6:
		lda 6
		sta [PROCESS_ID]:24
		lda NMI_DISABLE | NMI_CLEAR
		sta [NMI_STATE]:24
		lda [NMI_STATE]:24
		and NMI_ENABLED
		bne Step6Failed
		lda NMI_ENABLE
		sta [NMI_STATE]:24
		lda [NMI_STATE]:24
		and NMI_ENABLED
		bne Finished
Step6Failed:
		cpx 0
		bne Finished
		ldx 6

Finished:
		lda PASSED
		cpx 0
		beq Report
		txa
		ora FAILED
Report:
		sta [PROCESS_ID]:24
Stopped:
		stp
		bra Stopped


		.section rodata.Pattern, at 0x9000, keep
Pattern:
		.byte 0x5A, 0xA5
