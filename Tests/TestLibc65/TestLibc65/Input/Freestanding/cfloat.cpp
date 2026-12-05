//<cfloat>: float.h's limits are the IEEE formats' own, bit for bit, and the soft float's epsilon is the gap above 1.  [c.limits]
#include <cfloat>
#include <string.h>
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
unsigned long long LongDoubleBits(long double d)
{
	unsigned long long	ull = 0;

	memcpy(&ull, &d, 8);
	return ull;
}
int main()
{
	volatile float	f = 1.0f;
	volatile double	d = 1.0;
	volatile float	fe = FLT_EPSILON;
	volatile double	de = DBL_EPSILON;
	float			f1 = f + fe;
	float			f2 = f + fe / 2;
	double			d1 = d + de;
	double			d2 = d + de / 2;
	int				r = 0;

	r += (FloatBits(FLT_MAX) == 0x7F7FFFFFUL && FloatBits(FLT_MIN) == 0x00800000UL && FloatBits(FLT_EPSILON) == 0x34000000UL);
	r += (DoubleBits(DBL_MAX) == 0x7FEFFFFFFFFFFFFFULL && DoubleBits(DBL_MIN) == 0x0010000000000000ULL && DoubleBits(DBL_EPSILON) == 0x3CB0000000000000ULL) * 2;
	r += (sizeof(long double) == 8 ? (LongDoubleBits(LDBL_MAX) == 0x7FEFFFFFFFFFFFFFULL && LongDoubleBits(LDBL_MIN) == 0x0010000000000000ULL && LongDoubleBits(LDBL_EPSILON) == 0x3CB0000000000000ULL) : (LDBL_MAX >= DBL_MAX && LDBL_MIN <= DBL_MIN && LDBL_EPSILON <= DBL_EPSILON)) * 4;
	r += (f1 != f && f2 == f) * 8;
	r += (d1 != d && d2 == d) * 16;
	r += (FLT_RADIX == 2 && FLT_MANT_DIG == 24 && DBL_MANT_DIG == 53 && FLT_DIG == 6 && DBL_DIG == 15 && LDBL_MANT_DIG >= DBL_MANT_DIG && LDBL_DIG >= DBL_DIG && DECIMAL_DIG >= 17) * 32;
	r += (FLT_MAX_EXP == 128 && FLT_MIN_EXP == -125 && DBL_MAX_EXP == 1024 && DBL_MIN_EXP == -1021 && FLT_MAX_10_EXP == 38 && DBL_MAX_10_EXP == 308 && FLT_MIN_10_EXP == -37 && DBL_MIN_10_EXP == -307) * 64;
	r += (LDBL_MAX_EXP >= DBL_MAX_EXP && LDBL_MIN_EXP <= DBL_MIN_EXP && LDBL_MAX_10_EXP >= DBL_MAX_10_EXP && LDBL_MIN_10_EXP <= DBL_MIN_10_EXP) * 128;
	r += (FLT_ROUNDS == 1 && FLT_EVAL_METHOD == 0) * 256;
	return r;
}
