		; Raster65ClearBandAssembly: Raster65ClearBand (Raster65Band.cpp) by hand, giving the same bytes: what
		; gsRaster65Clear says of gauiRaster65Depth set to 0xFFFF, and of gauiRaster65BandIndices and
		; gauiRaster65BandPalettes to 0.  Each is strips of RASTER65_CLEAR_COLUMNS, 16, columns, a strip at a time from its first
		; row to its last, the stores of a row of it written out: 3 cycles a byte, and a fifth more for the rows.

CLEAR_DEPTH_LEFT		= 0			; SRaster65Clear.
CLEAR_DEPTH_STRIPS		= 2
CLEAR_DEPTH_ROWS		= 4
CLEAR_COLOUR_LEFT		= 6
CLEAR_COLOUR_STRIPS		= 8
CLEAR_COLOUR_ROWS		= 10

CLEAR_START				= 1			; On the stack: the strip's first byte,
CLEAR_TO_DO				= 3			; and how many strips are left.


		.section text.Raster65ClearBandAssembly
		.global _Raster65ClearBandAssembly
_Raster65ClearBandAssembly:
		.width (A, X), 16
		.relax
		lda [_gsRaster65Clear + CLEAR_DEPTH_ROWS]:24
		beq Raster65ClearColours
		lda [_gsRaster65Clear + CLEAR_DEPTH_STRIPS]:24
		beq Raster65ClearColours
		pha
		lda [_gsRaster65Clear + CLEAR_DEPTH_LEFT]:24
		asl A
		pha
Raster65ClearDepthStrip:
		tax
		lda [_gsRaster65Clear + CLEAR_DEPTH_ROWS]:24
		tay
Raster65ClearDepthRow:
		lda 0xFFFF
		sta [_gauiRaster65Depth + X]:24
		sta [_gauiRaster65Depth + 2 + X]:24
		sta [_gauiRaster65Depth + 4 + X]:24
		sta [_gauiRaster65Depth + 6 + X]:24
		sta [_gauiRaster65Depth + 8 + X]:24
		sta [_gauiRaster65Depth + 10 + X]:24
		sta [_gauiRaster65Depth + 12 + X]:24
		sta [_gauiRaster65Depth + 14 + X]:24
		sta [_gauiRaster65Depth + 16 + X]:24
		sta [_gauiRaster65Depth + 18 + X]:24
		sta [_gauiRaster65Depth + 20 + X]:24
		sta [_gauiRaster65Depth + 22 + X]:24
		sta [_gauiRaster65Depth + 24 + X]:24
		sta [_gauiRaster65Depth + 26 + X]:24
		sta [_gauiRaster65Depth + 28 + X]:24
		sta [_gauiRaster65Depth + 30 + X]:24
		txa
		clc
		adc 640
		tax
		dey
		bne Raster65ClearDepthRow
		lda [S + CLEAR_TO_DO]
		dec A
		beq Raster65ClearDepthDone
		sta [S + CLEAR_TO_DO]
		lda [S + CLEAR_START]
		clc
		adc 32
		sta [S + CLEAR_START]
		bra Raster65ClearDepthStrip
Raster65ClearDepthDone:
		pla
		pla

Raster65ClearColours:
		lda [_gsRaster65Clear + CLEAR_COLOUR_ROWS]:24
		beq Raster65ClearDone
		lda [_gsRaster65Clear + CLEAR_COLOUR_STRIPS]:24
		beq Raster65ClearDone
		pha
		lda [_gsRaster65Clear + CLEAR_COLOUR_LEFT]:24
		pha
Raster65ClearColourStrip:
		tax
		lda [_gsRaster65Clear + CLEAR_COLOUR_ROWS]:24
		tay
Raster65ClearColourRow:
		lda 0
		sta [_gauiRaster65BandIndices + X]:24
		sta [_gauiRaster65BandIndices + 2 + X]:24
		sta [_gauiRaster65BandIndices + 4 + X]:24
		sta [_gauiRaster65BandIndices + 6 + X]:24
		sta [_gauiRaster65BandIndices + 8 + X]:24
		sta [_gauiRaster65BandIndices + 10 + X]:24
		sta [_gauiRaster65BandIndices + 12 + X]:24
		sta [_gauiRaster65BandIndices + 14 + X]:24
		sta [_gauiRaster65BandPalettes + X]:24
		sta [_gauiRaster65BandPalettes + 2 + X]:24
		sta [_gauiRaster65BandPalettes + 4 + X]:24
		sta [_gauiRaster65BandPalettes + 6 + X]:24
		sta [_gauiRaster65BandPalettes + 8 + X]:24
		sta [_gauiRaster65BandPalettes + 10 + X]:24
		sta [_gauiRaster65BandPalettes + 12 + X]:24
		sta [_gauiRaster65BandPalettes + 14 + X]:24
		txa
		clc
		adc 320
		tax
		dey
		bne Raster65ClearColourRow
		lda [S + CLEAR_TO_DO]
		dec A
		beq Raster65ClearColourDone
		sta [S + CLEAR_TO_DO]
		lda [S + CLEAR_START]
		clc
		adc 16
		sta [S + CLEAR_START]
		bra Raster65ClearColourStrip
Raster65ClearColourDone:
		pla
		pla
Raster65ClearDone:
		rtl
