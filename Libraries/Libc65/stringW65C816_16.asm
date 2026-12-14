; memcpy, memmove, memset, memcmp and strlen for the W65C816, whose size_t is 16 bits, and BaseLib's MemSwp
; (with a size length, size being size_t there): what C and BaseLib's natural arrays (SArrayNaturalSize::Copy
; and the like, BaseLib's ArrayBlock.h) call.  stringW65C816.asm has the 32 suffixed ones, with 32 bit
; counts, and the other string functions.  The count is pushed as 2 bytes and kept
; in a word, but the pointers are 24 bit and a block can still cross into the next bank:
; the moves (mvn and mvp) stop at a bank's end as stringW65C816.asm's do.  Y never wraps in the
; others ([[D + n]:24 + Y] adds Y to all 24 bits).  A move runs its mvn or mvp from the stack
; (StackMove, as stringW65C816.asm's: Kernal/ThreadsPlan.txt Q15 (c1)): nothing changes the
; code, so these are reentrant and a program's threads may share them.
; The calling convention is the compiler's register arguments (IR816Backend.h, W65C816.txt):
; the first argument (a pointer) in A (low) and X (high), and the next that fits (a count, or
; memset's value) in Y, the rest pushed last first (pointers 4 bytes, size and int 2); A and
; X are 16 bits wide on the way in and out, the result is in A (low) and X (high), D and the
; data bank are kept and A, X and Y change.  The register entries are name.<registers> (the
; compiler's suffix); the plain names are stack entries that load the registers and call them.
; The moves (but memset within one bank, which works from S) push Y, X and A, the data bank,
; 12 bytes of locals and D, and point D at the stack:
;	D + 1		the caller's D
;	D + 3		Count: the bytes of this move less 1
;	D + 5		Dst: the destination (memmove down: its last byte)
;	D + 9		Src: the source (memmove down: its last byte)
;	D + 13		Bytes: the bytes left
;	D + 15		the caller's data bank
;	D + 16		Argument: the destination (A and X)
;	D + 20		RegisterY: memcpy's and memmove's count, memset's value
;	D + 22		the return address
;	D + 25		Pushed: memcpy's and memmove's source, memset's count

Count		= 3
Dst			= 5
Src			= 9
Bytes		= 13
Argument	= 16
RegisterY	= 20
Pushed		= 25


		.section text.MemMove816_16
		.global _memcpy, _memmove, _memset, _memcpy.axssy, _memmove.axssy, _memset.axy

_memcpy:
		.width (A, X), 16
		lda [S + 10]
		pha
		lda [S + 10]
		pha
		lda [S + 16]
		tay
		lda [S + 10]
		tax
		lda [S + 8]
		jsl _memcpy.axssy
		ply
		ply
		rtl

_memmove:
		.width (A, X), 16
		lda [S + 10]
		pha
		lda [S + 10]
		pha
		lda [S + 16]
		tay
		lda [S + 10]
		tax
		lda [S + 8]
		jsl _memmove.axssy
		ply
		ply
		rtl

_memset:
		.width (A, X), 16
		lda [S + 10]
		pha
		lda [S + 10]
		tay
		lda [S + 8]
		tax
		lda [S + 6]
		jsl _memset.axy
		ply
		rtl

; void* memcpy(void* pvDest, const void* pvSource, size_t uiBytes)
_memcpy.axssy:
		.width (A, X), 16
		phy
		phx
		pha
		phb
		pea 0
		pea 0
		pea 0
		pea 0
		pea 0
		pea 0
		phd
		tsc
		tcd
		jsr Arguments
		brl MoveUp

; void* memmove(void* pvDest, const void* pvSource, size_t uiBytes): up unless the
; destination is above the source and in it.
_memmove.axssy:
		.width (A, X), 16
		phy
		phx
		pha
		phb
		pea 0
		pea 0
		pea 0
		pea 0
		pea 0
		pea 0
		phd
		tsc
		tcd
		jsr Arguments
		lda [D + Dst + 2]
		cmp [D + Src + 2]
		bne Ordered
		lda [D + Dst]
		cmp [D + Src]
Ordered:
		.width (A, X), 16
		bcc ToUp
		beq ToUp
		clc
		lda [D + Src]
		adc [D + Bytes]
		tax
		lda [D + Src + 2]
		adc 0
		cmp [D + Dst + 2]
		bne Ended
		txa
		cmp [D + Dst]
Ended:
		.width (A, X), 16
		bcc ToUp
		beq ToUp
		brl MoveDown
ToUp:
		.width (A, X), 16
		brl MoveUp

; void* memset(void* pvDest, int iValue, size_t uiBytes): as stringW65C816.asm's memset.
; Within one bank, without a frame (the arguments are read from S), the data bank set to the
; destination's and the value's byte twice in a word stored 16 bytes at a time, then the
; words and the byte left; otherwise (or for 0 bytes) the first byte, then each from the one
; before.
_memset.axy:
		.width (A, X), 16
		phy
		phx
		pha
		lda [S + 10]
		beq MemsetMove
		clc
		adc [S + 1]
		bcs MemsetMove
		phb
		sep m
		lda [S + 4]
		pha
		plb
		lda [S + 6]
		xba
		lda [S + 6]
		rep m
		pha
		lda [S + 4]
		tay
		lda [S + 13]
		lsr A
		lsr A
		lsr A
		lsr A
		beq MemsetWords
		tax
		lda [S + 1]
MemsetSixteen:
		.width (A, X), 16
		sta [0 + Y]
		sta [2 + Y]
		sta [4 + Y]
		sta [6 + Y]
		sta [8 + Y]
		sta [10 + Y]
		sta [12 + Y]
		sta [14 + Y]
		tya
		clc
		adc 16
		tay
		lda [S + 1]
		dex
		bne MemsetSixteen
MemsetWords:
		.width (A, X), 16
		lda [S + 13]
		and 14
		lsr A
		beq MemsetByte
		tax
		lda [S + 1]
MemsetWord:
		.width (A, X), 16
		sta [0 + Y]
		iny
		iny
		dex
		bne MemsetWord
MemsetByte:
		.width (A, X), 16
		lda [S + 13]
		and 1
		beq MemsetDone
		sep m
		lda [S + 1]
		sta [0 + Y]
		rep m
MemsetDone:
		.width (A, X), 16
		ply
		plb
		pla
		plx
		ply
		rtl
MemsetMove:
		.width (A, X), 16
		phb
		pea 0
		pea 0
		pea 0
		pea 0
		pea 0
		pea 0
		phd
		tsc
		tcd
		lda [D + Pushed]
		bne Set
		brl Exit
Set:
		.width (A, X), 16
		sep m
		lda [D + RegisterY]
		sta [[D + Argument]:24]
		rep m
		lda [D + Argument]
		sta [D + Src]
		clc
		adc 1
		sta [D + Dst]
		lda [D + Argument + 2]
		sta [D + Src + 2]
		adc 0
		sta [D + Dst + 2]
		lda [D + Pushed]
		dec A
		sta [D + Bytes]

; Moves up while there are bytes left: as many as the rest of the source's and the
; destination's banks hold.
MoveUp:
		.width (A, X), 16
		lda [D + Bytes]
		beq Exit
		dec A
		sta [D + Count]
		lda [D + Src]
		eor 65535
		cmp [D + Count]
		bcs UpSource
		sta [D + Count]
UpSource:
		.width (A, X), 16
		lda [D + Dst]
		eor 65535
		cmp [D + Count]
		bcs UpDestination
		sta [D + Count]
UpDestination:
		.width (A, X), 16
		lda 0x54
		jsr StackMove
		sec
		lda [D + Src]
		adc [D + Count]
		sta [D + Src]
		lda [D + Src + 2]
		adc 0
		sta [D + Src + 2]
		sec
		lda [D + Dst]
		adc [D + Count]
		sta [D + Dst]
		lda [D + Dst + 2]
		adc 0
		sta [D + Dst + 2]
		jsr Moved
		bra MoveUp

; The result is the destination argument.
Exit:
		.width (A, X), 16
		lda [D + Argument]
		ldx [D + Argument + 2]
		pld
		ply
		ply
		ply
		ply
		ply
		ply
		plb
		ply
		ply
		ply
		rtl

; Moves down from the ends while there are bytes left, as many as the source's and the
; destination's banks hold below them.
MoveDown:
		.width (A, X), 16
		clc
		lda [D + Src]
		adc [D + Bytes]
		sta [D + Src]
		lda [D + Src + 2]
		adc 0
		sta [D + Src + 2]
		clc
		lda [D + Dst]
		adc [D + Bytes]
		sta [D + Dst]
		lda [D + Dst + 2]
		adc 0
		sta [D + Dst + 2]
		lda [D + Src]
		bne SourceEnd
		dec [D + Src + 2]
SourceEnd:
		.width (A, X), 16
		dec [D + Src]
		lda [D + Dst]
		bne DestinationEnd
		dec [D + Dst + 2]
DestinationEnd:
		.width (A, X), 16
		dec [D + Dst]
DownLoop:
		.width (A, X), 16
		lda [D + Bytes]
		beq Exit
		dec A
		sta [D + Count]
		lda [D + Src]
		cmp [D + Count]
		bcs DownSource
		sta [D + Count]
DownSource:
		.width (A, X), 16
		lda [D + Dst]
		cmp [D + Count]
		bcs DownDestination
		sta [D + Count]
DownDestination:
		.width (A, X), 16
		lda 0x44
		jsr StackMove
		clc
		lda [D + Src]
		sbc [D + Count]
		sta [D + Src]
		lda [D + Src + 2]
		sbc 0
		sta [D + Src + 2]
		clc
		lda [D + Dst]
		sbc [D + Count]
		sta [D + Dst]
		lda [D + Dst + 2]
		sbc 0
		sta [D + Dst + 2]
		jsr Moved
		bra DownLoop

; Copies the destination, source and size arguments to Dst, Src and Bytes.
Arguments:
		.width (A, X), 16
		lda [D + Argument]
		sta [D + Dst]
		lda [D + Argument + 2]
		sta [D + Dst + 2]
		lda [D + Pushed]
		sta [D + Src]
		lda [D + Pushed + 2]
		sta [D + Src + 2]
		lda [D + RegisterY]
		sta [D + Bytes]
		rts

; Bytes -= Count + 1 (the clear carry takes the 1 more).
Moved:
		.width (A, X), 16
		clc
		lda [D + Bytes]
		sbc [D + Count]
		sta [D + Bytes]
		rts

; Moves [D + Count] + 1 bytes from [D + Src] to [D + Dst] with the block move whose opcode is in A (0x54 mvn, up;
; 0x44 mvp, down, from the last bytes), run from the stack: its banks are its operand, and code a program's threads
; share mustn't change (Kernal/ThreadsPlan.txt Q15 (c1)).  The move and an rtl are pushed (above S, where an
; interrupt's frame can't reach them), then this code's return and the move's address less 1, and an rtl goes there.
StackMove:
		.width (A, X), 16
		tax
		lda [D + Src + 2]
		and 0x00FF
		ora 0x6B00
		pha
		phx
		sep m
		lda [D + Dst + 2]
		sta [S + 2]
		phk
		rep m
		per StackBack
		sep m
		lda 0
		pha
		rep m
		tsc
		clc
		adc 4
		pha
		ldx [D + Src]
		ldy [D + Dst]
		lda [D + Count]
		rtl
StackBack:
		.width (A, X), 16
		nop
		pla
		pla
		rts


; int memcmp(const void* pv1, const void* pv2, size_t uiBytes): words while there
; are two bytes left, then the byte left; the bytes of a word that differs are compared first
; to last.  It takes the first pointer in A and X and the count in Y (memcmp.axssy), pushes them,
; 4 bytes of locals and D, and points D at the stack:
;	D + 1		the caller's D
;	D + 3		Save: the two bytes that differ
;	D + 7		First: the first pointer (A and X)
;	D + 11		Length: the count (Y)
;	D + 13		the return address
;	D + 16		Second: the second pointer (pushed)

Save		= 3
First		= 7
Length		= 11
Second		= 16


		.section text.Memcmp816_16
		.global _memcmp, _memcmp.axssy

_memcmp:
		.width (A, X), 16
		lda [S + 10]
		pha
		lda [S + 10]
		pha
		lda [S + 16]
		tay
		lda [S + 10]
		tax
		lda [S + 8]
		jsl _memcmp.axssy
		ply
		ply
		rtl

_memcmp.axssy:
		.width (A, X), 16
		phy
		phx
		pha
		pea 0
		pea 0
		phd
		tsc
		tcd
		ldy 0
		lda [D + Length]
		lsr A
		beq MemcmpOdd
		tax
MemcmpWord:
		.width (A, X), 16
		lda [[D + First]:24 + Y]
		cmp [[D + Second]:24 + Y]
		bne MemcmpWordDiffers
		iny
		iny
		dex
		bne MemcmpWord
MemcmpOdd:
		.width (A, X), 16
		lda [D + Length]
		and 1
		beq MemcmpSame
		sep m
		lda [[D + First]:24 + Y]
		cmp [[D + Second]:24 + Y]
		bne Difference
		rep m
MemcmpSame:
		.width (A, X), 16
		lda 0
		pld
		tay
		tsc
		clc
		adc 10
		tcs
		tya
		rtl
MemcmpWordDiffers:
		.width (A, X), 16
		sep m
		lda [[D + First]:24 + Y]
		cmp [[D + Second]:24 + Y]
		bne Difference
		iny
		lda [[D + First]:24 + Y]

; The result of a compare that found two bytes that differ at Y: the first's (in A, 8 bits
; wide) less the second's, as unsigned chars.
Difference:
		.width A, 8
		.width X, 16
		rep m
		and 255
		sta [D + Save]
		lda [[D + Second]:24 + Y]
		and 255
		sta [D + Save + 2]
		lda [D + Save]
		sec
		sbc [D + Save + 2]
		pld
		tay
		tsc
		clc
		adc 10
		tcs
		tya
		rtl


		.section text.MemSwp816_16
		.global _MemSwp__FPKvPKvj, _MemSwp__FPKvPKvj.axssy

; void MemSwp(const void* pv1, const void* pv2, size uiLength) (BaseLib's StringHelper.h; MemSwp,
; with an lsize length, is stringW65C816.asm's): a word at a time, then the byte left,
; Y running up from both pointers.  The register entry (the compiler's register arguments: pv1
; in A and X, pv2 pushed, uiLength in Y) pushes uiLength and pv1 and points D at the stack: pv1
; is at D + 3, the length at D + 7, then the return address, and pv2 at D + 12.
MemSwp16P1	= 3
MemSwp16Length	= 7
MemSwp16P2	= 12

_MemSwp__FPKvPKvj.axssy:
		.width (A, X), 16
		phy
		phx
		pha
		phd
		tsc
		tcd
		ldy 0
		lda [D + MemSwp16Length]
		lsr A
		beq MemSwpOdd
		tax
MemSwpWord:
		.width (A, X), 16
		lda [[D + MemSwp16P1]:24 + Y]
		pha
		lda [[D + MemSwp16P2]:24 + Y]
		sta [[D + MemSwp16P1]:24 + Y]
		pla
		sta [[D + MemSwp16P2]:24 + Y]
		iny
		iny
		dex
		bne MemSwpWord
MemSwpOdd:
		.width (A, X), 16
		lda [D + MemSwp16Length]
		and 1
		beq MemSwpDone
		sep m
		lda [[D + MemSwp16P1]:24 + Y]
		pha
		lda [[D + MemSwp16P2]:24 + Y]
		sta [[D + MemSwp16P1]:24 + Y]
		pla
		sta [[D + MemSwp16P2]:24 + Y]
		rep m
MemSwpDone:
		.width (A, X), 16
		pld
		tsc
		clc
		adc 6
		tcs
		rtl

; The stack entry (function pointers, assembly): pushes pv2 again under its return address, loads pv1 and uiLength
; into A, X and Y and calls the register entry.
_MemSwp__FPKvPKvj:
		.width (A, X), 16
		lda [S + 10]
		pha
		lda [S + 10]
		pha
		lda [S + 16]
		tay
		lda [S + 10]
		tax
		lda [S + 8]
		jsl _MemSwp__FPKvPKvj.axssy
		ply
		ply
		rtl


		.section text.Strlen816_16
		.global _strlen, _strlen.ax

_strlen:
		.width (A, X), 16
		lda [S + 6]
		tax
		lda [S + 4]
		bra _strlen.ax

; size_t strlen(const char* sz): sz's length, counted in Y (a word), or 65535 (MAX_SIZE)
; when there is no zero in its first 65535 bytes: what BaseLib's StrLen (natural strings) uses.
; It takes sz in A and X (strlen.ax), pushes it and D and points D at the stack: sz is at D + 3.
_strlen.ax:
		.width (A, X), 16
		phx
		pha
		phd
		tsc
		tcd
		sep m
		ldy 0
Strlen16Char:
		.width A, 8
		.width X, 16
		lda [[D + 3]:24 + Y]
		beq Strlen16Done
		iny
		cpy 65535
		bne Strlen16Char
Strlen16Done:
		.width A, 8
		.width X, 16
		rep m
		tya
		pld
		ply
		ply
		rtl


; The bit array functions (BaseLib's IntegerHelper.h) with size (16 bit) counts and results:
; FindFirstSetBit, FindFirstClearBit, FindLastSetBit and FindLastClearBit (FindNextSetBit and
; FindNextClearBit are C++ on them), as stringW65C816.asm's Large ones but with the count of words
; in X (first) or Y the byte offset (last) only: a size count of bits is at most 8KB.  And
; FindFirstClearBit(uint32) and FindFirstSetBit(uint64): the lowest clear (set) bit's index, or
; the width when there is none (as __builtin_ctzl and ctzll).  ARRAY_ELEMENT_NOT_FOUND ($FFFF)
; when the array has none.  The array functions take their arguments in registers (the stack
; entries load them with Bits16Stack): they push Y, X and A, 2 bytes of locals and D, and point D
; at the stack:
;	D + 1		the caller's D
;	D + 3		BitInvert16: 0 or $FFFF
;	D + 5		BitArray16: the array (A then X)
;	D + 9		BitBits16: the count of bits (Y)
;	D + 11		the return address
; Bits16Return pops the 8 bytes above D's.

BitInvert16	= 3
BitArray16	= 5
BitBits16	= 9


		.section text.Bits816_16
		.relax
		.global _FindFirstSetBit__FPvj, _FindFirstClearBit__FPvj, _FindLastSetBit__FPvj, _FindLastClearBit__FPvj
		.global _FindFirstClearBit__Fm, _FindFirstSetBit__Fy
		.global _FindFirstSetBit__FPvj.axy, _FindFirstClearBit__FPvj.axy, _FindLastSetBit__FPvj.axy, _FindLastClearBit__FPvj.axy
		.global _FindFirstClearBit__Fm.ax

_FindFirstSetBit__FPvj:
		.width (A, X), 16
		jsr Bits16Stack
		bra _FindFirstSetBit__FPvj.axy
_FindFirstClearBit__FPvj:
		.width (A, X), 16
		jsr Bits16Stack
		bra _FindFirstClearBit__FPvj.axy
_FindLastSetBit__FPvj:
		.width (A, X), 16
		jsr Bits16Stack
		bra _FindLastSetBit__FPvj.axy
_FindLastClearBit__FPvj:
		.width (A, X), 16
		jsr Bits16Stack
		bra _FindLastClearBit__FPvj.axy

; The stack entries' arguments (above the jsl's return address, and this jsr's) into A, X and Y.
Bits16Stack:
		.width (A, X), 16
		lda [S + 10]
		tay
		lda [S + 8]
		tax
		lda [S + 6]
		rts

; size FindFirstClearBit(uint32 uiBits) with uiBits in A (low) and X (high), the register entry.
_FindFirstClearBit__Fm.ax:
		.width (A, X), 16
		eor $FFFF
		bne FindWord32FoundByRegister
		txa
		eor $FFFF
		beq FindWord32NoneByRegister
		jsl BitsCtz16
		clc
		adc 16
		rtl
FindWord32NoneByRegister:
		.width (A, X), 16
		lda 32
		rtl
FindWord32FoundByRegister:
		.width (A, X), 16
		jsl BitsCtz16
		rtl

; size FindFirstSetBit(void* pvArray, size iArraySize)
_FindFirstSetBit__FPvj.axy:
		.width (A, X), 16
		phy
		phx
		pha
		pea 0
		bra FindFirst16

; size FindFirstClearBit(void* pvArray, size iArraySize)
_FindFirstClearBit__FPvj.axy:
		.width (A, X), 16
		phy
		phx
		pha
		pea $FFFF
FindFirst16:
		.width (A, X), 16
		phd
		tsc
		tcd
		ldy 0
		lda [D + BitBits16]
		lsr A
		lsr A
		lsr A
		lsr A
		beq FindFirst16Part
		tax
FindFirst16Word:
		.width (A, X), 16
		lda [[D + BitArray16]:24 + Y]
		eor [D + BitInvert16]
		bne FindFirst16Found
		iny
		iny
		dex
		bne FindFirst16Word
FindFirst16Part:
		.width (A, X), 16
		lda [D + BitBits16]
		and 15
		beq FindFirst16None
		asl A
		tax
		lda [[D + BitArray16]:24 + Y]
		eor [D + BitInvert16]
		and [BitsMasks16 + X]:24
		bne FindFirst16Found
FindFirst16None:
		.width (A, X), 16
		lda $FFFF
		bra Bits16Return
FindFirst16Found:
		.width (A, X), 16
		jsl BitsCtz16
		sta [D + BitInvert16]
		tya
		asl A
		asl A
		asl A
		clc
		adc [D + BitInvert16]
Bits16Return:
		.width (A, X), 16
		pld
		tax
		tsc
		clc
		adc 8
		tcs
		txa
		rtl

; size FindLastSetBit(void* pvArray, size iArraySize)
_FindLastSetBit__FPvj.axy:
		.width (A, X), 16
		phy
		phx
		pha
		pea 0
		bra FindLast16

; size FindLastClearBit(void* pvArray, size iArraySize): Y starts at the last (partial) word.
_FindLastClearBit__FPvj.axy:
		.width (A, X), 16
		phy
		phx
		pha
		pea $FFFF
FindLast16:
		.width (A, X), 16
		phd
		tsc
		tcd
		lda [D + BitBits16]
		lsr A
		lsr A
		lsr A
		lsr A
		asl A
		tay
		lda [D + BitBits16]
		and 15
		beq FindLast16Words
		asl A
		tax
		lda [[D + BitArray16]:24 + Y]
		eor [D + BitInvert16]
		and [BitsMasks16 + X]:24
		bne FindLast16Found
FindLast16Words:
		.width (A, X), 16
		cpy 0
		beq FindLast16None
		dey
		dey
		lda [[D + BitArray16]:24 + Y]
		eor [D + BitInvert16]
		beq FindLast16Words
FindLast16Found:
		.width (A, X), 16
		jsl BitsLog2_16
		sta [D + BitInvert16]
		tya
		asl A
		asl A
		asl A
		clc
		adc [D + BitInvert16]
		bra Bits16Return
FindLast16None:
		.width (A, X), 16
		lda $FFFF
		bra Bits16Return

; size FindFirstClearBit(uint32 uiBits): D points at the stack, uiBits is at D + 6.
_FindFirstClearBit__Fm:
		.width (A, X), 16
		phd
		tsc
		tcd
		lda [D + 6]
		eor $FFFF
		bne FindWord32Found
		lda [D + 8]
		eor $FFFF
		beq FindWord32None
		jsl BitsCtz16
		clc
		adc 16
		pld
		rtl
FindWord32None:
		.width (A, X), 16
		lda 32
		pld
		rtl
FindWord32Found:
		.width (A, X), 16
		jsl BitsCtz16
		pld
		rtl

; size FindFirstSetBit(uint64 uiBits): D points at the stack, uiBits is at D + 6; Y is the
; found word's first bit.
_FindFirstSetBit__Fy:
		.width (A, X), 16
		phd
		tsc
		tcd
		ldy 0
		lda [D + 6]
		bne FindWord64Found
		ldy 16
		lda [D + 8]
		bne FindWord64Found
		ldy 32
		lda [D + 10]
		bne FindWord64Found
		ldy 48
		lda [D + 12]
		bne FindWord64Found
		lda 64
		pld
		rtl
FindWord64Found:
		.width (A, X), 16
		jsl BitsCtz16
		phy
		clc
		adc [S + 1]
		ply
		pld
		rtl
