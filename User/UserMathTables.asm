; Garth Wilson's maths tables, which the kernal loads from the SD card (\OS\Math\MULT.BIN and INVERT.BIN) into main
; memory and maps into every process at the same address, so a program's multiplies and its soft float reach them
; there and its executable doesn't carry them.  Their layouts are Libc65/MathTables' MathMult.asm and MathInvert.asm:
; MathMult is 128KB at $FB0000; of INVERT only the upper half, MathInvertHigh (the soft float's divides), is loaded,
; 128KB at $FD0000.  Those are a process's addresses, the top of its banks under its own bank $FF; physically the
; tables are main memory's first four free banks ($400000 with one Memory Board).  INVERT's lower half (MathInvert)
; stays on the card: nothing here gives it an address, so a program that used it wouldn't link.  The kernal and
; boot.exe are built without the tables (MathTables="false").
;
; A program linked with this unit has the kernal load them at its start: UserStart calls KernalLoadMathTables, which it
; names weakly, so a program without this unit doesn't (TestBaseLibOnHCP65Plan.txt question 10).  The kernal loads them
; once; INIT calls it too, to say if they couldn't be.

MathMult = 0xFB0000
MathInvertHigh = 0xFD0000
		.global MathMult
		.global MathInvertHigh


; KernalLoadMathTables (HCP65User.h): the system call (COP 13) KERNAL_SYSTEM_CALL_MATH_TABLES, its SKernalSystemCall
; block on the stack with the rest of it zero, then the block's address, which A points to.  The result is in A.
KERNAL_SYSTEM_CALL_MATH_TABLES = 7
		.section text.KernalLoadMathTables, keep
		.global _KernalLoadMathTables
_KernalLoadMathTables:
		.dfunction "KernalLoadMathTables"
		.width (A, X), 16
		pea 0
		pea 0
		pea 0
		pea 0
		pea 0
		pea 0
		pea 0
		pea 0
		pea 0
		pea KERNAL_SYSTEM_CALL_MATH_TABLES
		tsc
		inc A
		pea 0
		pha
		tsc
		inc A
		cop 13
		tay
		tsc
		clc
		adc 24
		tcs
		tya
		rtl
