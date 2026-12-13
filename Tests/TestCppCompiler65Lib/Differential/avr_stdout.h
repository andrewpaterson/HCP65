/* avr_stdout.h: the AVR's output, given to avr-gcc by -include (reduce.py's test, and triage.py), so a program whose
   own AVR branches cvise has stripped (platform_generic.h's) still prints its checksum on simavr: stdout is UART0,
   set up before main by a constructor, and once main has returned a destructor sleeps with interrupts off, which ends
   simavr's run.  The names are its own, so a program that kept platform_generic.h's builds with it too
   (DifferentialTestingPlan.txt question 19). */
#ifndef AVR_STDOUT_H
#define AVR_STDOUT_H

#include <stdio.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/sleep.h>
static int reduce_avr_putchar(char c, FILE* stream)
{
	(void)stream;
	while (!(UCSR0A & (1 << UDRE0)))
	{
	}
	UDR0 = c;
	return 0;
}
static FILE reduce_avr_stdout;
__attribute__((constructor)) static void reduce_avr_begin(void)
{
	UCSR0B = (1 << TXEN0);
	fdev_setup_stream(&reduce_avr_stdout, reduce_avr_putchar, NULL, _FDEV_SETUP_WRITE);
	stdout = &reduce_avr_stdout;
}
__attribute__((destructor)) static void reduce_avr_end(void)
{
	while (!(UCSR0A & (1 << TXC0)) && !(UCSR0A & (1 << UDRE0)))
	{
	}
	cli();
	sleep_mode();
}

#ifdef __cplusplus
/* avr-g++ has no C++ library: new and delete, which cppgen.py's programs use, from malloc and free (avr_std holds the
   headers they include). */
#include <stdlib.h>
void* operator new(size_t iSize) { return malloc(iSize); }
void* operator new[](size_t iSize) { return malloc(iSize); }
void operator delete(void* pv) noexcept { free(pv); }
void operator delete[](void* pv) noexcept { free(pv); }
void operator delete(void* pv, size_t) noexcept { free(pv); }
void operator delete[](void* pv, size_t) noexcept { free(pv); }
#endif

#endif /* AVR_STDOUT_H */
