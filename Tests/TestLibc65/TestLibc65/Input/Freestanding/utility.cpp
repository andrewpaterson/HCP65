//<utility>: move, forward, move_if_noexcept, declval and swap, a bit each that is right.  [utility]
#include <utility>

struct SMoved
{
	int	iFrom;
	int	iValue;
	SMoved(int i) : iFrom(0), iValue(i) {}
	SMoved(const SMoved& c) : iFrom(1), iValue(c.iValue) {}
	SMoved(SMoved&& c) noexcept : iFrom(2), iValue(c.iValue) { c.iValue = 0; }
	SMoved& operator=(const SMoved& c) { iFrom = 3; iValue = c.iValue; return *this; }
	SMoved& operator=(SMoved&& c) noexcept { iFrom = 4; iValue = c.iValue; c.iValue = 0; return *this; }
};

struct SThrowingMove
{
	int	iFrom;
	SThrowingMove() : iFrom(0) {}
	SThrowingMove(const SThrowingMove&) : iFrom(1) {}
	SThrowingMove(SThrowingMove&&) : iFrom(2) {}
	SThrowingMove& operator=(const SThrowingMove&) { iFrom = 3; return *this; }
};

static int Kind(int&) { return 1; }
static int Kind(int&&) { return 2; }
template<class T> int Forwarded(T&& t) { return Kind(std::forward<T>(t)); }

static_assert(std::is_same<decltype(std::declval<int>()), int&&>::value, "declval<int>() is an int&&");
static_assert(std::is_same<decltype(std::declval<int&>()), int&>::value, "declval<int&>() is an int&");
static_assert(noexcept(std::move(std::declval<int&>())), "move doesn't throw");
static_assert(std::move(5) == 5, "move is constexpr");

int main()
{
	SMoved			a(7);
	SMoved			b(std::move(a));
	SMoved			c(9);
	SThrowingMove	t;
	SThrowingMove	u(std::move_if_noexcept(t));
	SMoved			d(std::move_if_noexcept(c));
	int				i = 3;
	int				j = 4;
	int				ai[3] = { 1, 2, 3 };
	int				aj[3] = { 4, 5, 6 };
	int				r;

	r = ((b.iFrom == 2) && (b.iValue == 7) && (a.iValue == 0));
	r += ((Forwarded(i) == 1) && (Forwarded(3) == 2)) * 2;
	r += ((u.iFrom == 1) && (d.iFrom == 2)) * 4;
	std::swap(i, j);
	r += ((i == 4) && (j == 3)) * 8;
	std::swap(ai, aj);
	r += ((ai[0] == 4) && (ai[2] == 6) && (aj[1] == 2)) * 16;
	a = SMoved(1);
	b = SMoved(2);
	std::swap(a, b);
	r += ((a.iValue == 2) && (b.iValue == 1) && (a.iFrom == 4)) * 32;
	r += noexcept(std::swap(a, b)) * 64;
	r += !noexcept(std::swap(t, u)) * 128;
	return r;
}
