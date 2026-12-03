//print.exe, TestHCP65KernalPrint's program: Libc65's stdout under the kernal (HCP65-IDE's TestBaseLibOnHCP65Plan.txt
//T3), which the test reads back from the UART Board's TTL port.  Lines of printf, puts and putchar; one longer than
//Libc65's line, which goes in two calls; one to stderr; and one with no newline, which goes when the program ends.
//With argument 1 it fails a check instead (T5): a line, one not ended, then BaseLib's BREAK(), Libc65's __Break.
#include <stdio.h>
#include "HCP65User.h"


extern "C" void	__Break(void) noexcept;


int main(void)
{
	int		i;

	if (KernalGetArgument() == 1)
	{
		printf("Failing a check\n");
		fputs("Not flushed yet", stdout);
		__Break();
		return 0;
	}

	printf("Total Failed: %d\n", 0);
	for (i = 1; i <= 3; i++)
	{
		printf("Line %d of %d\n", i, 3);
	}
	puts("puts");
	fputs("stderr\n", stderr);
	for (i = 0; i < 150; i++)
	{
		putchar('a' + (i % 26));
	}
	putchar('\n');
	fputs("No newline at the end", stdout);
	return 0;
}
