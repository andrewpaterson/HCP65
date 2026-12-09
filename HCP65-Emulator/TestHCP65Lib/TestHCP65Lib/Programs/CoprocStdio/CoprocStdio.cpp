#include <stdio.h>


//printf needs the kernal's console, which a coprocessor hasn't: the link fails.
int main(void)
{
	printf("A coprocessor can't print.\n");
	return 0;
}
