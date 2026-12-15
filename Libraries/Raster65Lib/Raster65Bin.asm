		; Raster65BinAssembly: Raster65Bin (Raster65Bin.cpp) by hand, giving the same gsRaster65Bands and
		; gauiRaster65BandTriangles.  Each vertex is looked at once, its x and y copied to BIN_X and BIN_Y, or a y of 0xFFFF
		; for one no band can draw.  Then each triangle: the sign of the cross product of its edges says whether it faces the
		; eye, and the signs of the edges alone say which that is for about half of them.  For the rest the two products are
		; compared, each one word read from MathMult (the maths tables: a coprocessor program links CoprocMathTables.asm) when
		; the edges' lengths are bytes, as nearly all are, and R816_SMulWide16's when one isn't.  One that is drawn is kept, and
		; its costs go to its rows.  The rows are then divided, and one pass over the triangles kept makes the three lists: the
		; first where it goes, the others in this code's own tables, copied after it once their places are known.
		;
		; A row is kept as twice its number, which is its offset in a table of words; a last row is kept as the row after it.  D
		; is pointed at a page of the stack, on a page boundary; D + 5 to D + 22 are R816_SMulWide16's.  The data bank is
		; Raster65BinTables', whose tables are at the offsets below.

BIN_X			= 0x0000		; A vertex's x and y.
BIN_Y			= 0x2000
BIN_NUMBER		= 0x4000		; A triangle kept: its number, its first row and the row after its last.
BIN_FIRST		= 0x6000
BIN_AFTER		= 0x8000
BIN_LIST1		= 0xA000		; The second and third bands' lists, before they are copied.
BIN_LIST2		= 0xC000
BIN_MIDDLES		= 0xE000		; A row's: the triangles whose middle it is,
BIN_STARTS		= 0xE200		; the costs of those that start in it, the low words then the high,
BIN_STARTS_HIGH	= 0xE400
BIN_ENDS		= 0xE600		; of those that ended before it,
BIN_ENDS_HIGH	= 0xE800
BIN_COSTS		= 0xEA00		; and three times what the row costs.
BIN_COSTS_HIGH	= 0xEC00
BIN_SIZE		= 0xEE00

BIN_WIDTH		= 320 * 16		; RASTER65_WIDTH, RASTER65_HEIGHT and RASTER65_NEAREST (Raster65.h), the first two in subpixels.
BIN_HEIGHT		= 240 * 16
BIN_NEAREST		= 256
BIN_COLUMNS		= 320
BIN_BAND_ROWS	= 2 * 102		; RASTER65_BAND_ROWS, as rows are kept here.
BIN_COST_ROW	= 5				; RASTER65_COST_ROW and RASTER65_COST_CLEAR.  RASTER65_COST_PIXEL, 3, and
BIN_COST_CLEAR	= 140			; RASTER65_COST_TRIANGLE, 80, are shifts and adds.

		; On the direct page.
BIN_STACK		= 32			; The stack pointer to go back to.
BIN_TRIANGLE	= 34			; The triangle's offset in gauiRaster65Triangles,
BIN_LEFT_TO_DO	= 36			; its number less how many there are,
BIN_TRIANGLES	= 38			; and how many there are.
BIN_KEPT		= 40			; The triangles kept, times 2.
BIN_AX			= 42			; The first corner.
BIN_AY			= 44
BIN_BX			= 46			; The second and the third, from the first.
BIN_BY			= 48
BIN_CX			= 50
BIN_CY			= 52
BIN_CORNER		= 54			; The third corner's vertex, times 2.
BIN_LEAST		= 56			; The least and the most of the three, from the first.
BIN_MOST		= 58
BIN_ROW			= 60			; Its first row, and the row after its last.
BIN_ROW_AFTER	= 62
BIN_COST		= 64			; What each of its rows costs.
BIN_TEMP		= 66
BIN_TEMP_HIGH	= 68
BIN_PRODUCT		= 70
BIN_PRODUCT_HIGH = 72
BIN_TOP			= 74			; The rows covered, and the row after them.
BIN_END			= 76
BIN_LEFT		= 78			; The columns, in subpixels.
BIN_RIGHT		= 80
BIN_RUN			= 82			; The cost of a row, all but its triangles' set-up.
BIN_RUN_HIGH	= 84
BIN_TOTAL		= 86			; All the rows' costs.
BIN_TOTAL_HIGH	= 88
BIN_SHORT		= 90			; Three times what the bands so far are short of their shares.
BIN_SHORT_HIGH	= 92
BIN_LIMIT		= 94			; The last row a band may end before, and the first.
BIN_SOONEST		= 96
BIN_EDGE1		= 98			; The second and third bands' first rows.
BIN_EDGE2		= 100
BIN_COUNT0		= 102			; The bands' counts, times 2.
BIN_COUNT1		= 104
BIN_COUNT2		= 106
BIN_THIS		= 108			; The number of the triangle being put in the lists.
BIN_COST_HIGH	= 110			; With BIN_COST, a row's.


		.section bss.Raster65BinTables
		.align 0x10000
Raster65BinTables:
		.space BIN_SIZE


		.section text.Raster65BinAssembly
		.global _Raster65BinAssembly
_Raster65BinAssembly:
		.width (A, X), 16
		.relax
		phd
		phb
		tsc
		tax
		sec
		sbc 256
		and 0xFF00
		tcd
		dec A
		tcs
		stx [D + BIN_STACK]
		sep m
		lda Raster65BinTables >> 16
		pha
		plb
		rep m

		ldx 480
Raster65BinClear:
		stz [BIN_MIDDLES + X]
		stz [BIN_STARTS + X]
		stz [BIN_STARTS_HIGH + X]
		stz [BIN_ENDS + X]
		stz [BIN_ENDS_HIGH + X]
		dex
		dex
		bpl Raster65BinClear

		stz [D + BIN_KEPT]
		stz [D + BIN_TRIANGLE]
		stz [D + BIN_END]
		stz [D + BIN_RIGHT]
		lda 480
		sta [D + BIN_TOP]
		lda BIN_WIDTH
		sta [D + BIN_LEFT]
		lda [_guiRaster65NumTriangles]:24
		sta [D + BIN_TRIANGLES]
		bne Raster65BinSome
		brl Raster65BinCovered
Raster65BinSome:
		lda 0
		sec
		sbc [D + BIN_TRIANGLES]
		sta [D + BIN_LEFT_TO_DO]

		; The vertices: Raster65Drawable.  The carry is clear at Raster65BinKeepVertex.
		lda [_guiRaster65NumVertices]:24
		asl A
		sta [D + BIN_TEMP]
		ldx 0
		ldy 0
Raster65BinVertex:
		lda [_gasRaster65Screen + 4 + X]:24
		bmi Raster65BinNoVertex
		cmp BIN_NEAREST
		bcc Raster65BinNoVertex
		lda [_gasRaster65Screen + X]:24
		cmp BIN_WIDTH
		bcs Raster65BinNoVertex
		sta [BIN_X + Y]
		lda [_gasRaster65Screen + 2 + X]:24
		cmp BIN_HEIGHT
		bcs Raster65BinNoVertex
Raster65BinKeepVertex:
		sta [BIN_Y + Y]
		txa
		adc 12
		tax
		iny
		iny
		cpy [D + BIN_TEMP]
		bcc Raster65BinVertex
		bra Raster65BinTriangle
Raster65BinNoVertex:
		lda 0xFFFF
		clc
		bra Raster65BinKeepVertex

		; A triangle: its first corner, and the others from it.
Raster65BinTriangle:
		ldx [D + BIN_TRIANGLE]
		lda [_gauiRaster65Triangles + 4 + X]:24
		asl A
		sta [D + BIN_CORNER]
		lda [_gauiRaster65Triangles + 2 + X]:24
		asl A
		tay
		lda [_gauiRaster65Triangles + X]:24
		asl A
		tax
		lda [BIN_Y + X]
		bmi Raster65BinNext1
		sta [D + BIN_AY]
		lda [BIN_X + X]
		sta [D + BIN_AX]
		ldx [D + BIN_CORNER]
		lda [BIN_Y + Y]
		bmi Raster65BinNext1
		sec
		sbc [D + BIN_AY]
		sta [D + BIN_BY]
		lda [BIN_X + Y]
		sec
		sbc [D + BIN_AX]
		sta [D + BIN_BX]
		lda [BIN_Y + X]
		bmi Raster65BinNext1
		sec
		sbc [D + BIN_AY]
		sta [D + BIN_CY]
		lda [BIN_X + X]
		sec
		sbc [D + BIN_AX]
		sta [D + BIN_CX]

		; It is drawn if BX * CY < CX * BY.  Where two edges' signs differ their product is negative or 0.
		eor [D + BIN_BY]
		bmi Raster65BinRightNegative
		lda [D + BIN_BX]
		eor [D + BIN_CY]
		bpl Raster65BinBothPositive
		lda [D + BIN_BX]
		beq Raster65BinLeftZero
		lda [D + BIN_CY]
		beq Raster65BinLeftZero
		brl Raster65BinDrawn
Raster65BinLeftZero:
		lda [D + BIN_CX]
		beq Raster65BinNext1
		lda [D + BIN_BY]
		beq Raster65BinNext1
		brl Raster65BinDrawn
Raster65BinNext1:
		brl Raster65BinNext
Raster65BinRightNegative:
		lda [D + BIN_BX]
		eor [D + BIN_CY]
		bpl Raster65BinNext1
		brl Raster65BinBothNegative

		; Neither is negative: drawn if the left is the smaller.
Raster65BinBothPositive:
		lda [D + BIN_BX]
		bpl Raster65BinPositive1
		eor 0xFFFF
		inc A
Raster65BinPositive1:
		cmp 256
		bcs Raster65BinWide1
		xba
		sta [D + BIN_TEMP]
		lda [D + BIN_CY]
		bpl Raster65BinPositive2
		eor 0xFFFF
		inc A
Raster65BinPositive2:
		cmp 256
		bcs Raster65BinWide1
		ora [D + BIN_TEMP]
		asl A
		tax
		bcs Raster65BinHigh1
		lda [MathMult + X]:24
		bra Raster65BinGot1
Raster65BinHigh1:
		lda [MathMult + 0x10000 + X]:24
Raster65BinGot1:
		sta [D + BIN_PRODUCT]
		lda [D + BIN_CX]
		bpl Raster65BinPositive3
		eor 0xFFFF
		inc A
Raster65BinPositive3:
		cmp 256
		bcs Raster65BinWide1
		xba
		sta [D + BIN_TEMP]
		lda [D + BIN_BY]
		bpl Raster65BinPositive4
		eor 0xFFFF
		inc A
Raster65BinPositive4:
		cmp 256
		bcs Raster65BinWide1
		ora [D + BIN_TEMP]
		asl A
		tax
		bcs Raster65BinHigh2
		lda [MathMult + X]:24
		bra Raster65BinGot2
Raster65BinHigh2:
		lda [MathMult + 0x10000 + X]:24
Raster65BinGot2:
		cmp [D + BIN_PRODUCT]
		beq Raster65BinNext1
		bcc Raster65BinNext1
		brl Raster65BinDrawn
Raster65BinWide1:
		brl Raster65BinWide

		; Neither is positive: drawn if the left is the larger without its sign.
Raster65BinBothNegative:
		lda [D + BIN_BX]
		bpl Raster65BinPositive5
		eor 0xFFFF
		inc A
Raster65BinPositive5:
		cmp 256
		bcs Raster65BinWide
		xba
		sta [D + BIN_TEMP]
		lda [D + BIN_CY]
		bpl Raster65BinPositive6
		eor 0xFFFF
		inc A
Raster65BinPositive6:
		cmp 256
		bcs Raster65BinWide
		ora [D + BIN_TEMP]
		asl A
		tax
		bcs Raster65BinHigh3
		lda [MathMult + X]:24
		bra Raster65BinGot3
Raster65BinHigh3:
		lda [MathMult + 0x10000 + X]:24
Raster65BinGot3:
		sta [D + BIN_PRODUCT]
		lda [D + BIN_CX]
		bpl Raster65BinPositive7
		eor 0xFFFF
		inc A
Raster65BinPositive7:
		cmp 256
		bcs Raster65BinWide
		xba
		sta [D + BIN_TEMP]
		lda [D + BIN_BY]
		bpl Raster65BinPositive8
		eor 0xFFFF
		inc A
Raster65BinPositive8:
		cmp 256
		bcs Raster65BinWide
		ora [D + BIN_TEMP]
		asl A
		tax
		bcs Raster65BinHigh4
		lda [MathMult + X]:24
		bra Raster65BinGot4
Raster65BinHigh4:
		lda [MathMult + 0x10000 + X]:24
Raster65BinGot4:
		cmp [D + BIN_PRODUCT]
		bcc Raster65BinDrawn
		brl Raster65BinNext

		; An edge too long for a byte: the two 32 bit products, whose difference fits 32 bits.
Raster65BinWide:
		lda [D + BIN_BX]
		sta [D + 15]
		lda [D + BIN_CY]
		sta [D + 19]
		jsl R816_SMulWide16
		sta [D + BIN_PRODUCT]
		stx [D + BIN_PRODUCT_HIGH]
		lda [D + BIN_CX]
		sta [D + 15]
		lda [D + BIN_BY]
		sta [D + 19]
		jsl R816_SMulWide16
		sta [D + BIN_TEMP]
		stx [D + BIN_TEMP_HIGH]
		lda [D + BIN_PRODUCT]
		cmp [D + BIN_TEMP]
		lda [D + BIN_PRODUCT_HIGH]
		sbc [D + BIN_TEMP_HIGH]
		bmi Raster65BinDrawn
		brl Raster65BinNext

		; It faces the eye.  Its rows: the least and the most of 0, BY and CY, from AY.
Raster65BinDrawn:
		lda [D + BIN_BY]
		bmi Raster65BinYNegative
		lda [D + BIN_CY]
		bmi Raster65BinYLeastC
		stz [D + BIN_LEAST]
		cmp [D + BIN_BY]
		bcs Raster65BinYMost
		lda [D + BIN_BY]
Raster65BinYMost:
		sta [D + BIN_MOST]
		bra Raster65BinRows
Raster65BinYLeastC:
		sta [D + BIN_LEAST]
		lda [D + BIN_BY]
		sta [D + BIN_MOST]
		bra Raster65BinRows
Raster65BinYNegative:
		lda [D + BIN_CY]
		bmi Raster65BinYBothNegative
		sta [D + BIN_MOST]
		lda [D + BIN_BY]
		sta [D + BIN_LEAST]
		bra Raster65BinRows
Raster65BinYBothNegative:
		stz [D + BIN_MOST]
		cmp [D + BIN_BY]
		bcc Raster65BinYLeast
		lda [D + BIN_BY]
Raster65BinYLeast:
		sta [D + BIN_LEAST]
Raster65BinRows:
		lda [D + BIN_AY]
		clc
		adc 7
		sta [D + BIN_AY]
		adc [D + BIN_LEAST]
		lsr A
		lsr A
		lsr A
		and 0xFFFE
		sta [D + BIN_ROW]
		lda [D + BIN_AY]
		clc
		adc [D + BIN_MOST]
		lsr A
		lsr A
		lsr A
		and 0xFFFE
		cmp [D + BIN_ROW]
		bne Raster65BinKeep
		brl Raster65BinNext
Raster65BinKeep:
		sta [D + BIN_ROW_AFTER]
		ldy [D + BIN_KEPT]
		sta [BIN_AFTER + Y]
		cmp [D + BIN_END]
		bcc Raster65BinNotEnd
		sta [D + BIN_END]
Raster65BinNotEnd:
		lda [D + BIN_ROW]
		sta [BIN_FIRST + Y]
		cmp [D + BIN_TOP]
		bcs Raster65BinNotTop
		sta [D + BIN_TOP]
Raster65BinNotTop:
		lda [D + BIN_LEFT_TO_DO]
		clc
		adc [D + BIN_TRIANGLES]
		sta [BIN_NUMBER + Y]
		iny
		iny
		sty [D + BIN_KEPT]

		; Its columns, the same way.
		lda [D + BIN_BX]
		bmi Raster65BinXNegative
		lda [D + BIN_CX]
		bmi Raster65BinXLeastC
		stz [D + BIN_LEAST]
		cmp [D + BIN_BX]
		bcs Raster65BinXMost
		lda [D + BIN_BX]
Raster65BinXMost:
		sta [D + BIN_MOST]
		bra Raster65BinColumns
Raster65BinXLeastC:
		sta [D + BIN_LEAST]
		lda [D + BIN_BX]
		sta [D + BIN_MOST]
		bra Raster65BinColumns
Raster65BinXNegative:
		lda [D + BIN_CX]
		bmi Raster65BinXBothNegative
		sta [D + BIN_MOST]
		lda [D + BIN_BX]
		sta [D + BIN_LEAST]
		bra Raster65BinColumns
Raster65BinXBothNegative:
		stz [D + BIN_MOST]
		cmp [D + BIN_BX]
		bcc Raster65BinXLeast
		lda [D + BIN_BX]
Raster65BinXLeast:
		sta [D + BIN_LEAST]
Raster65BinColumns:
		lda [D + BIN_AX]
		clc
		adc [D + BIN_LEAST]
		cmp [D + BIN_LEFT]
		bcs Raster65BinNotLeft
		sta [D + BIN_LEFT]
Raster65BinNotLeft:
		lda [D + BIN_AX]
		clc
		adc [D + BIN_MOST]
		cmp [D + BIN_RIGHT]
		bcc Raster65BinNotRight
		sta [D + BIN_RIGHT]
Raster65BinNotRight:

		; Its costs: a row and half its width of pixels to each of its rows, its set-up to its middle one.
		lda [D + BIN_MOST]
		sec
		sbc [D + BIN_LEAST]
		sta [D + BIN_TEMP]
		asl A
		adc [D + BIN_TEMP]
		lsr A
		lsr A
		lsr A
		lsr A
		lsr A
		clc
		adc BIN_COST_ROW
		sta [D + BIN_COST]
		lda [D + BIN_ROW]
		clc
		adc [D + BIN_ROW_AFTER]
		lsr A
		dec A
		and 0xFFFE
		tax
		inc [BIN_MIDDLES + X]
		ldx [D + BIN_ROW]
		lda [BIN_STARTS + X]
		clc
		adc [D + BIN_COST]
		sta [BIN_STARTS + X]
		bcc Raster65BinStarted
		inc [BIN_STARTS_HIGH + X]
Raster65BinStarted:
		ldx [D + BIN_ROW_AFTER]
		lda [BIN_ENDS + X]
		clc
		adc [D + BIN_COST]
		sta [BIN_ENDS + X]
		bcc Raster65BinNext
		inc [BIN_ENDS_HIGH + X]
Raster65BinNext:
		lda [D + BIN_TRIANGLE]
		clc
		adc 6
		sta [D + BIN_TRIANGLE]
		inc [D + BIN_LEFT_TO_DO]
		beq Raster65BinCovered
		brl Raster65BinTriangle

		; What is covered, a column more each way; with no triangles kept nothing is.
Raster65BinCovered:
		lda [D + BIN_KEPT]
		bne Raster65BinAny
		stz [D + BIN_TOP]
		sta [_gsRaster65Bands + 14]:24
		sta [_gsRaster65Bands + 16]:24
		bra Raster65BinDivide
Raster65BinAny:
		lda [D + BIN_LEFT]
		clc
		adc 7
		lsr A
		lsr A
		lsr A
		lsr A
		beq Raster65BinAtLeft
		dec A
Raster65BinAtLeft:
		sta [_gsRaster65Bands + 14]:24
		lda [D + BIN_RIGHT]
		clc
		adc 7
		lsr A
		lsr A
		lsr A
		lsr A
		inc A
		cmp BIN_COLUMNS
		bcc Raster65BinInRight
		lda BIN_COLUMNS
Raster65BinInRight:
		sta [_gsRaster65Bands + 16]:24

		; Raster65DivideRows: first each row's cost.
Raster65BinDivide:
		lda BIN_COST_CLEAR
		sta [D + BIN_RUN]
		stz [D + BIN_RUN_HIGH]
		stz [D + BIN_TOTAL]
		stz [D + BIN_TOTAL_HIGH]
		ldx [D + BIN_TOP]
Raster65BinCostRow:
		cpx [D + BIN_END]
		bcs Raster65BinCosted
		lda [D + BIN_RUN]
		clc
		adc [BIN_STARTS + X]
		sta [D + BIN_RUN]
		lda [D + BIN_RUN_HIGH]
		adc [BIN_STARTS_HIGH + X]
		sta [D + BIN_RUN_HIGH]
		lda [D + BIN_RUN]
		sec
		sbc [BIN_ENDS + X]
		sta [D + BIN_RUN]
		lda [D + BIN_RUN_HIGH]
		sbc [BIN_ENDS_HIGH + X]
		sta [D + BIN_RUN_HIGH]

		; 80 for each triangle set up: 5 shifted left 4, 20 bits.
		lda [BIN_MIDDLES + X]
		asl A
		asl A
		adc [BIN_MIDDLES + X]
		sta [D + BIN_TEMP]
		xba
		lsr A
		lsr A
		lsr A
		lsr A
		and 0x000F
		sta [D + BIN_TEMP_HIGH]
		lda [D + BIN_TEMP]
		asl A
		asl A
		asl A
		asl A
		clc
		adc [D + BIN_RUN]
		sta [D + BIN_COST]
		lda [D + BIN_TEMP_HIGH]
		adc [D + BIN_RUN_HIGH]
		sta [D + BIN_COST_HIGH]
		lda [D + BIN_TOTAL]
		clc
		adc [D + BIN_COST]
		sta [D + BIN_TOTAL]
		lda [D + BIN_TOTAL_HIGH]
		adc [D + BIN_COST_HIGH]
		sta [D + BIN_TOTAL_HIGH]

		; Three times it.
		lda [D + BIN_COST]
		asl A
		sta [D + BIN_PRODUCT]
		lda [D + BIN_COST_HIGH]
		rol A
		sta [D + BIN_PRODUCT_HIGH]
		lda [D + BIN_PRODUCT]
		clc
		adc [D + BIN_COST]
		sta [BIN_COSTS + X]
		lda [D + BIN_PRODUCT_HIGH]
		adc [D + BIN_COST_HIGH]
		sta [BIN_COSTS_HIGH + X]
		inx
		inx
		bra Raster65BinCostRow

		; Then the bands' edges, with room left for the bands after each.
Raster65BinCosted:
		stz [D + BIN_SHORT]
		stz [D + BIN_SHORT_HIGH]
		ldx [D + BIN_TOP]
		lda 2 * BIN_BAND_ROWS
		jsr Raster65BinEdge
		stx [D + BIN_EDGE1]
		lda BIN_BAND_ROWS
		jsr Raster65BinEdge
		stx [D + BIN_EDGE2]

		; The lists.
		stz [D + BIN_COUNT0]
		stz [D + BIN_COUNT1]
		stz [D + BIN_COUNT2]
		ldy 0
Raster65BinList:
		cpy [D + BIN_KEPT]
		bcs Raster65BinListed
		lda [BIN_NUMBER + Y]
		sta [D + BIN_THIS]
		lda [BIN_FIRST + Y]
		cmp [D + BIN_EDGE1]
		bcs Raster65BinNotFirst
		ldx [D + BIN_COUNT0]
		lda [D + BIN_THIS]
		sta [_gauiRaster65BandTriangles + X]:24
		inx
		inx
		stx [D + BIN_COUNT0]
		lda [D + BIN_EDGE1]
		cmp [BIN_AFTER + Y]
		bcs Raster65BinListNext
Raster65BinSecond:
		ldx [D + BIN_COUNT1]
		lda [D + BIN_THIS]
		sta [BIN_LIST1 + X]
		inx
		inx
		stx [D + BIN_COUNT1]
		lda [D + BIN_EDGE2]
		cmp [BIN_AFTER + Y]
		bcs Raster65BinListNext
Raster65BinThird:
		ldx [D + BIN_COUNT2]
		lda [D + BIN_THIS]
		sta [BIN_LIST2 + X]
		inx
		inx
		stx [D + BIN_COUNT2]
Raster65BinListNext:
		iny
		iny
		bra Raster65BinList
Raster65BinNotFirst:
		cmp [D + BIN_EDGE2]
		bcc Raster65BinSecond
		bra Raster65BinThird

		; What was made.  A block move leaves the data bank the lists'.
Raster65BinListed:
		lda [D + BIN_TOP]
		lsr A
		sta [_gsRaster65Bands]:24
		lda [D + BIN_EDGE1]
		lsr A
		sta [_gsRaster65Bands + 2]:24
		lda [D + BIN_EDGE2]
		lsr A
		sta [_gsRaster65Bands + 4]:24
		lda [D + BIN_END]
		lsr A
		sta [_gsRaster65Bands + 6]:24
		lda [D + BIN_COUNT0]
		lsr A
		sta [_gsRaster65Bands + 8]:24
		lda [D + BIN_COUNT1]
		lsr A
		sta [_gsRaster65Bands + 10]:24
		lda [D + BIN_COUNT2]
		lsr A
		sta [_gsRaster65Bands + 12]:24

		lda _gauiRaster65BandTriangles & 0xFFFF
		clc
		adc [D + BIN_COUNT0]
		tay
		lda [D + BIN_COUNT1]
		beq Raster65BinCopied1
		dec A
		ldx BIN_LIST1
		mvn Raster65BinTables >> 16, _gauiRaster65BandTriangles >> 16
Raster65BinCopied1:
		lda [D + BIN_COUNT2]
		beq Raster65BinCopied2
		dec A
		ldx BIN_LIST2
		mvn Raster65BinTables >> 16, _gauiRaster65BandTriangles >> 16
Raster65BinCopied2:
		ldx [D + BIN_STACK]
		txs
		plb
		pld
		rtl

		; The row after a band's last, in X, from the band's first there.  A is the rows the bands after it can have at
		; most.  It ends at the first row by which the bands so far have their shares of the whole, if it can.
Raster65BinEdge:
		sta [D + BIN_TEMP]
		lda [D + BIN_SHORT]
		clc
		adc [D + BIN_TOTAL]
		sta [D + BIN_SHORT]
		lda [D + BIN_SHORT_HIGH]
		adc [D + BIN_TOTAL_HIGH]
		sta [D + BIN_SHORT_HIGH]
		lda [D + BIN_END]
		sec
		sbc [D + BIN_TEMP]
		bcs Raster65BinSoonest
		lda 0
Raster65BinSoonest:
		sta [D + BIN_SOONEST]
		txa
		clc
		adc BIN_BAND_ROWS
		cmp [D + BIN_END]
		bcc Raster65BinLimit
		lda [D + BIN_END]
Raster65BinLimit:
		sta [D + BIN_LIMIT]
Raster65BinEdgeRow:
		cpx [D + BIN_LIMIT]
		bcs Raster65BinEdgeFound
		cpx [D + BIN_SOONEST]
		bcc Raster65BinEdgeTake
		lda [D + BIN_SHORT_HIGH]
		bmi Raster65BinEdgeFound
		ora [D + BIN_SHORT]
		beq Raster65BinEdgeFound
Raster65BinEdgeTake:
		lda [D + BIN_SHORT]
		sec
		sbc [BIN_COSTS + X]
		sta [D + BIN_SHORT]
		lda [D + BIN_SHORT_HIGH]
		sbc [BIN_COSTS_HIGH + X]
		sta [D + BIN_SHORT_HIGH]
		inx
		inx
		bra Raster65BinEdgeRow
Raster65BinEdgeFound:
		rts
