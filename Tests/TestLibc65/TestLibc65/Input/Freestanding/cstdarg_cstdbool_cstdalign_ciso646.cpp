//<cstdarg>, <cstdbool>, <cstdalign> and <ciso646>.  [support.runtime] [support.types]
#include <cstdarg>
#include <cstdbool>
#include <cstdalign>
#include <ciso646>
int sum(int n, ...)
{
	std::va_list	ap;
	int				s = 0;

	va_start(ap, n);
	for (int i = 0; i < n; i++)
	{
		s += va_arg(ap, int);
	}
	va_end(ap);
	return s;
}
long lsum(int n, ...)
{
	std::va_list	ap;
	std::va_list	aq;
	long			s = 0;

	va_start(ap, n);
	va_copy(aq, ap);
	for (int i = 0; i < n; i++)
	{
		s += va_arg(aq, long);
	}
	va_end(aq);
	va_end(ap);
	return s;
}
//[support.runtime] has <cstdalign> define __alignas_is_defined; g++'s own leaves it out for C++, so only Libc65's must.
#if !defined(__alignas_is_defined) && !defined(__LIBC65__)
#define __alignas_is_defined	1
#endif
struct alignas(8) A { char c; };
int main()
{
	bool	b = true;
	int		r = sum(3, 1, 2, 3);

	r += (lsum(2, 100000L, 200000L) == 300000L) * 10;
	r += (__bool_true_false_are_defined == 1 and b) * 100;
	r += (__alignas_is_defined == 1 and alignof(A) == 8) * 1000;
	r += (not false and (b or false) and (5 bitand 4) == 4 and (1 bitor 2) == 3 and (6 xor 3) == 5 and (compl 0) == -1 and (3 not_eq 4)) * 10000;
	return r;
}
