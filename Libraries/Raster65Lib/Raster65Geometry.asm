		; Raster65GeometryAssembly: Raster65Geometry (Raster65Geometry.cpp) by hand, giving the same bytes.  First every item,
		; a bone's run together, into gaiRaster65Out: for each row the three products of the bone's matrix bytes and the
		; item's, each one word read from MathMult (the maths tables: a coprocessor program links CoprocMathTables.asm), less
		; the item's and the row's corrections for the bytes being kept unsigned, shifted right 2, plus where the bone's centre
		; is.  Then every vertex: its heaviest bone's item, moved towards each other's by that one's weight, lit by the
		; heaviest bone's light, and projected with a reciprocal from gauiRaster65DepthReciprocals.  There must be a run and a
		; vertex.  D is pointed at a page of the stack, on a page boundary; D + 5 to D + 22 are R816_SUMulWide16's.
		.section text.Raster65GeometryAssembly
		.global _Raster65GeometryAssembly
_Raster65GeometryAssembly:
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
		stx [D + 100]
		stz [D + 90]
		stz [D + 94]
		stz [D + 96]
		lda [_guiRaster65NumRuns]:24
		sta [D + 92]
Raster65GeometryRun:
		ldx [D + 90]
		lda [_gauiRaster65Runs + 2 + X]:24
		sta [D + 98]
		lda [_gauiRaster65Runs + X]:24
		tax
		lda [_gauiRaster65Bones + X]:24
		sta [D + 32]
		lda [_gauiRaster65BoneFlags + X]:24
		sta [D + 50]
		lda [_gauiRaster65Bones + 2 + X]:24
		sta [D + 34]
		lda [_gauiRaster65BoneFlags + 2 + X]:24
		sta [D + 52]
		lda [_gauiRaster65Bones + 4 + X]:24
		sta [D + 36]
		lda [_gauiRaster65BoneFlags + 4 + X]:24
		sta [D + 54]
		lda [_gauiRaster65Bones + 6 + X]:24
		sta [D + 38]
		lda [_gauiRaster65BoneFlags + 6 + X]:24
		sta [D + 56]
		lda [_gauiRaster65Bones + 8 + X]:24
		sta [D + 40]
		lda [_gauiRaster65BoneFlags + 8 + X]:24
		sta [D + 58]
		lda [_gauiRaster65Bones + 10 + X]:24
		sta [D + 42]
		lda [_gauiRaster65BoneFlags + 10 + X]:24
		sta [D + 60]
		lda [_gauiRaster65Bones + 12 + X]:24
		sta [D + 44]
		lda [_gauiRaster65BoneFlags + 12 + X]:24
		sta [D + 62]
		lda [_gauiRaster65Bones + 14 + X]:24
		sta [D + 46]
		lda [_gauiRaster65BoneFlags + 14 + X]:24
		sta [D + 64]
		lda [_gauiRaster65Bones + 16 + X]:24
		sta [D + 48]
		lda [_gauiRaster65BoneFlags + 16 + X]:24
		sta [D + 66]
		lda [_gauiRaster65Bones + 18 + X]:24
		sta [D + 74]
		lda [_gauiRaster65BoneFlags + 18 + X]:24
		sta [D + 68]
		lda [_gauiRaster65Bones + 20 + X]:24
		sta [D + 76]
		lda [_gauiRaster65BoneFlags + 20 + X]:24
		sta [D + 70]
		lda [_gauiRaster65Bones + 22 + X]:24
		sta [D + 78]
		lda [_gauiRaster65BoneFlags + 22 + X]:24
		sta [D + 72]
Raster65GeometryItem:
		ldx [D + 94]
		lda [_gauiRaster65Items + X]:24
		sta [D + 80]
		lda [_gauiRaster65Items + 2 + X]:24
		sta [D + 82]
		lda [_gauiRaster65Items + 4 + X]:24
		sta [D + 84]
		lda [_gauiRaster65Items + 6 + X]:24
		sta [D + 86]
		lda [D + 80]
		ora [D + 32]
		tax
		bit [D + 50]
		bmi Raster65GeometryHigh1
		lda [MathMult + X]:24
		bra Raster65GeometryGot1
Raster65GeometryHigh1:
		lda [MathMult + 0x10000 + X]:24
Raster65GeometryGot1:
		sta [D + 88]
		lda [D + 82]
		ora [D + 34]
		tax
		bit [D + 52]
		bmi Raster65GeometryHigh2
		lda [MathMult + X]:24
		bra Raster65GeometryGot2
Raster65GeometryHigh2:
		lda [MathMult + 0x10000 + X]:24
Raster65GeometryGot2:
		clc
		adc [D + 88]
		sta [D + 88]
		lda [D + 84]
		ora [D + 36]
		tax
		bit [D + 54]
		bmi Raster65GeometryHigh3
		lda [MathMult + X]:24
		bra Raster65GeometryGot3
Raster65GeometryHigh3:
		lda [MathMult + 0x10000 + X]:24
Raster65GeometryGot3:
		clc
		adc [D + 88]
		sec
		sbc [D + 86]
		clc
		adc [D + 68]
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		clc
		adc [D + 74]
		ldx [D + 96]
		sta [_gaiRaster65Out + X]:24
		lda [D + 80]
		ora [D + 38]
		tax
		bit [D + 56]
		bmi Raster65GeometryHigh4
		lda [MathMult + X]:24
		bra Raster65GeometryGot4
Raster65GeometryHigh4:
		lda [MathMult + 0x10000 + X]:24
Raster65GeometryGot4:
		sta [D + 88]
		lda [D + 82]
		ora [D + 40]
		tax
		bit [D + 58]
		bmi Raster65GeometryHigh5
		lda [MathMult + X]:24
		bra Raster65GeometryGot5
Raster65GeometryHigh5:
		lda [MathMult + 0x10000 + X]:24
Raster65GeometryGot5:
		clc
		adc [D + 88]
		sta [D + 88]
		lda [D + 84]
		ora [D + 42]
		tax
		bit [D + 60]
		bmi Raster65GeometryHigh6
		lda [MathMult + X]:24
		bra Raster65GeometryGot6
Raster65GeometryHigh6:
		lda [MathMult + 0x10000 + X]:24
Raster65GeometryGot6:
		clc
		adc [D + 88]
		sec
		sbc [D + 86]
		clc
		adc [D + 70]
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		clc
		adc [D + 76]
		ldx [D + 96]
		sta [_gaiRaster65Out + 2 + X]:24
		lda [D + 80]
		ora [D + 44]
		tax
		bit [D + 62]
		bmi Raster65GeometryHigh7
		lda [MathMult + X]:24
		bra Raster65GeometryGot7
Raster65GeometryHigh7:
		lda [MathMult + 0x10000 + X]:24
Raster65GeometryGot7:
		sta [D + 88]
		lda [D + 82]
		ora [D + 46]
		tax
		bit [D + 64]
		bmi Raster65GeometryHigh8
		lda [MathMult + X]:24
		bra Raster65GeometryGot8
Raster65GeometryHigh8:
		lda [MathMult + 0x10000 + X]:24
Raster65GeometryGot8:
		clc
		adc [D + 88]
		sta [D + 88]
		lda [D + 84]
		ora [D + 48]
		tax
		bit [D + 66]
		bmi Raster65GeometryHigh9
		lda [MathMult + X]:24
		bra Raster65GeometryGot9
Raster65GeometryHigh9:
		lda [MathMult + 0x10000 + X]:24
Raster65GeometryGot9:
		clc
		adc [D + 88]
		sec
		sbc [D + 86]
		clc
		adc [D + 72]
		cmp 0x8000
		ror A
		cmp 0x8000
		ror A
		clc
		adc [D + 78]
		ldx [D + 96]
		sta [_gaiRaster65Out + 4 + X]:24
		lda [D + 94]
		clc
		adc 8
		sta [D + 94]
		lda [D + 96]
		clc
		adc 6
		sta [D + 96]
		dec [D + 98]
		beq Raster65GeometryRunDone
		brl Raster65GeometryItem
Raster65GeometryRunDone:
		lda [D + 90]
		clc
		adc 4
		sta [D + 90]
		dec [D + 92]
		beq Raster65GeometryVertices
		brl Raster65GeometryRun
Raster65GeometryVertices:
		stz [D + 102]
		stz [D + 104]
		stz [D + 106]
		stz [D + 116]
		lda [_guiRaster65NumVertices]:24
		sta [D + 150]
Raster65GeometryVertex:
		ldx [D + 104]
		lda [_gauiRaster65U + X]:24
		sta [D + 164]
		lda [_gauiRaster65V + X]:24
		sta [D + 166]
		ldx [D + 102]
		lda [_gauiRaster65VertexA + X]:24
		sta [D + 162]
		lda [_gauiRaster65VertexA + 2 + X]:24
		sta [D + 114]
		lda [_gauiRaster65VertexA + 4 + X]:24
		sta [D + 152]
		lda [_gauiRaster65VertexA + 6 + X]:24
		sta [D + 146]
		lda [_gauiRaster65VertexB + X]:24
		sta [D + 134]
		lda [_gauiRaster65VertexB + 2 + X]:24
		sta [D + 136]
		lda [_gauiRaster65VertexB + 4 + X]:24
		sta [D + 138]
		ldx [D + 162]
		lda [_gaiRaster65Out + X]:24
		sta [D + 108]
		sta [D + 154]
		lda [_gaiRaster65Out + 2 + X]:24
		sta [D + 110]
		sta [D + 156]
		lda [_gaiRaster65Out + 4 + X]:24
		sta [D + 112]
		sta [D + 158]
		dec [D + 114]
		bne Raster65GeometryExtra
		brl Raster65GeometryLight
Raster65GeometryExtra:
		ldx [D + 116]
		lda [_gauiRaster65Extras + X]:24
		sta [D + 160]
		lda [_gauiRaster65Extras + 2 + X]:24
		sta [D + 118]
		lda [_gauiRaster65Extras + 4 + X]:24
		sta [D + 120]
		ldx [D + 160]
		lda [_gaiRaster65Out + X]:24
		sec
		sbc [D + 154]
		sta [D + 122]
		and 0x00FF
		asl A
		ora [D + 118]
		tax
		lda [MathMult + X]:24
		xba
		and 0x00FF
		sta [D + 124]
		lda [D + 123]
		and 0x00FF
		asl A
		ora [D + 118]
		tax
		lda [MathMult + X]:24
		clc
		adc [D + 124]
		bit [D + 122]
		bpl Raster65GeometryPositive0
		sec
		sbc [D + 120]
Raster65GeometryPositive0:
		clc
		adc [D + 108]
		sta [D + 108]
		ldx [D + 160]
		lda [_gaiRaster65Out + 2 + X]:24
		sec
		sbc [D + 156]
		sta [D + 122]
		and 0x00FF
		asl A
		ora [D + 118]
		tax
		lda [MathMult + X]:24
		xba
		and 0x00FF
		sta [D + 124]
		lda [D + 123]
		and 0x00FF
		asl A
		ora [D + 118]
		tax
		lda [MathMult + X]:24
		clc
		adc [D + 124]
		bit [D + 122]
		bpl Raster65GeometryPositive1
		sec
		sbc [D + 120]
Raster65GeometryPositive1:
		clc
		adc [D + 110]
		sta [D + 110]
		ldx [D + 160]
		lda [_gaiRaster65Out + 4 + X]:24
		sec
		sbc [D + 158]
		sta [D + 122]
		and 0x00FF
		asl A
		ora [D + 118]
		tax
		lda [MathMult + X]:24
		xba
		and 0x00FF
		sta [D + 124]
		lda [D + 123]
		and 0x00FF
		asl A
		ora [D + 118]
		tax
		lda [MathMult + X]:24
		clc
		adc [D + 124]
		bit [D + 122]
		bpl Raster65GeometryPositive2
		sec
		sbc [D + 120]
Raster65GeometryPositive2:
		clc
		adc [D + 112]
		sta [D + 112]
		lda [D + 116]
		clc
		adc 8
		sta [D + 116]
		dec [D + 114]
		beq Raster65GeometryLight
		brl Raster65GeometryExtra
Raster65GeometryLight:
		ldx [D + 152]
		lda [D + 134]
		ora [_gauiRaster65Bones + 24 + X]:24
		tax
		lda [MathMult + X]:24
		sta [D + 124]
		ldx [D + 152]
		lda [D + 136]
		ora [_gauiRaster65Bones + 26 + X]:24
		tax
		lda [MathMult + X]:24
		clc
		adc [D + 124]
		sta [D + 124]
		ldx [D + 152]
		lda [D + 138]
		ora [_gauiRaster65Bones + 28 + X]:24
		tax
		lda [MathMult + X]:24
		clc
		adc [D + 124]
		sec
		sbc [D + 146]
		ldx [D + 152]
		clc
		adc [_gauiRaster65Bones + 30 + X]:24
		bpl Raster65GeometryLit
		lda 0
Raster65GeometryLit:
		asl A
		asl A
		asl A
		xba
		and 0x00FF
		clc
		adc [_guiRaster65Ambient]:24
		cmp 248
		bcc Raster65GeometryDim
		lda 247
Raster65GeometryDim:
		xba
		and 0xFF00
		sta [D + 126]
		lda [D + 112]
		lsr A
		lsr A
		lsr A
		and 0xFFFE
		tax
		lda [_gauiRaster65DepthReciprocals + X]:24
		sta [D + 128]
		sta [D + 19]
		lda [D + 108]
		sta [D + 15]
		jsl R816_SUMulWide16
		txa
		clc
		adc [_giRaster65CentreX]:24
		sta [D + 130]
		lda [D + 128]
		sta [D + 19]
		lda [D + 110]
		sta [D + 15]
		jsl R816_SUMulWide16
		stx [D + 124]
		lda [_giRaster65CentreY]:24
		sec
		sbc [D + 124]
		sta [D + 132]
		ldx [D + 106]
		lda [D + 130]
		sta [_gasRaster65Screen + X]:24
		lda [D + 132]
		sta [_gasRaster65Screen + 2 + X]:24
		lda [D + 112]
		sta [_gasRaster65Screen + 4 + X]:24
		lda [D + 164]
		sta [_gasRaster65Screen + 6 + X]:24
		lda [D + 166]
		sta [_gasRaster65Screen + 8 + X]:24
		lda [D + 126]
		sta [_gasRaster65Screen + 10 + X]:24
		lda [D + 102]
		clc
		adc 8
		sta [D + 102]
		lda [D + 104]
		clc
		adc 2
		sta [D + 104]
		lda [D + 106]
		clc
		adc 12
		sta [D + 106]
		dec [D + 150]
		beq Raster65GeometryDone
		brl Raster65GeometryVertex
Raster65GeometryDone:
		ldx [D + 100]
		txs
		pld
		rtl
