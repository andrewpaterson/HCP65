//hello.exe, HCP65's Program template (Templates/README.md): a program the kernal runs, which prints a line to the
//console and ends.  main's return value is its exit code, which the shell, or the program that ran it, is given.
#include <stdio.h>


int main(void)
{
	printf("Hello from hello.exe.\n");
	return 0;
}
