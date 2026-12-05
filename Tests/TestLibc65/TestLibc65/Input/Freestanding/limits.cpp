//<limits>: numeric_limits for every arithmetic type, its cv forms and a type it isn't specialised for.  [limits]
#include <limits>
#include <climits>
#include <cfloat>
#include <string.h>
//An integer type's limits worked out from its size and whether -1 is below 0, the same on every target.
template<class T>
bool IntegerRight()
{
	typedef std::numeric_limits<T>	L;
	const bool	bSigned = T(-1) < T(0);
	const int	iBits = (int)(sizeof(T) * CHAR_BIT);
	const int	iDigits = bSigned ? iBits - 1 : iBits;
	T			tMax = 0;
	int			i;

	for (i = 0; i < iDigits; i++)
	{
		tMax = (T)(tMax * 2 + 1);
	}
	return L::is_specialized && L::is_integer && L::is_exact && L::is_bounded && !L::is_iec559 && (L::radix == 2) &&
		(L::is_signed == bSigned) && (L::digits == iDigits) && (L::digits10 == (int)(iDigits * 0.30102999566398)) && (L::max_digits10 == 0) &&
		(L::max() == tMax) && (L::min() == (bSigned ? (T)(-tMax - 1) : T(0))) && (L::lowest() == L::min()) &&
		(L::is_modulo == !bSigned) && !L::has_infinity && !L::has_quiet_NaN && !L::has_signaling_NaN &&
		(L::has_denorm == std::denorm_absent) && (L::round_style == std::round_toward_zero) && (L::epsilon() == 0);
}
unsigned long FloatBits(float f)
{
	unsigned long	ul = 0;

	memcpy(&ul, &f, 4);
	return ul;
}
unsigned long long DoubleBits(double d)
{
	unsigned long long	ull = 0;

	memcpy(&ull, &d, 8);
	return ull;
}
//A signalling NaN read where it is kept, not passed or returned: x86's 32 bit calls return a float in the x87, which
//quietens it.
unsigned long FloatBitsAt(const float* pf)
{
	unsigned long	ul = 0;

	memcpy(&ul, pf, 4);
	return ul;
}
unsigned long long DoubleBitsAt(const double* pd)
{
	unsigned long long	ull = 0;

	memcpy(&ull, pd, 8);
	return ull;
}
template<class T>
bool FloatingRight()
{
	typedef std::numeric_limits<T>	L;

	return L::is_specialized && !L::is_integer && !L::is_exact && L::is_signed && L::is_bounded && !L::is_modulo && L::is_iec559 &&
		(L::radix == 2) && L::has_infinity && L::has_quiet_NaN && L::has_signaling_NaN && (L::has_denorm == std::denorm_present) &&
		(L::round_style == std::round_to_nearest) && (L::round_error() == (T)0.5) && (L::lowest() == -L::max()) &&
		(L::infinity() > L::max()) && (L::quiet_NaN() != L::quiet_NaN()) && (L::signaling_NaN() != L::signaling_NaN()) &&
		(L::denorm_min() > 0) && (L::denorm_min() < L::min()) && (L::denorm_min() / 2 == 0);
}
struct S { int i; };
//A member odr-used: its address taken, so it needs its definition.
const int* DigitsAddress() { return &std::numeric_limits<int>::digits; }
static_assert(std::numeric_limits<unsigned char>::max() == 255 && std::numeric_limits<int>::is_signed, "constant");
int main()
{
	typedef std::numeric_limits<float>			F;
	typedef std::numeric_limits<double>			D;
	typedef std::numeric_limits<long double>	LD;
	static constexpr float	fSignalling = F::signaling_NaN();
	static constexpr double	dSignalling = D::signaling_NaN();
	int	r = 0;

	r += (IntegerRight<char>() && IntegerRight<signed char>() && IntegerRight<unsigned char>() && IntegerRight<short>() && IntegerRight<unsigned short>());
	r += (IntegerRight<int>() && IntegerRight<unsigned int>() && IntegerRight<long>() && IntegerRight<unsigned long>() && IntegerRight<long long>() && IntegerRight<unsigned long long>()) * 2;
	r += (IntegerRight<wchar_t>() && IntegerRight<char16_t>() && IntegerRight<char32_t>()) * 4;
	r += (std::numeric_limits<bool>::is_specialized && (std::numeric_limits<bool>::digits == 1) && !std::numeric_limits<bool>::is_modulo && (std::numeric_limits<bool>::max() == true) && (std::numeric_limits<bool>::min() == false)) * 8;
	r += ((std::numeric_limits<int>::max() == INT_MAX) && (std::numeric_limits<long>::min() == LONG_MIN) && (std::numeric_limits<unsigned long long>::max() == ULLONG_MAX) && (std::numeric_limits<char>::min() == CHAR_MIN) && (std::numeric_limits<short>::max() == SHRT_MAX)) * 16;
	r += (FloatingRight<float>() && FloatingRight<double>() && FloatingRight<long double>()) * 32;
	r += ((F::max() == FLT_MAX) && (F::min() == FLT_MIN) && (F::epsilon() == FLT_EPSILON) && (F::digits == FLT_MANT_DIG) && (F::digits10 == FLT_DIG) && (F::max_digits10 == 9) && (F::min_exponent == FLT_MIN_EXP) && (F::max_exponent == FLT_MAX_EXP) && (F::min_exponent10 == FLT_MIN_10_EXP) && (F::max_exponent10 == FLT_MAX_10_EXP)) * 64;
	r += ((D::max() == DBL_MAX) && (D::min() == DBL_MIN) && (D::epsilon() == DBL_EPSILON) && (D::digits == DBL_MANT_DIG) && (D::digits10 == DBL_DIG) && (D::max_digits10 == 17) && (D::min_exponent == DBL_MIN_EXP) && (D::max_exponent == DBL_MAX_EXP) && (D::min_exponent10 == DBL_MIN_10_EXP) && (D::max_exponent10 == DBL_MAX_10_EXP)) * 128;
	r += ((LD::max() == LDBL_MAX) && (LD::min() == LDBL_MIN) && (LD::epsilon() == LDBL_EPSILON) && (LD::digits == LDBL_MANT_DIG) && (LD::digits10 == LDBL_DIG) && (LD::min_exponent == LDBL_MIN_EXP) && (LD::max_exponent == LDBL_MAX_EXP)) * 256;
	r += ((FloatBits(F::infinity()) == 0x7F800000UL) && (FloatBits(F::quiet_NaN()) == 0x7FC00000UL) && (FloatBitsAt(&fSignalling) == 0x7FA00000UL) && (FloatBits(F::denorm_min()) == 1)) * 512;
	r += ((DoubleBits(D::infinity()) == 0x7FF0000000000000ULL) && (DoubleBits(D::quiet_NaN()) == 0x7FF8000000000000ULL) && (DoubleBitsAt(&dSignalling) == 0x7FF4000000000000ULL) && (DoubleBits(D::denorm_min()) == 1)) * 1024;
	r += (!std::numeric_limits<S>::is_specialized && (std::numeric_limits<S*>::digits == 0) && (std::numeric_limits<int*>::max() == 0)) * 2048;
	r += (std::numeric_limits<const int>::is_specialized && (std::numeric_limits<volatile unsigned char>::max() == 255) && (std::numeric_limits<const volatile double>::digits == DBL_MANT_DIG)) * 4096;
	r += ((*DigitsAddress() == (int)(sizeof(int) * CHAR_BIT - 1)) && !F::tinyness_before && !F::has_denorm_loss) * 8192;
#ifdef __LIBC65__
	//Nothing traps here (a divide by zero gives all ones); g++'s x86 says its integers trap.
	r += (!std::numeric_limits<int>::traps && !std::numeric_limits<unsigned>::traps && !F::traps) * 16384;
#else
	r += 16384;
#endif
	return r;
}
