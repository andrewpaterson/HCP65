; A coprocessor program that uses Garth Wilson's maths tables (its multiplies and soft float read them,
; Libc65/MathTables) links this unit, as a program on the main processor links HCP65/User's UserMathTables.asm
; (CoprocessorPlan.txt C4).
; MathMult and MathInvertHigh have the addresses a program's code reaches them at on the main processor; a
; coprocessor's 1MB repeats every 16 banks, so $FB0000 and $FD0000 are its $0B:0000 and $0D:0000, where COPROC.DRV
; copies the kernal's tables when it loads the program.  CoprocMathTablesFlag sets COPROCESSOR_FLAG_MATH_TABLES in the
; program's header (CoprocVectors.asm), which tells the driver to; CoprocTablesStart ends the heap below them
; (CoprocStart.asm) and the program's code and data too (CAsm65Coprocessor::Make refuses a program that reaches them).

MathMult = 0xFB0000
MathInvertHigh = 0xFD0000
		.global MathMult
		.global MathInvertHigh

CoprocMathTablesFlag = 1
CoprocTablesStart = 0x0B0000
		.global CoprocMathTablesFlag
		.global CoprocTablesStart
