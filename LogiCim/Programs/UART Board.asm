; Tests the UART Board's two UARTs' registers, in device socket 4 (Device.inc).


SLOT				= 0x0000
BANK				= 0x12
RESET_REGISTER		= 0x0003
RESET_ENABLE		= 0x10

RS232				= SLOT + 0x400
TTL5V				= SLOT + 0x408


		.include "Registers.inc"
		.include "Device.inc"
		.include "Device ROM.inc"

		.word RS232 + 7, WRITE, 0x5A, 0			; The scratch register.
		.word TTL5V + 7, WRITE, 0xA5, 0
		.word RS232 + 7, READ, 0xFF, 0x5A		; 12
		.word TTL5V + 7, READ, 0xFF, 0xA5		; 13

		.word RS232 + 3, WRITE, 0x83, 0			; The divisor.
		.word RS232 + 0, WRITE, 0x0C, 0
		.word RS232 + 1, WRITE, 0x00, 0
		.word RS232 + 0, READ, 0xFF, 0x0C		; 14
		.word RS232 + 3, WRITE, 0x03, 0
		.word RS232 + 3, READ, 0xFF, 0x03		; 15
		.word RS232 + 4, WRITE, 0x1F, 0			; Looped back: the four lines out are the four in.
		.word RS232 + 6, READ, 0xF0, 0xF0		; 16
		.word RS232 + 4, WRITE, 0x00, 0
		.word RS232 + 5, READ, 0xFF, 0x60		; 17
		.word RS232 + 1, WRITE, 0x02, 0			; Interrupt when it can send.
		.word RS232 + 2, READ, 0xFF, 0x02		; 18
		.word RS232 + 1, WRITE, 0x00, 0
		.word RS232 + 2, READ, 0xFF, 0x01		; 19
		.word TTL5V + 3, WRITE, 0x83, 0			; The divisor.
		.word TTL5V + 0, WRITE, 0x0C, 0
		.word TTL5V + 1, WRITE, 0x00, 0
		.word TTL5V + 0, READ, 0xFF, 0x0C		; 20
		.word TTL5V + 3, WRITE, 0x03, 0
		.word TTL5V + 3, READ, 0xFF, 0x03		; 21
		.word TTL5V + 4, WRITE, 0x1F, 0			; Looped back: the four lines out are the four in.
		.word TTL5V + 6, READ, 0xF0, 0xF0		; 22
		.word TTL5V + 4, WRITE, 0x00, 0
		.word TTL5V + 5, READ, 0xFF, 0x60		; 23
		.word TTL5V + 1, WRITE, 0x02, 0			; Interrupt when it can send.
		.word TTL5V + 2, READ, 0xFF, 0x02		; 24
		.word TTL5V + 1, WRITE, 0x00, 0
		.word TTL5V + 2, READ, 0xFF, 0x01		; 25
		.word 0, LAST, 0, 0
