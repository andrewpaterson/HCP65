//<cstdlib>: the functions in std, abs and div for each integer type, bsearch, and quick_exit: the at_quick_exit
//functions run, the last registered first, and neither the atexit ones nor a global's destructor do.  The program
//ends in the first registered, with what the others made of it.  [support.start.term] [c.math] [alg.c.library]
#include <cstdlib>
int gi;
int Compare(const void* a, const void* b) { return *(const int*)a - *(const int*)b; }
void First() { std::_Exit(gi); }
void Second() { if (gi & 256) { gi = (gi & ~256) + 128; } }
void Third() { gi |= 256; }
void Filler() {}
void Never() { std::_Exit(98); }
struct SGlobal { ~SGlobal() { std::_Exit(99); } };
SGlobal	gsGlobal;
int main()
{
	int				a[5] = { 3, 1, 5, 4, 2 };
	int				iKey;
	void*			p;
	std::div_t		sDiv;
	std::ldiv_t		sLDiv;
	std::lldiv_t	sLLDiv;
	int				i;
	int				r = 0;

	std::qsort(a, 5, sizeof(int), Compare);
	p = std::malloc(16);
	r += (a[0] == 1 && a[1] == 2 && a[2] == 3 && a[4] == 5);
	r += (p != 0) * 2;
	r += (std::abs(-3) == 3 && std::abs(-70000L) == 70000L && std::abs(-5000000000LL) == 5000000000LL && std::llabs(-7LL) == 7 && std::labs(-8L) == 8) * 4;
	r += (std::atoi("42") == 42 && std::strtol("-7", 0, 10) == -7 && std::atoll("5000000000") == 5000000000LL) * 8;
	sDiv = std::div(-7, 2);
	sLDiv = std::div(100000L, -7L);
	sLLDiv = std::lldiv(-5000000001LL, 1000LL);
	r += (sDiv.quot == -3 && sDiv.rem == -1 && sLDiv.quot == -14285 && sLDiv.rem == 5 && sLLDiv.quot == -5000000 && sLLDiv.rem == -1 && std::ldiv(9L, 4L).rem == 1) * 16;
	iKey = 4;
	i = (std::bsearch(&iKey, a, 5, sizeof(int), Compare) == &a[3]);
	iKey = 6;
	r += (i && std::bsearch(&iKey, a, 5, sizeof(int), Compare) == 0 && std::bsearch(&iKey, a, 0, sizeof(int), Compare) == 0) * 32;
	std::free(p);

	std::atexit(Never);
	std::at_quick_exit(First);
	std::at_quick_exit(Second);
	std::at_quick_exit(Third);
	for (i = 3; i < 32; i++)
	{
		std::at_quick_exit(Filler);
	}
#ifdef __LIBC65__
	//32 is what the standard asks for; Libc65 keeps no more, glibc any number.
	r += (std::at_quick_exit(Filler) != 0) * 64;
#else
	r += 64;
#endif
	gi = r;
	std::quick_exit(1);
	return 2;
}
