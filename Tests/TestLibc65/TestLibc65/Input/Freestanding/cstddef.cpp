//<cstddef>: size_t, ptrdiff_t, max_align_t and nullptr_t in std, NULL and offsetof.  [support.types]
#include <cstddef>
template<class T, class U> struct Same { enum { V = 0 }; };
template<class T> struct Same<T, T> { enum { V = 1 }; };
struct S { char c; long l; };
int f(std::nullptr_t) { return 1; }
int f(int*) { return 2; }
int main()
{
	std::size_t		n = sizeof(S);
	std::ptrdiff_t	d = (char*)0 - (char*)0;
	void*			p = NULL;
	std::nullptr_t	np = nullptr;
	int				r = 0;

	r += Same<std::size_t, decltype(sizeof(0))>::V;
	r += Same<std::ptrdiff_t, decltype((char*)0 - (char*)0)>::V * 2;
	r += Same<std::nullptr_t, decltype(nullptr)>::V * 4;
	r += (offsetof(S, l) >= 1 && offsetof(S, l) < n) * 8;
	r += (p == 0 && d == 0) * 16;
	r += (alignof(std::max_align_t) >= alignof(long)) * 32;
	r += (f(nullptr) == 1 && f(np) == 1) * 64;
	r += Same<decltype(offsetof(S, l)), std::size_t>::V * 128;
	r += Same<std::size_t, ::size_t>::V * 256;
	return r;
}
