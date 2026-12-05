//<climits>: the limits are the integer types' own.  [c.limits]
#include <climits>
int main()
{
	int	r = 0;

	r += (CHAR_BIT == 8);
	r += (SCHAR_MIN == -SCHAR_MAX - 1 && UCHAR_MAX == 255 && CHAR_MAX - CHAR_MIN == 255) * 2;
	r += (INT_MAX == (int)(UINT_MAX >> 1) && INT_MIN == -INT_MAX - 1 && (unsigned)(UINT_MAX + 1) == 0) * 4;
	r += (LONG_MAX == (long)(ULONG_MAX >> 1) && LLONG_MAX == (long long)(ULLONG_MAX >> 1) && SHRT_MAX == 32767 && USHRT_MAX == 65535) * 8;
	r += ((sizeof(int) * CHAR_BIT == 16) ? (INT_MAX == 32767) : (INT_MAX == 2147483647)) * 16;
	return r;
}
