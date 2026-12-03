; The copier's code (KernalCopier.cpp): copied to its bank at $0400 when the kernal starts, and run there in user mode
; with that bank as its bank 0 and a low bank as its bank 1.  It reads what to move from its bank's $0200 (the count
; less one, the source and destination offsets, and 1 for bank 0 to bank 1), moves it with mvn, and COPs back
; (KERNAL_CALL_COPIED: KernalCopCall knows any COP of the copier's as the end).  Its addresses are long and its branch
; relative, so it runs wherever it is put; the kernal never runs it where it is assembled.

KERNAL_CALL_COPIED = 17

		.section text.KernalCopierCode
		.global _gauiKernalCopierCode
		.global _gauiKernalCopierCodeEnd
_gauiKernalCopierCode:
		.width (A, X), 8
		rep (m, x)
		cli
		lda [0x000202]:24
		tax
		lda [0x000204]:24
		tay
		lda [0x000206]:24
		bne KernalCopierToLow
		lda [0x000200]:24
		mvn 0x01, 0x00
		cop KERNAL_CALL_COPIED
KernalCopierToLow:
		lda [0x000200]:24
		mvn 0x00, 0x01
		cop KERNAL_CALL_COPIED
_gauiKernalCopierCodeEnd:
