//<cstdint>: the integer types in std, their limits and the constant macros.  [cstdint]
#include <cstdint>
template<class T, class U> struct Same { enum { V = 0 }; };
template<class T> struct Same<T, T> { enum { V = 1 }; };
int main()
{
	std::int8_t			a = INT8_MIN;
	std::uint16_t		b = UINT16_MAX;
	std::int32_t		c = INT32_MAX;
	std::uint64_t		d = UINT64_MAX;
	std::intptr_t		ip = (std::intptr_t)&a;
	std::uintmax_t		m = UINTMAX_MAX;
	std::int_least16_t	l = 5;
	std::uint_fast32_t	fa = 7;
	int					r = 0;

	r += (sizeof(std::int8_t) == 1 && sizeof(std::int16_t) == 2 && sizeof(std::int32_t) == 4 && sizeof(std::int64_t) == 8);
	r += (sizeof(std::uint8_t) == 1 && sizeof(std::uint16_t) == 2 && sizeof(std::uint32_t) == 4 && sizeof(std::uint64_t) == 8) * 2;
	r += (a == -128 && b == 65535 && c == 2147483647 && d + 1 == 0) * 4;
	r += (sizeof(std::intptr_t) >= sizeof(void*) && (void*)ip == (void*)&a && sizeof(std::uintptr_t) == sizeof(std::intptr_t)) * 8;
	r += (m == d && sizeof(std::intmax_t) >= 8) * 16;
	r += (sizeof(std::int_least16_t) >= 2 && sizeof(std::uint_fast32_t) >= 4 && l + fa == 12 && sizeof(std::int_fast8_t) >= 1 && sizeof(std::uint_least64_t) >= 8) * 32;
	r += Same<std::int32_t, ::int32_t>::V * 64;
	r += (INT64_C(5) == 5 && sizeof(INT64_C(5)) == 8 && UINT32_C(7) == 7 && INT16_MAX == 32767 && INT64_MIN + INT64_MAX == -1) * 128;
	return r;
}
