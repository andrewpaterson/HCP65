//<initializer_list>: a braced list as an initializer_list, its size, begin and end, std::begin and std::end, a
//constructor that takes one, and the empty list.  [support.initlist]
#include <initializer_list>
#include <stddef.h>
template<class T, class U> struct Same { enum { V = 0 }; };
template<class T> struct Same<T, T> { enum { V = 1 }; };
int Sum(std::initializer_list<int> cList)
{
	int	iSum = 0;

	for (int i : cList)
	{
		iSum += i;
	}
	return iSum;
}
struct SBag
{
	long	l;
	int		iCount;

	SBag(std::initializer_list<long> cList) : l(0), iCount((int)cList.size())
	{
		for (const long* p = std::begin(cList); p != std::end(cList); p++)
		{
			l = l * 10 + *p;
		}
	}
};
constexpr std::initializer_list<char>	gcEmpty;
static_assert(gcEmpty.size() == 0, "empty");
int main()
{
	std::initializer_list<int>	cList = { 4, 5, 6 };
	SBag						sBag = { 1L, 2L, 3L };
	int							r = 0;

	r += (Sum({ 1, 2, 3 }) == 6);
	r += (cList.size() == 3 && *cList.begin() == 4 && cList.end()[-1] == 6 && cList.end() - cList.begin() == 3) * 2;
	r += (sBag.l == 123 && sBag.iCount == 3) * 4;
	r += (gcEmpty.size() == 0 && gcEmpty.begin() == gcEmpty.end() && Sum({}) == 0) * 8;
	r += (Same<std::initializer_list<int>::value_type, int>::V && Same<std::initializer_list<int>::iterator, const int*>::V && Same<std::initializer_list<int>::size_type, size_t>::V) * 16;
	r += (sizeof(std::initializer_list<int>) == sizeof(const int*) + sizeof(size_t)) * 32;
	return r;
}
