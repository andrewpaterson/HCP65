; Garth Wilson's maths tables at the addresses the differential runner loads them to, in the simulator's 2MB above
; Libc65's heap (0x080000 to 0x100000): a program linked with this unit doesn't carry them, as an HCP65 program doesn't
; (HCP65/User's UserMathTables.asm, whose kernal maps them at 0xFB0000 and 0xFD0000), so it has the 448KB from
; CPP65_PROGRAM_ADDRESS to the heap to itself and Libc65.  The runner (TestCPPConformance.cpp's DifferentialTarget)
; reads MULT.HEX and INVERT.HEX's upper half from this folder into memory at these addresses before the program runs
; (CppCompilerLib's DifferentialTestingPlan.txt step 14).  Each starts on a bank, as MathMult.asm and MathInvert.asm's
; do.  INVERT's lower half, MathInvert, is read by nothing the compiler links, so it has no address here.

MathMult = 0x100000
MathInvertHigh = 0x120000
		.global MathMult
		.global MathInvertHigh
