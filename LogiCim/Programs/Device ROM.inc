; The reads of a device board's ROM, Device ROM.bin: the program of a board that has one includes this after Device.inc.


		; The device ROM: a byte with none of its address lines high, and one for each of them (Device ROM.bin).
		.word SLOT + 0x000, READ, 0xFF, 0x01	; 1
		.word SLOT + 0x001, READ, 0xFF, 0x02
		.word SLOT + 0x002, READ, 0xFF, 0x04
		.word SLOT + 0x004, READ, 0xFF, 0x08
		.word SLOT + 0x008, READ, 0xFF, 0x10
		.word SLOT + 0x010, READ, 0xFF, 0x20
		.word SLOT + 0x020, READ, 0xFF, 0x40
		.word SLOT + 0x040, READ, 0xFF, 0x80
		.word SLOT + 0x080, READ, 0xFF, 0xFE
		.word SLOT + 0x100, READ, 0xFF, 0xFD
		.word SLOT + 0x200, READ, 0xFF, 0xFB	; 11
