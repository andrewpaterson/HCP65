		; Raster65BandAssembly: Raster65Band (Raster65Band.cpp) by hand, with the spans in it, giving the same bytes.  Written by
		; Raster65Band.py: change that, not this.  The triangles of a band, guiRaster65BandCount of them from
		; guiRaster65BandListOffset in gauiRaster65BandTriangles, whose rows are guiRaster65BandRows from giRaster65BandRowTop, set
		; up and filled into
		; gauiRaster65Depth and the colours' two planes, gauiRaster65BandIndices and gauiRaster65BandPalettes, which are cleared
		; already.  Every corner is on the screen (Raster65Bin).  A multiply is Raster65BandMultiply: a signed 16 bit value by an
		; unsigned one Raster65BandPrepare was given, four words read from MathMult, the product at P.  D is pointed at a page of
		; the stack, on a page boundary.
		.section text.Raster65BandAssembly
		.global _Raster65BandAssembly
_Raster65BandAssembly:
		.width (A, X), 16
		.relax
		phd
		tsc
		tax
		sec
		sbc 256
		and 0xFF00
		tcd
		dec A
		tcs
		stx [D + 32]
		lda [_guiRaster65BandListOffset]:24
		sta [D + 34]
		lda [_guiRaster65BandCount]:24
		sta [D + 36]
		lda [_giRaster65BandRowTop]:24
		sta [D + 38]
		clc
		adc [_guiRaster65BandRows]:24
		dec A
		sta [D + 40]
Raster65BandTriangle:
		ldx [D + 34]
		lda [_gauiRaster65BandTriangles + X]:24
		asl A
		sta [D + 42]
		asl A
		clc
		adc [D + 42]
		tax
		lda [_gauiRaster65Triangles + X]:24
		asl A
		asl A
		sta [D + 42]
		asl A
		clc
		adc [D + 42]
		sta [D + 46]
		lda [_gauiRaster65Triangles + 2 + X]:24
		asl A
		asl A
		sta [D + 42]
		asl A
		clc
		adc [D + 42]
		sta [D + 60]
		lda [_gauiRaster65Triangles + 4 + X]:24
		asl A
		asl A
		sta [D + 42]
		asl A
		clc
		adc [D + 42]
		sta [D + 74]
		ldx [D + 46]
		lda [_gasRaster65Screen + 2 + X]:24
		sta [D + 48]
		ldx [D + 60]
		lda [_gasRaster65Screen + 2 + X]:24
		sta [D + 62]
		ldx [D + 74]
		lda [_gasRaster65Screen + 2 + X]:24
		sta [D + 76]
		lda [D + 62]
		sec
		sbc [D + 48]
		bpl Raster65BandL1
		lda [D + 48]
		ldx [D + 62]
		stx [D + 48]
		sta [D + 62]
		lda [D + 46]
		ldx [D + 60]
		stx [D + 46]
		sta [D + 60]
Raster65BandL1:
		lda [D + 76]
		sec
		sbc [D + 48]
		bpl Raster65BandL2
		lda [D + 48]
		ldx [D + 76]
		stx [D + 48]
		sta [D + 76]
		lda [D + 46]
		ldx [D + 74]
		stx [D + 46]
		sta [D + 74]
Raster65BandL2:
		lda [D + 76]
		sec
		sbc [D + 62]
		bpl Raster65BandL3
		lda [D + 62]
		ldx [D + 76]
		stx [D + 62]
		sta [D + 76]
		lda [D + 60]
		ldx [D + 74]
		stx [D + 60]
		sta [D + 74]
Raster65BandL3:
		lda [D + 48]
		clc
		adc 7
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		sta [D + 88]
		sec
		sbc [D + 38]
		bpl Raster65BandL4
		lda [D + 38]
		sta [D + 88]
Raster65BandL4:
		lda [D + 76]
		clc
		adc 7
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		dec A
		sta [D + 90]
		lda [D + 40]
		sec
		sbc [D + 90]
		bpl Raster65BandL5
		lda [D + 40]
		sta [D + 90]
Raster65BandL5:
		lda [D + 90]
		sec
		sbc [D + 88]
		bpl Raster65BandL6
		brl Raster65BandNext
Raster65BandL6:
		ldx [D + 46]
		lda [_gasRaster65Screen + X]:24
		sta [D + 50]
		lda [_gasRaster65Screen + 4 + X]:24
		sta [D + 52]
		lda [_gasRaster65Screen + 6 + X]:24
		sta [D + 54]
		lda [_gasRaster65Screen + 8 + X]:24
		sta [D + 56]
		lda [_gasRaster65Screen + 10 + X]:24
		sta [D + 58]
		ldx [D + 60]
		lda [_gasRaster65Screen + X]:24
		sta [D + 64]
		lda [_gasRaster65Screen + 4 + X]:24
		sta [D + 66]
		lda [_gasRaster65Screen + 6 + X]:24
		sta [D + 68]
		lda [_gasRaster65Screen + 8 + X]:24
		sta [D + 70]
		lda [_gasRaster65Screen + 10 + X]:24
		sta [D + 72]
		ldx [D + 74]
		lda [_gasRaster65Screen + X]:24
		sta [D + 78]
		lda [_gasRaster65Screen + 4 + X]:24
		sta [D + 80]
		lda [_gasRaster65Screen + 6 + X]:24
		sta [D + 82]
		lda [_gasRaster65Screen + 8 + X]:24
		sta [D + 84]
		lda [_gasRaster65Screen + 10 + X]:24
		sta [D + 86]
		lda [D + 76]
		sec
		sbc [D + 48]
		sta [D + 92]
		asl A
		tax
		lda [_gauiRaster65Reciprocals + X]:24
		jsr Raster65BandPrepare
		lda [D + 62]
		sec
		sbc [D + 48]
		jsr Raster65BandMultiply
		lda [D + 212]
		beq Raster65BandL7
		lda 0xFFFF
		bra Raster65BandL8
Raster65BandL7:
		lda [D + 210]
Raster65BandL8:
		sta [D + 96]
		lda [D + 88]
		asl A
		asl A
		asl A
		asl A
		clc
		adc 8
		sec
		sbc [D + 48]
		sta [D + 100]
		jsr Raster65BandMultiply
		lda [D + 212]
		beq Raster65BandL9
		lda 0xFFFF
		bra Raster65BandL10
Raster65BandL9:
		lda [D + 210]
Raster65BandL10:
		sta [D + 98]
		lda [D + 96]
		jsr Raster65BandPrepare
		lda [D + 78]
		sec
		sbc [D + 50]
		jsr Raster65BandMultiply
		lda [D + 50]
		clc
		adc [D + 212]
		sta [D + 102]
		lda 2
		sta [D + 106]
		lda [D + 64]
		sec
		sbc [D + 102]
		bpl Raster65BandL11
		eor 0xFFFF
		inc A
		ldx 0xFFFE
		stx [D + 106]
Raster65BandL11:
		sta [D + 104]
		cmp 16
		bcs Raster65BandL12
		stz [D + 132]
		stz [D + 134]
		stz [D + 164]
		stz [D + 166]
		stz [D + 168]
		brl Raster65BandLong
Raster65BandL12:
		lda [D + 97]
		and 0x00FF
		jsr Raster65BandPrepare8
		lda [D + 80]
		sec
		sbc [D + 52]
		jsr Raster65BandMultiply8
		lda [D + 52]
		clc
		adc [D + 211]
		sta [D + 42]
		lda [D + 66]
		sec
		sbc [D + 42]
		sta [D + 108]
		lda [D + 82]
		sec
		sbc [D + 54]
		jsr Raster65BandMultiply8
		lda [D + 54]
		clc
		adc [D + 211]
		sta [D + 42]
		lda [D + 68]
		sec
		sbc [D + 42]
		sta [D + 110]
		lda [D + 84]
		sec
		sbc [D + 56]
		jsr Raster65BandMultiply8
		lda [D + 56]
		clc
		adc [D + 211]
		sta [D + 42]
		lda [D + 70]
		sec
		sbc [D + 42]
		sta [D + 112]
		lda [D + 86]
		sec
		sbc [D + 58]
		jsr Raster65BandMultiply8
		lda [D + 58]
		clc
		adc [D + 211]
		sta [D + 42]
		lda [D + 72]
		sec
		sbc [D + 42]
		sta [D + 114]
		lda [D + 104]
		asl A
		tax
		lda [_gauiRaster65StepReciprocals + X]:24
		jsr Raster65BandPrepare
		lda [D + 108]
		jsr Raster65BandMultiply
		lda [D + 210]
		sta [D + 132]
		lda [D + 212]
		sta [D + 134]
		lda [D + 110]
		jsr Raster65BandMultiply
		lda [D + 212]
		sta [D + 164]
		lda [D + 112]
		jsr Raster65BandMultiply
		lda [D + 212]
		sta [D + 166]
		lda [D + 114]
		jsr Raster65BandMultiply
		lda [D + 212]
		sta [D + 168]
Raster65BandLong:
		lda [D + 98]
		jsr Raster65BandPrepare
		lda [D + 78]
		sec
		sbc [D + 50]
		jsr Raster65BandMultiply
		lda [D + 50]
		clc
		adc [D + 212]
		sta [D + 138]
		stz [D + 136]
		lda [D + 100]
		cmp 17
		bcs Raster65BandL13
		lda [D + 52]
		sta [D + 154]
		lda [D + 54]
		sta [D + 170]
		lda [D + 56]
		sta [D + 172]
		lda [D + 58]
		sta [D + 174]
		stz [D + 152]
		bra Raster65BandSteps
Raster65BandL13:
		lda [D + 80]
		sec
		sbc [D + 52]
		jsr Raster65BandMultiply
		lda [D + 52]
		clc
		adc [D + 212]
		sta [D + 154]
		lda [D + 82]
		sec
		sbc [D + 54]
		jsr Raster65BandMultiply
		lda [D + 54]
		clc
		adc [D + 212]
		sta [D + 170]
		lda [D + 84]
		sec
		sbc [D + 56]
		jsr Raster65BandMultiply
		lda [D + 56]
		clc
		adc [D + 212]
		sta [D + 172]
		lda [D + 86]
		sec
		sbc [D + 58]
		jsr Raster65BandMultiply
		lda [D + 58]
		clc
		adc [D + 212]
		sta [D + 174]
		stz [D + 152]
Raster65BandSteps:
		lda [D + 92]
		cmp 16
		bcs Raster65BandL14
		stz [D + 140]
		stz [D + 142]
		stz [D + 156]
		stz [D + 158]
		stz [D + 176]
		stz [D + 178]
		stz [D + 180]
		bra Raster65BandRowsStart
Raster65BandL14:
		asl A
		tax
		lda [_gauiRaster65StepReciprocals + X]:24
		jsr Raster65BandPrepare
		lda [D + 78]
		sec
		sbc [D + 50]
		jsr Raster65BandMultiply
		lda [D + 210]
		sta [D + 140]
		lda [D + 212]
		sta [D + 142]
		lda [D + 80]
		sec
		sbc [D + 52]
		jsr Raster65BandMultiply
		lda [D + 210]
		sta [D + 156]
		lda [D + 212]
		sta [D + 158]
		lda [D + 82]
		sec
		sbc [D + 54]
		jsr Raster65BandMultiply
		lda [D + 212]
		sta [D + 176]
		lda [D + 84]
		sec
		sbc [D + 56]
		jsr Raster65BandMultiply
		lda [D + 212]
		sta [D + 178]
		lda [D + 86]
		sec
		sbc [D + 58]
		jsr Raster65BandMultiply
		lda [D + 212]
		sta [D + 180]
Raster65BandRowsStart:
		lda [D + 88]
		sta [D + 118]
		sec
		sbc [D + 38]
		asl A
		asl A
		asl A
		asl A
		asl A
		asl A
		sta [D + 42]
		asl A
		asl A
		clc
		adc [D + 42]
		sta [D + 120]
		lda [D + 62]
		clc
		adc 7
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		dec A
		sta [D + 116]
		lda [D + 90]
		sec
		sbc [D + 116]
		bpl Raster65BandL16
		lda [D + 90]
		sta [D + 116]
Raster65BandL16:
		lda [D + 116]
		sec
		sbc [D + 118]
		bpl Raster65BandL17
		brl Raster65BandL15
Raster65BandL17:
		lda [D + 62]
		sec
		sbc [D + 48]
		sta [D + 94]
		asl A
		tax
		lda [_gauiRaster65Reciprocals + X]:24
		jsr Raster65BandPrepare
		lda [D + 118]
		asl A
		asl A
		asl A
		asl A
		clc
		adc 8
		sec
		sbc [D + 48]
		jsr Raster65BandMultiply
		lda [D + 212]
		beq Raster65BandL18
		lda 0xFFFF
		bra Raster65BandL19
Raster65BandL18:
		lda [D + 210]
Raster65BandL19:
		jsr Raster65BandPrepare
		lda [D + 64]
		sec
		sbc [D + 50]
		sta [D + 44]
		jsr Raster65BandMultiply
		lda [D + 50]
		clc
		adc [D + 212]
		sta [D + 146]
		stz [D + 144]
		lda [D + 94]
		cmp 16
		bcs Raster65BandL20
		stz [D + 148]
		stz [D + 150]
		bra Raster65BandL21
Raster65BandL20:
		asl A
		tax
		lda [_gauiRaster65StepReciprocals + X]:24
		jsr Raster65BandPrepare
		lda [D + 44]
		jsr Raster65BandMultiply
		lda [D + 210]
		sta [D + 148]
		lda [D + 212]
		sta [D + 150]
Raster65BandL21:
		jsr Raster65BandRows
Raster65BandL15:
		lda [D + 76]
		clc
		adc 7
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		dec A
		sta [D + 116]
		lda [D + 90]
		sec
		sbc [D + 116]
		bpl Raster65BandL23
		lda [D + 90]
		sta [D + 116]
Raster65BandL23:
		lda [D + 116]
		sec
		sbc [D + 118]
		bpl Raster65BandL24
		brl Raster65BandL22
Raster65BandL24:
		lda [D + 76]
		sec
		sbc [D + 62]
		sta [D + 94]
		asl A
		tax
		lda [_gauiRaster65Reciprocals + X]:24
		jsr Raster65BandPrepare
		lda [D + 118]
		asl A
		asl A
		asl A
		asl A
		clc
		adc 8
		sec
		sbc [D + 62]
		jsr Raster65BandMultiply
		lda [D + 212]
		beq Raster65BandL25
		lda 0xFFFF
		bra Raster65BandL26
Raster65BandL25:
		lda [D + 210]
Raster65BandL26:
		jsr Raster65BandPrepare
		lda [D + 78]
		sec
		sbc [D + 64]
		sta [D + 44]
		jsr Raster65BandMultiply
		lda [D + 64]
		clc
		adc [D + 212]
		sta [D + 146]
		stz [D + 144]
		lda [D + 94]
		cmp 16
		bcs Raster65BandL27
		stz [D + 148]
		stz [D + 150]
		bra Raster65BandL28
Raster65BandL27:
		asl A
		tax
		lda [_gauiRaster65StepReciprocals + X]:24
		jsr Raster65BandPrepare
		lda [D + 44]
		jsr Raster65BandMultiply
		lda [D + 210]
		sta [D + 148]
		lda [D + 212]
		sta [D + 150]
Raster65BandL28:
		jsr Raster65BandRows
Raster65BandL22:
Raster65BandNext:
		lda [D + 34]
		clc
		adc 2
		sta [D + 34]
		dec [D + 36]
		beq Raster65BandL29
		brl Raster65BandTriangle
Raster65BandL29:
		ldx [D + 32]
		txs
		pld
		rtl

		; The rows from ROW to HL: a span from the long edge (LX) towards the other (SX), then both and the long edge's depth,
		; UV and light a row on.
Raster65BandRows:
		lda [D + 116]
		sec
		sbc [D + 118]
		bpl Raster65BandL30
		rts
Raster65BandL30:
		lda [D + 106]
		bmi Raster65BandL31
		lda [D + 138]
		clc
		adc 7
		lsr A
		lsr A
		lsr A
		lsr A
		sta [D + 122]
		lda [D + 146]
		clc
		adc 7
		lsr A
		lsr A
		lsr A
		lsr A
		sec
		sbc [D + 122]
		sta [D + 124]
		bra Raster65BandL32
Raster65BandL31:
		lda [D + 146]
		clc
		adc 7
		lsr A
		lsr A
		lsr A
		lsr A
		sta [D + 42]
		lda [D + 138]
		clc
		adc 7
		lsr A
		lsr A
		lsr A
		lsr A
		dec A
		sta [D + 122]
		sec
		sbc [D + 42]
		inc A
		sta [D + 124]
Raster65BandL32:
		lda [D + 124]
		beq Raster65BandL33
		bpl Raster65BandL34
		brl Raster65BandL33
Raster65BandL34:
		lda [D + 120]
		clc
		adc [D + 122]
		asl A
		sta [D + 126]
		lda [D + 152]
		sta [D + 160]
		lda [D + 154]
		sta [D + 162]
		lda [D + 170]
		sta [D + 182]
		lda [D + 172]
		sta [D + 184]
		lda [D + 174]
		sta [D + 186]
Raster65BandL35:
		ldx [D + 126]
		lda [D + 162]
		cmp [_gauiRaster65Depth + X]:24
		bcs Raster65BandL36
		sta [_gauiRaster65Depth + X]:24
		lda [D + 186]
		and 0xF800
		xba
		asl A
		asl A
		asl A
		sta [D + 128]
		sep m
		lda [D + 185]
		xba
		lda [D + 183]
		rep m
		tax
		tay
		lda [_gauiRaster65TextureRed + X]:24
		and 0x1F
		asl A
		ora [D + 128]
		tax
		lda [_gauiRaster65LightRed + X]:24
		sta [D + 130]
		tyx
		lda [_gauiRaster65TextureGreen + X]:24
		and 0x1F
		asl A
		ora [D + 128]
		tax
		lda [_gauiRaster65LightGreen + X]:24
		ora [D + 130]
		sta [D + 130]
		tyx
		lda [_gauiRaster65TextureBlue + X]:24
		and 0x1F
		asl A
		ora [D + 128]
		tax
		lda [_gauiRaster65LightBlue + X]:24
		ora [D + 130]
		tay
		lda [D + 126]
		lsr A
		tax
		tya
		sep m
		sta [_gauiRaster65BandIndices + X]:24
		xba
		sta [_gauiRaster65BandPalettes + X]:24
		rep m
Raster65BandL36:
		lda [D + 126]
		clc
		adc [D + 106]
		sta [D + 126]
		lda [D + 160]
		clc
		adc [D + 132]
		sta [D + 160]
		lda [D + 162]
		adc [D + 134]
		sta [D + 162]
		lda [D + 182]
		clc
		adc [D + 164]
		sta [D + 182]
		lda [D + 184]
		clc
		adc [D + 166]
		sta [D + 184]
		lda [D + 186]
		clc
		adc [D + 168]
		sta [D + 186]
		dec [D + 124]
		bne Raster65BandL35
Raster65BandL33:
		lda [D + 120]
		clc
		adc 320
		sta [D + 120]
		lda [D + 136]
		clc
		adc [D + 140]
		sta [D + 136]
		lda [D + 138]
		adc [D + 142]
		sta [D + 138]
		lda [D + 144]
		clc
		adc [D + 148]
		sta [D + 144]
		lda [D + 146]
		adc [D + 150]
		sta [D + 146]
		lda [D + 152]
		clc
		adc [D + 156]
		sta [D + 152]
		lda [D + 154]
		adc [D + 158]
		sta [D + 154]
		lda [D + 170]
		clc
		adc [D + 176]
		sta [D + 170]
		lda [D + 172]
		clc
		adc [D + 178]
		sta [D + 172]
		lda [D + 174]
		clc
		adc [D + 180]
		sta [D + 174]
		inc [D + 118]
		brl Raster65BandRows

		; What Raster65BandMultiply multiplies by, from A: its bytes as MathMult's index's high byte doubled, and which half of
		; the table each is in.
Raster65BandPrepare:
		sta [D + 194]
		and 0x8000
		sta [D + 202]
		lda [D + 194]
		and 0xFF00
		asl A
		sta [D + 198]
		lda [D + 194]
		and 0x0080
		xba
		sta [D + 200]
		lda [D + 194]
		and 0x00FF
		xba
		asl A
		sta [D + 196]
		rts

		; P (32 bits) = A, signed, by what Raster65BandPrepare was given, unsigned.
Raster65BandMultiply:
		sta [D + 188]
		and 0x00FF
		asl A
		sta [D + 190]
		lda [D + 189]
		and 0x00FF
		asl A
		sta [D + 192]
		lda [D + 190]
		ora [D + 196]
		tax
		bit [D + 200]
		bmi Raster65BandL37
		lda [MathMult + X]:24
		bra Raster65BandL38
Raster65BandL37:
		lda [MathMult + 0x10000 + X]:24
Raster65BandL38:
		sta [D + 210]
		lda [D + 192]
		ora [D + 198]
		tax
		bit [D + 202]
		bmi Raster65BandL39
		lda [MathMult + X]:24
		bra Raster65BandL40
Raster65BandL39:
		lda [MathMult + 0x10000 + X]:24
Raster65BandL40:
		sta [D + 212]
		lda [D + 190]
		ora [D + 198]
		tax
		bit [D + 202]
		bmi Raster65BandL42
		lda [MathMult + X]:24
		bra Raster65BandL43
Raster65BandL42:
		lda [MathMult + 0x10000 + X]:24
Raster65BandL43:
		clc
		adc [D + 211]
		sta [D + 211]
		bcc Raster65BandL41
		inc [D + 213]
Raster65BandL41:
		lda [D + 192]
		ora [D + 196]
		tax
		bit [D + 200]
		bmi Raster65BandL45
		lda [MathMult + X]:24
		bra Raster65BandL46
Raster65BandL45:
		lda [MathMult + 0x10000 + X]:24
Raster65BandL46:
		clc
		adc [D + 211]
		sta [D + 211]
		bcc Raster65BandL44
		inc [D + 213]
Raster65BandL44:
		bit [D + 188]
		bpl Raster65BandL47
		lda [D + 212]
		sec
		sbc [D + 194]
		sta [D + 212]
Raster65BandL47:
		rts

		; What Raster65BandMultiply8 multiplies by, from A: a byte.
Raster65BandPrepare8:
		sta [D + 42]
		xba
		sta [D + 208]
		asl A
		sta [D + 204]
		lda [D + 42]
		and 0x0080
		xba
		sta [D + 206]
		rts

		; P + 1 (16 bits) = A, signed, by Raster65BandPrepare8's byte, the product's bottom byte dropped.
Raster65BandMultiply8:
		sta [D + 188]
		and 0x00FF
		asl A
		ora [D + 204]
		tax
		bit [D + 206]
		bmi Raster65BandL48
		lda [MathMult + X]:24
		bra Raster65BandL49
Raster65BandL48:
		lda [MathMult + 0x10000 + X]:24
Raster65BandL49:
		sta [D + 210]
		stz [D + 212]
		lda [D + 189]
		and 0x00FF
		asl A
		ora [D + 204]
		tax
		bit [D + 206]
		bmi Raster65BandL50
		lda [MathMult + X]:24
		bra Raster65BandL51
Raster65BandL50:
		lda [MathMult + 0x10000 + X]:24
Raster65BandL51:
		clc
		adc [D + 211]
		sta [D + 211]
		bit [D + 188]
		bpl Raster65BandL52
		sec
		sbc [D + 208]
		sta [D + 211]
Raster65BandL52:
		rts
