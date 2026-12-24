//Mathematical functions for the 65C64, in C++ for the 65C64 generator (floating point is the soft float
//runtime's, softfloat.cpp).  long double is double.  The float functions work in double and round.  The
//transcendental functions follow fdlibm's methods with Taylor series coefficients (the constants were worked out
//exactly, see CPP65Generator.txt), double-double arithmetic where precision is lost otherwise, and Payne-Hanek
//reduction for large trigonometric arguments.  They are within about an ulp; the code compiles natively too, to
//be checked against a host's C library.
#include <math.h>
#include <stdint.h>


extern "C"
{
uint32_t	SoftFloatSqrt(uint32_t ui) noexcept;
uint64_t	SoftDoubleSqrt(uint64_t ulli) noexcept;
}


static uint64_t DoubleBits(double d)
{
	return *(uint64_t*)&d;
}


static double BitsDouble(uint64_t ulli)
{
	return *(double*)&ulli;
}


static int Exponent(double d)
{
	return (int)((DoubleBits(d) >> 52) & 0x7FF) - 1023;
}


static bool IsNaNOrInfinity(double d)
{
	return ((DoubleBits(d) >> 52) & 0x7FF) == 0x7FF;
}


//On the W65C816 these are Libc65/softfloatW65C816.asm's: fabs, sqrt, trunc, floor, ceil, round (and their float and long
//double forms), ldexp, frexp, modf and fmod, the same bit for bit.  A W65C816 build without its assembly
//(CCPPCompileOptions::SetAssemblyUnits(false), no __W65C816_ASSEMBLY__) compiles these instead.
#if !defined(__W65C816_ASSEMBLY__)
static uint32_t FloatBits(float f)
{
	return *(uint32_t*)&f;
}


static float BitsFloat(uint32_t ui)
{
	return *(float*)&ui;
}


double fabs(double x) noexcept					{ return BitsDouble(DoubleBits(x) & 0x7FFFFFFFFFFFFFFFULL); }
float fabsf(float x) noexcept					{ return BitsFloat(FloatBits(x) & 0x7FFFFFFF); }
long double fabsl(long double x) noexcept		{ return fabs(x); }
double sqrt(double x) noexcept					{ return BitsDouble(SoftDoubleSqrt(DoubleBits(x))); }
float sqrtf(float x) noexcept					{ return BitsFloat(SoftFloatSqrt(FloatBits(x))); }
long double sqrtl(long double x) noexcept		{ return sqrt(x); }


//Towards zero: the fraction bits below the binary point are cleared.
double trunc(double x) noexcept
{
	int			iExponent;
	uint64_t	ulliBits;

	iExponent = Exponent(x);
	ulliBits = DoubleBits(x);
	if (iExponent >= 52)
	{
		return x;
	}
	if (iExponent < 0)
	{
		return BitsDouble(ulliBits & 0x8000000000000000ULL);
	}
	return BitsDouble(ulliBits & ~(0x000FFFFFFFFFFFFFULL >> iExponent));
}


double floor(double x) noexcept
{
	double	fTruncated;

	fTruncated = trunc(x);
	return (fTruncated > x) ? fTruncated - 1.0 : fTruncated;
}


double ceil(double x) noexcept
{
	double	fTruncated;

	fTruncated = trunc(x);
	return (fTruncated < x) ? fTruncated + 1.0 : fTruncated;
}


//Halves away from zero.  x minus its truncation is exact.
double round(double x) noexcept
{
	double	fTruncated;

	fTruncated = trunc(x);
	if (fabs(x - fTruncated) >= 0.5)
	{
		return (x > 0) ? fTruncated + 1.0 : fTruncated - 1.0;
	}
	return fTruncated;
}


float truncf(float x) noexcept					{ return (float)trunc(x); }
float floorf(float x) noexcept					{ return (float)floor(x); }
float ceilf(float x) noexcept					{ return (float)ceil(x); }
float roundf(float x) noexcept					{ return (float)round(x); }
long double truncl(long double x) noexcept		{ return trunc(x); }
long double floorl(long double x) noexcept		{ return floor(x); }
long double ceill(long double x) noexcept		{ return ceil(x); }
long double roundl(long double x) noexcept		{ return round(x); }


//x * 2^n, in steps that stay normal.
double ldexp(double x, int iExponent) noexcept
{
	while (iExponent > 1023)
	{
		x *= BitsDouble(0x7FE0000000000000ULL);
		iExponent -= 1023;
	}
	while (iExponent < -1022)
	{
		x *= BitsDouble(0x0010000000000000ULL);
		iExponent += 1022;
	}
	return x * BitsDouble((uint64_t)(iExponent + 1023) << 52);
}


//The significand from 1/2 to 1 and the power of two.
double frexp(double x, int* piExponent) noexcept
{
	uint64_t	ulliBits;
	int			iAdjust;

	*piExponent = 0;
	if ((x == 0) || IsNaNOrInfinity(x))
	{
		return x;
	}
	iAdjust = 0;
	if (Exponent(x) == -1023)
	{
		//Subnormal: made normal first.
		x *= BitsDouble(0x4350000000000000ULL);
		iAdjust = -54;
	}
	ulliBits = DoubleBits(x);
	*piExponent = Exponent(x) + 1 + iAdjust;
	return BitsDouble((ulliBits & 0x800FFFFFFFFFFFFFULL) | 0x3FE0000000000000ULL);
}


//The fraction has x's sign, even when it is zero.
double modf(double x, double* pfInteger) noexcept
{
	double	fFraction;

	*pfInteger = trunc(x);
	if (IsNaNOrInfinity(x) && (x == x))
	{
		return BitsDouble(DoubleBits(x) & 0x8000000000000000ULL);
	}
	fFraction = x - *pfInteger;
	if (fFraction == 0)
	{
		return BitsDouble(DoubleBits(x) & 0x8000000000000000ULL);
	}
	return fFraction;
}


//The power of two of d's top bit, a subnormal's too.
static int TopExponent(double d)
{
	uint64_t	ulliBits;
	int			iExponent;

	iExponent = Exponent(d);
	if (iExponent == -1023)
	{
		ulliBits = DoubleBits(d) & 0x000FFFFFFFFFFFFFULL;
		iExponent = -1022;
		while (!(ulliBits & 0x0010000000000000ULL))
		{
			ulliBits <<= 1;
			iExponent--;
		}
	}
	return iExponent;
}


//The remainder of x / y with x's sign, exactly: y doubled up to x and taken off, largest first.
//The doubling goes by top bits (TopExponent): a subnormal's field exponent would take a step per
//multiple of y.
double fmod(double x, double y) noexcept
{
	double	fRemainder;
	double	fDivisor;
	double	fPart;

	if ((y == 0) || IsNaNOrInfinity(x) || (y != y))
	{
		return (x - x) / (y - y + 0.0 * x);
	}
	fRemainder = fabs(x);
	fDivisor = fabs(y);
	if (IsNaNOrInfinity(y) || (fRemainder < fDivisor))
	{
		return x;
	}
	while (fRemainder >= fDivisor)
	{
		fPart = ldexp(fDivisor, TopExponent(fRemainder) - TopExponent(fDivisor));
		if (fPart > fRemainder)
		{
			fPart = fPart / 2;
		}
		fRemainder -= fPart;
	}
	return (x < 0) ? -fRemainder : fRemainder;
}


float fmodf(float x, float y) noexcept			{ return (float)fmod(x, y); }
long double fmodl(long double x, long double y) noexcept	{ return fmod(x, y); }
#endif // !__W65C816_ASSEMBLY__


//The float forms of ldexp, frexp and modf, through the double ones (the W65C816's assembly's, where it has them): each
//is exact in double, so the one rounding to float is the float function's own, as the host's ldexpf rounds.
float ldexpf(float x, int iExponent) noexcept				{ return (float)ldexp((double)x, iExponent); }
float frexpf(float x, int* piExponent) noexcept			{ return (float)frexp((double)x, piExponent); }


float modff(float x, float* pfInteger) noexcept
{
	double	fInteger;
	double	fFraction;

	fFraction = modf((double)x, &fInteger);
	*pfInteger = (float)fInteger;
	return (float)fFraction;
}



//////////////////////////////////////////////////////////////////////////
//
// Transcendental functions.
//
//////////////////////////////////////////////////////////////////////////


//Constants from exact arithmetic: hi + lo pairs are the value to about 106 bits.  LN2_HI and the PIO2_n pieces have
//few enough bits that small integers times them are exact.
static const double	LN2_HI = 0.6931471803691238;
static const double	LN2_LO = 1.9082149292705877e-10;
static const double	INV_LN2 = 1.4426950408889634;
static const double	LOG10_2_HI = 0.3010299955494702;
static const double	LOG10_2_LO = 1.1451100898021838e-10;
static const double	INV_LN10 = 0.4342944819032518;
static const double	INV_LN10_LO = 1.098319650216765e-17;
static const double	PI_HI = 3.141592653589793;
static const double	PI_LO = 1.2246467991473532e-16;
static const double	PIO2_HI = 1.5707963267948966;
static const double	PIO2_LO = 6.123233995736766e-17;
static const double	PIO4 = 0.7853981633974483;
static const double	TWO_OVER_PI = 0.6366197723675814;
static const double	PIO2_1 = 1.5707963267341256;
static const double	PIO2_2 = 6.077100506303966e-11;
static const double	PIO2_3 = 2.0222662487111665e-21;
static const double	PIO2_4 = 8.478427660348229e-32;
static const double	PIO2_5 = 2.0670321098263988e-43;
static const double	gafAtanHi[9] = { 0.0, 0.12435499454676144, 0.24497866312686414, 0.35877067027057225, 0.4636476090008061, 0.5585993153435624, 0.6435011087932844, 0.7188299996216245, 0.7853981633974483 };
static const double	gafAtanLo[9] = { 0.0, -3.1253241424539383e-18, 1.0698755618734451e-17, -2.4623815582638635e-17, 2.2698777452961687e-17, -5.4556305485916264e-18, 1.5834785051444286e-17, -2.1478388444456983e-17, 3.061616997868383e-17 };
static const uint32_t	gauiTwoOverPi[38] =
{
	0xA2F9836E, 0x4E441529, 0xFC2757D1, 0xF534DDC0, 0xDB629599, 0x3C439041,
	0xFE5163AB, 0xDEBBC561, 0xB7246E3A, 0x424DD2E0, 0x06492EEA, 0x09D1921C,
	0xFE1DEB1C, 0xB129A73E, 0xE88235F5, 0x2EBB4484, 0xE99C7026, 0xB45F7E41,
	0x3991D639, 0x835339F4, 0x9C845F8B, 0xBDF9283B, 0x1FF897FF, 0xDE05980F,
	0xEF2F118B, 0x5A0A6D1F, 0x6D367ECF, 0x27CB09B7, 0x4F463F66, 0x9E5FEA2D,
	0x7527BAC7, 0xEBE5F17B, 0x3D0739F7, 0x8A5292EA, 0x6BFB5FB1, 0x1F8D5D08,
	0x56033046, 0xFC7B6BAB
};
static const double	gafSin[8] = { -0.16666666666666666, 0.008333333333333333, -0.0001984126984126984, 2.7557319223985893e-06, -2.505210838544172e-08, 1.6059043836821613e-10, -7.647163731819816e-13, 2.8114572543455206e-15 };
static const double	gafCos[8] = { 0.041666666666666664, -0.001388888888888889, 2.48015873015873e-05, -2.755731922398589e-07, 2.08767569878681e-09, -1.1470745597729725e-11, 4.779477332387385e-14, -1.5619206968586225e-16 };
static const double	gafLog[12] = { 0.6666666666666666, 0.4, 0.2857142857142857, 0.2222222222222222, 0.18181818181818182, 0.15384615384615385, 0.13333333333333333, 0.11764705882352941, 0.10526315789473684, 0.09523809523809523, 0.08695652173913043, 0.08 };
static const double	gafAtan[9] = { -0.3333333333333333, 0.2, -0.14285714285714285, 0.1111111111111111, -0.09090909090909091, 0.07692307692307693, -0.06666666666666667, 0.058823529411764705, -0.05263157894736842 };
static const double	gafAsin[29] = { 0.16666666666666666, 0.075, 0.044642857142857144, 0.030381944444444444, 0.022372159090909092, 0.017352764423076924, 0.01396484375, 0.011551800896139705, 0.009761609529194078, 0.008390335809616815, 0.0073125258735988454, 0.006447210311889649, 0.005740037670841924, 0.005153309682319905, 0.004660143486915096, 0.004240907093679363, 0.003880964558837669, 0.0035692053938259347, 0.003297059503473485, 0.0030578216492580306, 0.002846178401108942, 0.00265787063820729, 0.0024894486782468836, 0.002338091892111975, 0.0022014739737101384, 0.0020776610325181676, 0.0019650336162772837, 0.0018622264064031275, 0.0017680811205154183 };
static const double	gafExp[7] = { 0.16666666666666666, -0.002777777777777778, 6.613756613756614e-05, -1.6534391534391535e-06, 4.17535139757362e-08, -1.0568380277374986e-09, 2.6765073061369358e-11 };
static const double	gafLogHi[65] =
{
	0.0, 0.015504186535965254, 0.030771658666753687, 0.0458095360312942,
	0.06062462181643484, 0.07522342123758753, 0.08961215868968714, 0.10379679368164356,
	0.11778303565638346, 0.13157635778871926, 0.1451820098444979, 0.15860503017663857,
	0.17185025692665923, 0.184922338494012, 0.19782574332991987, 0.21056476910734964,
	0.22314355131420976, 0.2355660713127669, 0.24783616390458127, 0.25995752443692605,
	0.27193371548364176, 0.2837681731306446, 0.2954642128938359, 0.3070250352949119,
	0.3184537311185346, 0.329753286372468, 0.3409265869705932, 0.3519764231571782,
	0.3629054936893685, 0.37371640979358406, 0.38441169891033206, 0.394993808240869,
	0.4054651081081644, 0.415827895143711, 0.4260843953109001, 0.43623676677491807,
	0.44628710262841953, 0.4562374334815876, 0.46608972992459924, 0.4758459048699639,
	0.4855078157817008, 0.4950772667978515, 0.5045560107523953, 0.5139457511022343,
	0.5232481437645479, 0.5324647988694718, 0.5415972824327444, 0.5506471179526623,
	0.5596157879354227, 0.5685047353526688, 0.5773153650348236, 0.5860490450035782,
	0.5947071077466928, 0.6032908514380843, 0.6118015411059929, 0.6202404097518576,
	0.6286086594223741, 0.6369074622370692, 0.6451379613735847, 0.6533012720127457,
	0.661398482245365, 0.6694306539426292, 0.6773988235918061, 0.6853040030989194,
	0.6931471805599453
};
static const double	gafLogLo[65] =
{
	0.0, -3.278321022892429e-19, 1.0431732029005968e-18, 1.902959866474257e-18,
	2.6424025938726934e-18, -5.930604196293241e-18, -5.4268129336647135e-18, 5.47772415726659e-18,
	-1.1971685747593677e-18, 1.1123000879729588e-17, 8.242418783022475e-18, 1.1257003872182592e-17,
	-6.0224538210113705e-18, 3.0236614153574064e-18, 1.2821194372980142e-17, -4.249405314729895e-18,
	-9.091270597324799e-18, -2.3943371495187355e-18, -1.2432209578702523e-17, 2.069806938978935e-17,
	7.83319637697442e-19, -2.032665581126656e-17, -2.16461086040599e-17, -1.2319916200101964e-17,
	2.7114779367326236e-17, 2.122020616196946e-18, 1.7467136443544747e-17, -1.2953893030191963e-17,
	-2.1492361455310972e-17, 2.1836211281198184e-17, -1.612149700764673e-17, -1.5113724418336168e-17,
	-2.8811380259626426e-18, -2.48753990369597e-17, -2.499176776547466e-17, -1.8379648230620457e-18,
	-1.8182541194649598e-17, 2.122222784062318e-17, -1.4116523239904406e-17, -6.181952722542219e-18,
	-1.6618350693852048e-17, -8.307950959627356e-18, -2.4888518873597905e-17, 3.397548559332142e-17,
	-3.1833882216350925e-17, -9.149239241180804e-19, -3.748764246125639e-17, -2.239429485856908e-17,
	2.685492580212308e-17, -5.4267346029482773e-17, -8.903591846974013e-18, -3.058363205263577e-17,
	1.3751689964323675e-17, 9.9400563470175e-18, -3.7397759448726e-17, -3.989161064307651e-17,
	4.3538742607970387e-17, 5.422955873465247e-17, 9.346960920120906e-19, -4.306892322029408e-17,
	-7.603333785634003e-18, 2.823733943928343e-17, -2.0978183882652005e-18, 4.893484946270261e-17,
	2.3190468138462996e-17
};
static const double	gafLog1p[9] = { 0.3333333333333333, -0.25, 0.2, -0.16666666666666666, 0.14285714285714285, -0.125, 0.1111111111111111, -0.1, 0.09090909090909091 };
static const double	gafExp2Hi[64] =
{
	1.0, 1.0108892860517005, 1.0218971486541166, 1.0330248790212284,
	1.0442737824274138, 1.0556451783605572, 1.0671404006768237, 1.0787607977571199,
	1.0905077326652577, 1.102382583307841, 1.1143867425958924, 1.1265216186082418,
	1.1387886347566916, 1.1511892299529827, 1.1637248587775775, 1.1763969916502812,
	1.189207115002721, 1.202156731452703, 1.215247359980469, 1.22848053610687,
	1.241857812073484, 1.255380757024691, 1.2690509571917332, 1.2828700160787783,
	1.2968395546510096, 1.3109612115247644, 1.3252366431597413, 1.339667524053303,
	1.3542555469368927, 1.3690024229745905, 1.383909881963832, 1.3989796725383112,
	1.4142135623730951, 1.42961333839197, 1.4451808069770467, 1.460917794180647,
	1.4768261459394993, 1.4929077282912648, 1.5091644275934228, 1.5255981507445384,
	1.5422108254079407, 1.559004400237837, 1.5759808451078865, 1.593142151342267,
	1.6104903319492543, 1.6280274218573478, 1.645755478153965, 1.6636765803267364,
	1.681792830507429, 1.7001063537185235, 1.718619298122478, 1.7373338352737062,
	1.7562521603732995, 1.7753764925265212, 1.7947090750031072, 1.8142521755003989,
	1.8340080864093424, 1.8539791250833855, 1.8741676341103, 1.8945759815869656,
	1.9152065613971474, 1.9360617934922943, 1.9571441241754002, 1.978456026387951
};
static const double	gafExp2Lo[64] =
{
	0.0, -1.5234778603368577e-17, 5.109225028973444e-17, 7.600838874027088e-18,
	8.551889705537965e-17, 1.759325738772092e-18, -7.899853966841582e-17, -6.656660436056593e-17,
	-3.046782079812471e-17, 5.2660368715706944e-17, 1.0410278456845571e-16, 5.165856758795457e-17,
	8.912812676025408e-17, 3.250710218863827e-17, 3.8292048369240935e-17, 5.554203254218079e-17,
	3.982015231465646e-17, 6.644981499252301e-17, -7.712630692681488e-17, -1.89878163130253e-17,
	4.658027591836937e-17, -6.7113898212968784e-18, 2.667932131342186e-18, 1.713594918243561e-17,
	2.5382502794888315e-17, -7.181536135519454e-17, -2.8587312100388614e-17, 8.927282594831732e-17,
	7.70094837980299e-17, 9.593797919118849e-17, -6.770511658794786e-17, -9.614213209051323e-17,
	-9.667293313452913e-17, -1.2031642489053655e-17, -3.0237581349939873e-17, -5.600377186075216e-17,
	-3.483994556892796e-17, 1.4192920154284036e-17, -1.016455327754295e-16, -1.1024941712342561e-16,
	7.949834809697621e-17, 3.7812070533575275e-17, -1.0136916471278304e-17, -1.0094406542311964e-16,
	2.4707192569797888e-17, -6.712955084707084e-17, -1.0125679913674773e-16, 5.8909926967131e-17,
	8.199010020581497e-17, -8.0237193703977e-18, -1.851380418263111e-17, 3.164389299292957e-17,
	2.960140695448873e-17, 6.429731796556572e-17, 1.8227458427912087e-17, -9.969531538920349e-17,
	3.283107224245627e-17, 9.761887490727594e-17, -6.122763413004143e-17, 3.4034035352165297e-17,
	-1.0619946056195963e-16, 1.0332385960676326e-16, 8.960767791036668e-17, 4.0388753109278167e-17
};
static const double	gafExpSeries[5] = { 0.5, 0.16666666666666666, 0.041666666666666664, 0.008333333333333333, 0.001388888888888889 };
static const double	gafAtanLong[13] = { -0.3333333333333333, 0.2, -0.14285714285714285, 0.1111111111111111, -0.09090909090909091, 0.07692307692307693, -0.06666666666666667, 0.058823529411764705, -0.05263157894736842, 0.047619047619047616, -0.043478260869565216, 0.04, -0.037037037037037035 };
static const double	LN2_OVER_64_HI = 0.01083042469326756;
static const double	LN2_OVER_64_LO = 2.9815858269852933e-12;
static const double	SIXTY_FOUR_OVER_LN2 = 92.33248261689366;

static double Infinity(void)
{
	return BitsDouble(0x7FF0000000000000ULL);
}


//An invalid operation: the default NaN (0 / 0).
static double InvalidNaN(void)
{
	double	fZero;

	fZero = 0.0;
	//noinspection RedundantExpression: 0 / 0 is the invalid operation wanted.
	return fZero / fZero;
}


//s + e = a + b exactly.
static void TwoSum(double a, double b, double* ps, double* pe)
{
	double	s;
	double	bb;

	s = a + b;
	bb = s - a;
	*pe = (a - (s - bb)) + (b - bb);
	*ps = s;
}


//p + e = a * b exactly, by Dekker's split into 26 bit halves.
static void TwoProduct(double a, double b, double* pp, double* pe)
{
	double	p;
	double	c;
	double	ah;
	double	al;
	double	bh;
	double	bl;

	p = a * b;
	c = 134217729.0 * a;
	ah = c - (c - a);
	al = a - ah;
	c = 134217729.0 * b;
	bh = c - (c - b);
	bl = b - bh;
	*pe = ((ah * bh - p) + ah * bl + al * bh) + al * bl;
	*pp = p;
}


//x * 2^n for x from 1/2 to 2 and an n that may make the result subnormal: rounded once.
static double Scale(double x, int n)
{
	if (n > 1023)
	{
		return x * 2.0 * BitsDouble((uint64_t)(n - 1 + 1023) << 52);
	}
	if (n >= -1021)
	{
		return x * BitsDouble((uint64_t)(n + 1023) << 52);
	}
	return x * BitsDouble((uint64_t)(n + 60 + 1023) << 52) * BitsDouble((uint64_t)(-60 + 1023) << 52);
}


//////////////////////////////////////////////////////////////////////////
//
// e^(hi + lo), lo much smaller than hi.  hi + lo = (k/64) ln2 + r with |r| at most
// ln2/128, so e^(hi + lo) = 2^(k/64) e^r, 2^(j/64) from a table to 106 bits and e^r
// - 1 by its series.  Only the last addition and the scaling round much.
//
//////////////////////////////////////////////////////////////////////////
static double ExpExtended(double hi, double lo)
{
	int		k;
	int		j;
	double	fK;
	double	r;
	double	rLow;
	double	p;
	double	fTableHi;
	double	fTableLo;

	k = (int)(hi * SIXTY_FOUR_OVER_LN2 + ((hi < 0) ? -0.5 : 0.5));
	fK = k;
	TwoSum(hi - fK * LN2_OVER_64_HI, lo - fK * LN2_OVER_64_LO, &r, &rLow);
	p = r + r * r * (gafExpSeries[0] + r * (gafExpSeries[1] + r * (gafExpSeries[2] + r * (gafExpSeries[3] + r * gafExpSeries[4])))) + rLow;
	j = k & 63;
	fTableHi = gafExp2Hi[j];
	fTableLo = gafExp2Lo[j];
	return Scale(fTableHi + (fTableLo + fTableHi * p + fTableLo * p), (k - j) / 64);
}


double exp(double x) noexcept
{
	if (x != x)
	{
		return x + x;
	}
	if (x > 709.782712893384)
	{
		return Infinity();
	}
	if (x < -745.1332191019412)
	{
		return 0.0;
	}
	if (fabs(x) < 3.725290298461914e-09)
	{
		return 1.0 + x;
	}
	return ExpExtended(x, 0.0);
}


//////////////////////////////////////////////////////////////////////////
//
// log(x) as *phi + *plo, for a finite x > 0.  x = 2^k m with m from 1 - 1/128 to 2 - 1/128, and
// c = 1 + j/64 the nearest table entry: log x = k ln2 + log c + log(1 + u) where
// u = (m - c) / c is at most 1/128, worked out with its rounding error.
//
//////////////////////////////////////////////////////////////////////////
static void LogExtended(double x, double* phi, double* plo)
{
	uint64_t	ulliBits;
	int			k;
	int			j;
	double		m;
	double		c;
	double		d;
	double		u;
	double		uLow;
	double		p;
	double		e;
	double		hu;
	double		hl;
	double		fSeries;
	double		fHigh;
	double		fLow;
	double		s;
	double		t;

	ulliBits = DoubleBits(x);
	k = 0;
	if ((ulliBits >> 52) == 0)
	{
		//Subnormal: made normal.
		x *= 18014398509481984.0;
		ulliBits = DoubleBits(x);
		k = -54;
	}
	k += (int)(ulliBits >> 52) - 1023;
	m = BitsDouble((ulliBits & 0x000FFFFFFFFFFFFFULL) | 0x3FF0000000000000ULL);
	if (m >= 1.9921875)
	{
		//Just below 2 is just below 1 times 2, so x near 1 has k = 0: k ln2 and log c would cancel.
		m *= 0.5;
		k++;
	}
	j = (int)((m - 1.0) * 64.0 + 0.5);
	c = 1.0 + j / 64.0;

	//u = d / c and its error: d - u c exactly, divided by c.
	d = m - c;
	u = d / c;
	TwoProduct(u, c, &p, &e);
	uLow = ((d - p) - e) / c;

	//log(1 + u) = u - u^2/2 + u^3 (1/3 - u/4 ...); u^2/2 in two parts.
	TwoProduct(u, u, &hu, &hl);
	hu *= 0.5;
	hl *= 0.5;
	fSeries = u * u * u * (gafLog1p[0] + u * (gafLog1p[1] + u * (gafLog1p[2] + u * (gafLog1p[3] + u * (gafLog1p[4] + u * (gafLog1p[5] + u * gafLog1p[6]))))));
	fSeries += uLow - u * uLow;

	//k ln2 + log c + u - u^2/2 + the rest, the large parts added exactly.
	TwoSum(k * LN2_HI, gafLogHi[j], &fHigh, &fLow);
	fLow += k * LN2_LO + gafLogLo[j];
	TwoSum(fHigh, u, &s, &t);
	fLow += t;
	TwoSum(s, -hu, &fHigh, &t);
	fLow += t - hl + fSeries;
	TwoSum(fHigh, fLow, phi, plo);
}


double log(double x) noexcept
{
	double	fHigh;
	double	fLow;

	if (x != x)
	{
		return x + x;
	}
	if (x < 0)
	{
		return InvalidNaN();
	}
	if (x == 0)
	{
		return -Infinity();
	}
	if (IsNaNOrInfinity(x))
	{
		return x;
	}
	LogExtended(x, &fHigh, &fLow);
	return fHigh + fLow;
}


double log10(double x) noexcept
{
	double	fHigh;
	double	fLow;
	double	p;
	double	e;

	if ((x != x) || (x <= 0) || IsNaNOrInfinity(x))
	{
		return log(x);
	}
	LogExtended(x, &fHigh, &fLow);
	TwoProduct(fHigh, INV_LN10, &p, &e);
	e += fHigh * INV_LN10_LO + fLow * INV_LN10;
	return p + e;
}


//////////////////////////////////////////////////////////////////////////
//
// The special cases of C99 F.9.4.4, then e^(y log x) with log x and the product
// kept to about 106 bits.
//
//////////////////////////////////////////////////////////////////////////
static bool IsInteger(double y)
{
	return !IsNaNOrInfinity(y) && (trunc(y) == y);
}


static bool IsOddInteger(double y)
{
	return IsInteger(y) && (fabs(y) < 9007199254740992.0) && (fmod(y, 2.0) != 0);
}


double pow(double x, double y) noexcept
{
	double	fHigh;
	double	fLow;
	double	p;
	double	e;
	double	fResult;
	bool	bNegative;
	bool	bOdd;

	if ((y == 0) || (x == 1.0))
	{
		return 1.0;
	}
	if ((x != x) || (y != y))
	{
		return x + y;
	}
	bOdd = IsOddInteger(y);
	if (x == 0)
	{
		if (y < 0)
		{
			return bOdd ? 1.0 / x : Infinity();
		}
		return bOdd ? x : 0.0;
	}
	if (IsNaNOrInfinity(y))
	{
		if (x == -1.0)
		{
			return 1.0;
		}
		return ((fabs(x) < 1.0) == (y < 0)) ? Infinity() : 0.0;
	}
	if (IsNaNOrInfinity(x))
	{
		if (x < 0)
		{
			if (y < 0)
			{
				return bOdd ? -0.0 : 0.0;
			}
			return bOdd ? -Infinity() : Infinity();
		}
		return (y < 0) ? 0.0 : Infinity();
	}

	bNegative = false;
	if (x < 0)
	{
		if (!IsInteger(y))
		{
			return InvalidNaN();
		}
		bNegative = bOdd;
		x = -x;
	}

	LogExtended(x, &fHigh, &fLow);
	TwoProduct(y, fHigh, &p, &e);
	e += y * fLow;
	TwoSum(p, e, &p, &e);
	if (p > 709.79)
	{
		fResult = Infinity();
	}
	else if (p < -745.2)
	{
		fResult = 0.0;
	}
	else
	{
		fResult = ExpExtended(p, e);
	}
	return bNegative ? -fResult : fResult;
}


//////////////////////////////////////////////////////////////////////////
//
// x mod pi/2 as *pfY0 + *pfY1, from -pi/4 to pi/4, and how many quarter turns were
// taken off.  Below 2^19 pi/2 is taken off in exact 33 bit pieces (Cody-Waite).
// Above, x (2/pi) is worked out with integers from 2/pi's bits (Payne-Hanek).
//
//////////////////////////////////////////////////////////////////////////
static uint32_t TwoOverPiBits(int iLow)
{
	int			iFromTop;
	int			iWord;
	int			iShift;
	uint32_t	uiHigh;
	uint32_t	uiLow;

	//The 32 bits from bit iLow up, bit 0 being the lowest of the 1216.
	if (iLow >= 1216)
	{
		return 0;
	}
	iFromTop = 1216 - 1 - (iLow + 31);
	if (iFromTop < 0)
	{
		iWord = -1;
		iShift = iFromTop + 32;
	}
	else
	{
		iWord = iFromTop / 32;
		iShift = iFromTop % 32;
	}
	uiHigh = (iWord >= 0) ? gauiTwoOverPi[iWord] : 0;
	uiLow = (iWord + 1 < 38) ? gauiTwoOverPi[iWord + 1] : 0;
	if (iShift == 0)
	{
		return uiHigh;
	}
	return (uiHigh << iShift) | (uiLow >> (32 - iShift));
}


static uint64_t ProductBits(uint32_t* auiProduct, int iLow)
{
	int			iLimb;
	int			iShift;
	uint64_t	ulliLow;

	iLimb = iLow / 32;
	iShift = iLow % 32;
	ulliLow = ((uint64_t)auiProduct[iLimb + 1] << 32) | auiProduct[iLimb];
	if (iShift == 0)
	{
		return ulliLow;
	}
	return (ulliLow >> iShift) | ((uint64_t)auiProduct[iLimb + 2] << (64 - iShift));
}


static int ReduceLarge(double x, double* pfY0, double* pfY1)
{
	uint64_t	ulliBits;
	uint64_t	ulliSignificand;
	int			iExponent;
	int			iWindow;
	uint32_t	auiWindow[6];
	uint32_t	auiProduct[10];
	uint32_t	uiM0;
	uint32_t	uiM1;
	uint64_t	ulliCarry;
	uint64_t	ulliT;
	uint64_t	ulliHigh;
	uint64_t	ulliLow;
	uint64_t	ulliTop;
	uint64_t	ulliNext;
	int			i;
	int			n;
	int			iZeros;
	bool		bNegative;
	double		fHigh;
	double		fLow;
	double		p;
	double		e;

	//x = m 2^e.  x 2/pi = m W 2^-180 plus multiples of 8, W being 192 bits of 2/pi.
	ulliBits = DoubleBits(x);
	ulliSignificand = (ulliBits & 0x000FFFFFFFFFFFFFULL) | 0x0010000000000000ULL;
	iExponent = (int)((ulliBits >> 52) & 0x7FF) - 1075;
	iWindow = 1216 - iExponent - 180;
	for (i = 0; i < 6; i++)
	{
		auiWindow[i] = TwoOverPiBits(iWindow + 32 * i);
	}
	uiM0 = (uint32_t)ulliSignificand;
	uiM1 = (uint32_t)(ulliSignificand >> 32);
	for (i = 0; i < 10; i++)
	{
		auiProduct[i] = 0;
	}
	for (i = 0; i < 6; i++)
	{
		ulliT = (uint64_t)auiWindow[i] * uiM0 + auiProduct[i];
		auiProduct[i] = (uint32_t)ulliT;
		ulliCarry = ulliT >> 32;
		ulliT = (uint64_t)auiWindow[i] * uiM1 + auiProduct[i + 1] + ulliCarry;
		auiProduct[i + 1] = (uint32_t)ulliT;
		auiProduct[i + 2] = (uint32_t)(ulliT >> 32);
	}

	//The quarter turns and the fraction (128 bits), rounded to the nearest turn.
	n = (int)(ProductBits(auiProduct, 180) & 7);
	ulliHigh = ProductBits(auiProduct, 116);
	ulliLow = ProductBits(auiProduct, 52);
	bNegative = false;
	if ((ulliHigh >> 63) != 0)
	{
		n++;
		bNegative = true;
		ulliLow = ~ulliLow + 1;
		ulliHigh = ~ulliHigh + ((ulliLow == 0) ? 1 : 0);
	}

	if ((ulliHigh == 0) && (ulliLow == 0))
	{
		*pfY0 = 0.0;
		*pfY1 = 0.0;
		return n;
	}
	iZeros = (ulliHigh != 0) ? __builtin_clzll(ulliHigh) : 64 + __builtin_clzll(ulliLow);
	if (iZeros >= 64)
	{
		ulliHigh = ulliLow << (iZeros - 64);
		ulliLow = 0;
	}
	else if (iZeros > 0)
	{
		ulliHigh = (ulliHigh << iZeros) | (ulliLow >> (64 - iZeros));
		ulliLow <<= iZeros;
	}
	ulliTop = ulliHigh >> 11;
	ulliNext = ((ulliHigh & 0x7FF) << 42) | (ulliLow >> 22);
	fHigh = ldexp((double)ulliTop, 75 - 128 - iZeros);
	fLow = ldexp((double)ulliNext, 22 - 128 - iZeros);

	//Turns to radians.
	TwoProduct(fHigh, PIO2_HI, &p, &e);
	e += fHigh * PIO2_LO + fLow * PIO2_HI;
	TwoSum(p, e, pfY0, pfY1);
	if (bNegative)
	{
		*pfY0 = -*pfY0;
		*pfY1 = -*pfY1;
	}
	return n;
}


static int Reduce(double x, double* pfY0, double* pfY1)
{
	double	fAbsolute;
	double	fN;
	double	fHigh;
	double	fLow;
	double	e;
	int32_t	n;

	fAbsolute = fabs(x);
	if (fAbsolute >= 524288.0)
	{
		n = ReduceLarge(fAbsolute, pfY0, pfY1);
	}
	else
	{
		//Up to 333,773 quarter turns: more than the W65C816's 16-bit int holds.
		n = (int32_t)(fAbsolute * TWO_OVER_PI + 0.5);
		fN = n;
		fHigh = fAbsolute - fN * PIO2_1;
		fLow = 0.0;
		TwoSum(fHigh, -fN * PIO2_2, &fHigh, &e);
		fLow += e;
		TwoSum(fHigh, -fN * PIO2_3, &fHigh, &e);
		fLow += e;
		TwoSum(fHigh, -fN * PIO2_4, &fHigh, &e);
		fLow += e - fN * PIO2_5;
		TwoSum(fHigh, fLow, pfY0, pfY1);
	}
	if (x < 0)
	{
		*pfY0 = -*pfY0;
		*pfY1 = -*pfY1;
		n = -n;
	}
	return (int)(n & 3);
}


//sin(x + y) for |x| <= pi/4 and y much smaller, as fdlibm's __kernel_sin: x and the
//much smaller rest, *plo.
static double SinKernelParts(double x, double y, double* plo)
{
	double	z;
	double	v;
	double	r;

	z = x * x;
	v = z * x;
	r = gafSin[1] + z * (gafSin[2] + z * (gafSin[3] + z * (gafSin[4] + z * (gafSin[5] + z * (gafSin[6] + z * gafSin[7])))));
	*plo = -((z * (0.5 * y - v * r) - y) - v * gafSin[0]);
	return x;
}


static double SinKernel(double x, double y)
{
	double	fHigh;
	double	fLow;

	//Two statements: in one expression the call and the read of fLow are unsequenced, and fLow may be read first.
	fHigh = SinKernelParts(x, y, &fLow);
	return fHigh + fLow;
}


//cos(x + y) for |x| <= pi/4 and y much smaller, as fdlibm's __kernel_cos: an exact
//part and the smaller rest, *plo.
static double CosKernelParts(double x, double y, double* plo)
{
	double	z;
	double	r;
	double	qx;
	double	hz;

	z = x * x;
	r = z * (gafCos[0] + z * (gafCos[1] + z * (gafCos[2] + z * (gafCos[3] + z * (gafCos[4] + z * (gafCos[5] + z * (gafCos[6] + z * gafCos[7])))))));
	if (fabs(x) < 0.3)
	{
		*plo = -(0.5 * z - (z * r - x * y));
		return 1.0;
	}

	//1 - x^2/2 has x^2/4 taken out of both halves first, so 1 - qx is exact.
	if (fabs(x) > 0.78125)
	{
		qx = 0.28125;
	}
	else
	{
		qx = BitsDouble((DoubleBits(fabs(x)) - 0x0020000000000000ULL) & 0xFFFFFFFF00000000ULL);
	}
	hz = 0.5 * z - qx;
	*plo = -(hz - (z * r - x * y));
	return 1.0 - qx;
}


static double CosKernel(double x, double y)
{
	double	fHigh;
	double	fLow;

	//Two statements: in one expression the call and the read of fLow are unsequenced, and fLow may be read first.
	fHigh = CosKernelParts(x, y, &fLow);
	return fHigh + fLow;
}


//tan(x + y), or -1/tan(x + y) if bInverse: the parts of sin and cos divided with the
//division's error put back.
static double TanKernel(double x, double y, bool bInverse)
{
	double	fSinHi;
	double	fSinLo;
	double	fCosHi;
	double	fCosLo;
	double	fNumeratorHi;
	double	fNumeratorLo;
	double	fDenominatorHi;
	double	fDenominatorLo;
	double	q;
	double	p;
	double	e;

	fSinHi = SinKernelParts(x, y, &fSinLo);
	fCosHi = CosKernelParts(x, y, &fCosLo);
	if (bInverse)
	{
		fNumeratorHi = -fCosHi;
		fNumeratorLo = -fCosLo;
		fDenominatorHi = fSinHi;
		fDenominatorLo = fSinLo;
	}
	else
	{
		fNumeratorHi = fSinHi;
		fNumeratorLo = fSinLo;
		fDenominatorHi = fCosHi;
		fDenominatorLo = fCosLo;
	}
	TwoSum(fNumeratorHi, fNumeratorLo, &fNumeratorHi, &fNumeratorLo);
	TwoSum(fDenominatorHi, fDenominatorLo, &fDenominatorHi, &fDenominatorLo);
	q = fNumeratorHi / fDenominatorHi;
	TwoProduct(q, fDenominatorHi, &p, &e);
	return q + ((((fNumeratorHi - p) - e) + fNumeratorLo - q * fDenominatorLo) / fDenominatorHi);
}


double sin(double x) noexcept
{
	double	y0;
	double	y1;

	if (fabs(x) <= PIO4)
	{
		if (fabs(x) < 7.450580596923828e-09)
		{
			return x;
		}
		return SinKernel(x, 0.0);
	}
	if (IsNaNOrInfinity(x))
	{
		return (x != x) ? x + x : InvalidNaN();
	}
	switch (Reduce(x, &y0, &y1) & 3)
	{
	case 0:		return SinKernel(y0, y1);
	case 1:		return CosKernel(y0, y1);
	case 2:		return -SinKernel(y0, y1);
	default:	return -CosKernel(y0, y1);
	}
}


double cos(double x) noexcept
{
	double	y0;
	double	y1;

	if (fabs(x) <= PIO4)
	{
		if (fabs(x) < 7.450580596923828e-09)
		{
			return 1.0;
		}
		return CosKernel(x, 0.0);
	}
	if (IsNaNOrInfinity(x))
	{
		return (x != x) ? x + x : InvalidNaN();
	}
	switch (Reduce(x, &y0, &y1) & 3)
	{
	case 0:		return CosKernel(y0, y1);
	case 1:		return -SinKernel(y0, y1);
	case 2:		return -CosKernel(y0, y1);
	default:	return SinKernel(y0, y1);
	}
}


double tan(double x) noexcept
{
	double	y0;
	double	y1;
	int		iQuadrant;

	if (fabs(x) <= PIO4)
	{
		if (fabs(x) < 7.450580596923828e-09)
		{
			return x;
		}
		return TanKernel(x, 0.0, false);
	}
	if (IsNaNOrInfinity(x))
	{
		return (x != x) ? x + x : InvalidNaN();
	}

	//Reduce sets y0 and y1, so it is called before the call that takes them: arguments have no order of their own.
	iQuadrant = Reduce(x, &y0, &y1);
	return TanKernel(y0, y1, (iQuadrant & 1) != 0);
}


//////////////////////////////////////////////////////////////////////////
//
// atan(a) for a from 0 to 1: below 3/16 by its series, otherwise from a's nearest
// eighth c: atan a = atan c + atan((a - c) / (1 + a c)), the second by its series.
//
//////////////////////////////////////////////////////////////////////////
static double AtanSeries(double t)
{
	double	z;

	z = t * t;
	return t + t * z * (gafAtan[0] + z * (gafAtan[1] + z * (gafAtan[2] + z * (gafAtan[3] + z * (gafAtan[4] + z * (gafAtan[5] + z * gafAtan[6]))))));
}


//atan(a) as the returned part and the smaller *plo.  t's division error is kept.
static double AtanUnitParts(double a, double* plo)
{
	int		k;
	int		i;
	double	c;
	double	t;
	double	tLow;
	double	z;
	double	r;
	double	fNumerator;
	double	fDenominator;
	double	fDenominatorLow;
	double	p;
	double	e;

	if (a < 0.1875)
	{
		z = a * a;
		r = gafAtanLong[12];
		for (i = 11; i >= 0; i--)
		{
			r = gafAtanLong[i] + z * r;
		}
		*plo = a * z * r;
		return a;
	}
	k = (int)(a * 8.0 + 0.5);
	c = k / 8.0;
	fNumerator = a - c;
	TwoProduct(a, c, &p, &e);
	TwoSum(1.0, p, &fDenominator, &fDenominatorLow);
	fDenominatorLow += e;
	t = fNumerator / fDenominator;
	TwoProduct(t, fDenominator, &p, &e);
	tLow = (((fNumerator - p) - e) - t * fDenominatorLow) / fDenominator;
	*plo = gafAtanLo[k] + (AtanSeries(t) + tLow / (1.0 + t * t));
	return gafAtanHi[k];
}


//atan(a + fALow) for a >= 0 and fALow much smaller, as the returned part and *plo.
//Above 1 it is pi/2 - atan(1/a), 1/a with its rounding error.
static double AtanExtended(double a, double fALow, double* plo)
{
	double	r;
	double	rLow;
	double	p;
	double	e;
	double	fHigh;
	double	fLow;
	double	s;

	if (a > 7.378697629483821e19)
	{
		*plo = PIO2_LO;
		return PIO2_HI;
	}
	if (a > 1.0)
	{
		r = 1.0 / a;
		TwoProduct(r, a, &p, &e);
		rLow = (((1.0 - p) - e) - r * fALow) / a;
		fHigh = AtanUnitParts(r, &fLow);
		TwoSum(PIO2_HI, -fHigh, &s, &e);
		*plo = e + (PIO2_LO - fLow - rLow / (1.0 + r * r));
		return s;
	}
	fHigh = AtanUnitParts(a, &fLow);
	*plo = fLow + fALow / (1.0 + a * a);
	return fHigh;
}


double atan(double x) noexcept
{
	double	a;
	double	fResult;
	double	fLow;

	if (x != x)
	{
		return x + x;
	}
	a = fabs(x);
	if (a < 7.450580596923828e-09)
	{
		return x;
	}
	fResult = AtanExtended(a, 0.0, &fLow);
	fResult += fLow;
	return (x < 0) ? -fResult : fResult;
}


//////////////////////////////////////////////////////////////////////////
//
// asin(x) - x for |x| <= 1/2, by its series.
//
//////////////////////////////////////////////////////////////////////////
static double AsinRest(double x)
{
	double	z;
	double	r;
	int		i;

	z = x * x;
	r = gafAsin[28];
	for (i = 27; i >= 0; i--)
	{
		r = gafAsin[i] + z * r;
	}
	return x * z * r;
}


double asin(double x) noexcept
{
	double	a;
	double	t;
	double	s;
	double	w;
	double	c;
	double	fResult;

	if (x != x)
	{
		return x + x;
	}
	a = fabs(x);
	if (a > 1.0)
	{
		return InvalidNaN();
	}
	if (a == 1.0)
	{
		return x * (PIO2_HI + PIO2_LO);
	}
	if (a < 7.450580596923828e-09)
	{
		return x;
	}
	if (a <= 0.5)
	{
		return x + AsinRest(x);
	}

	//asin a = pi/2 - 2 asin s, s = sqrt((1 - a)/2) = w + c, w with the low 32 bits cleared.
	t = (1.0 - a) * 0.5;
	s = sqrt(t);
	w = BitsDouble(DoubleBits(s) & 0xFFFFFFFF00000000ULL);
	c = (t - w * w) / (s + w);
	fResult = (PIO2_HI - 2.0 * w) - (2.0 * (c + AsinRest(s)) - PIO2_LO);
	return (x < 0) ? -fResult : fResult;
}


double acos(double x) noexcept
{
	double	a;
	double	t;
	double	s;
	double	w;
	double	c;

	if (x != x)
	{
		return x + x;
	}
	a = fabs(x);
	if (a > 1.0)
	{
		return InvalidNaN();
	}
	if (x == 1.0)
	{
		return 0.0;
	}
	if (x == -1.0)
	{
		return PI_HI + PI_LO;
	}
	if (a <= 0.5)
	{
		TwoSum(PIO2_HI, -x, &s, &c);
		return s + (c + (PIO2_LO - AsinRest(x)));
	}
	if (x < 0)
	{
		//pi - 2 asin(sqrt((1 + x)/2)), the root split as in asin.
		t = (1.0 + x) * 0.5;
		s = sqrt(t);
		w = BitsDouble(DoubleBits(s) & 0xFFFFFFFF00000000ULL);
		c = (t - w * w) / (s + w);
		TwoSum(PI_HI, -2.0 * w, &t, &a);
		return t + (a - 2.0 * (c + AsinRest(s) - PIO2_LO));
	}

	//2 asin(sqrt((1 - x)/2)), s split as in asin.
	t = (1.0 - x) * 0.5;
	s = sqrt(t);
	w = BitsDouble(DoubleBits(s) & 0xFFFFFFFF00000000ULL);
	c = (t - w * w) / (s + w);
	return 2.0 * (w + (c + AsinRest(s)));
}


//The angle of (x, y), with the signs of zeros and infinities as C99 F.9.1.4.
double atan2(double y, double x) noexcept
{
	double	z;
	double	fLow;
	double	ax;
	double	ay;
	double	q;
	double	p;
	double	e;
	bool	bInfiniteX;
	bool	bInfiniteY;

	if ((x != x) || (y != y))
	{
		return x + y;
	}
	if (x == 1.0)
	{
		return atan(y);
	}
	bInfiniteX = IsNaNOrInfinity(x);
	bInfiniteY = IsNaNOrInfinity(y);
	if (y == 0)
	{
		if ((DoubleBits(x) >> 63) == 0)
		{
			return y;
		}
		return ((DoubleBits(y) >> 63) != 0) ? -(PI_HI + PI_LO) : PI_HI + PI_LO;
	}
	if ((x == 0) || (bInfiniteY && !bInfiniteX))
	{
		return (y < 0) ? -(PIO2_HI + PIO2_LO) : PIO2_HI + PIO2_LO;
	}
	if (bInfiniteX)
	{
		if (bInfiniteY)
		{
			z = (x > 0) ? PIO4 : 3.0 * PIO4;
		}
		else
		{
			z = (x > 0) ? 0.0 : PI_HI + PI_LO;
		}
		return (y < 0) ? -z : z;
	}

	//|y / x| with the division's error.  Huge and tiny values are scaled first so the
	//products stay finite and normal.
	ax = fabs(x);
	ay = fabs(y);
	if ((ax > 1e300) || (ay > 1e300))
	{
		ax *= 1.2446030555722283e-60;
		ay *= 1.2446030555722283e-60;
	}
	else if ((ax < 1e-300) && (ay < 1e-300))
	{
		ax *= 8.034690221294951e59;
		ay *= 8.034690221294951e59;
	}
	q = ay / ax;
	if ((q > 7.378697629483821e19) || IsNaNOrInfinity(q))
	{
		z = PIO2_HI;
		fLow = PIO2_LO;
	}
	else if (q < 1e-300)
	{
		z = q;
		fLow = 0.0;
	}
	else
	{
		TwoProduct(q, ax, &p, &e);
		z = AtanExtended(q, ((ay - p) - e) / ax, &fLow);
	}
	if (x < 0)
	{
		//pi - atan, rounded once.
		TwoSum(PI_HI, -z, &z, &e);
		fLow = e + (PI_LO - fLow);
	}
	z += fLow;
	return (y < 0) ? -z : z;
}


//////////////////////////////////////////////////////////////////////////
//
// 2^n, exactly, for n from -1074 to 1023.
//
//////////////////////////////////////////////////////////////////////////
static double PowerOfTwo(int n)
{
	if (n >= -1022)
	{
		return BitsDouble((uint64_t)(n + 1023) << 52);
	}
	return BitsDouble(1ULL << (n + 1074));
}


//////////////////////////////////////////////////////////////////////////
//
// sqrt(x^2 + y^2) without overflow or underflow on the way.  The larger is scaled to
// 1 to 2 (exactly: by a power of two), the sum of the squares worked out in
// double-double and the root corrected once by Newton's method.  An infinity wins
// over a NaN (C99 F.9.4.3).
//
//////////////////////////////////////////////////////////////////////////
double hypot(double x, double y) noexcept
{
	double	a;
	double	b;
	double	t;
	double	p1;
	double	e1;
	double	p2;
	double	e2;
	double	s;
	double	se;
	double	r;
	double	q;
	double	qe;
	int		iExponent;

	a = fabs(x);
	b = fabs(y);
	if (IsNaNOrInfinity(a) || IsNaNOrInfinity(b))
	{
		if ((DoubleBits(a) == 0x7FF0000000000000ULL) || (DoubleBits(b) == 0x7FF0000000000000ULL))
		{
			return Infinity();
		}
		return x + y;
	}
	if (a < b)
	{
		t = a;
		a = b;
		b = t;
	}
	if (b == 0.0)
	{
		return a;
	}
	iExponent = Exponent(a);
	if (iExponent - Exponent(b) > 60)
	{
		return a + b;
	}

	a *= PowerOfTwo(-iExponent);
	b *= PowerOfTwo(-iExponent);
	TwoProduct(a, a, &p1, &e1);
	TwoProduct(b, b, &p2, &e2);
	TwoSum(p1, p2, &s, &se);
	se += e1 + e2;
	r = sqrt(s + se);
	TwoProduct(r, r, &q, &qe);
	r += (((s - q) - qe) + se) / (2.0 * r);
	return r * PowerOfTwo(iExponent);
}


long lround(double x) noexcept								{ return (long)round(x); }
long lroundf(float x) noexcept								{ return (long)round((double)x); }
long long llround(double x) noexcept							{ return (long long)round(x); }
long long llroundf(float x) noexcept							{ return (long long)round((double)x); }
float hypotf(float x, float y) noexcept						{ return (float)hypot((double)x, (double)y); }
float asinf(float x) noexcept								{ return (float)asin((double)x); }
float acosf(float x) noexcept								{ return (float)acos((double)x); }
float expf(float x) noexcept									{ return (float)exp(x); }
float logf(float x) noexcept									{ return (float)log(x); }
float powf(float x, float y) noexcept						{ return (float)pow(x, y); }
float sinf(float x) noexcept									{ return (float)sin(x); }
float cosf(float x) noexcept									{ return (float)cos(x); }
float tanf(float x) noexcept									{ return (float)tan(x); }
float atanf(float x) noexcept								{ return (float)atan(x); }
float atan2f(float y, float x) noexcept						{ return (float)atan2(y, x); }
long double expl(long double x) noexcept						{ return exp(x); }
long double logl(long double x) noexcept						{ return log(x); }
long double log10l(long double x) noexcept					{ return log10(x); }
long double powl(long double x, long double y) noexcept		{ return pow(x, y); }



//////////////////////////////////////////////////////////////////////////
//
// The lesser and the greater.  A NaN is missing data: the other argument
// is the result (C99 7.12.12.2), a NaN only when both are.  Of the two
// zeros the negative one is the lesser.
//
//////////////////////////////////////////////////////////////////////////
double fmin(double x, double y) noexcept
{
	if (x != x)
	{
		return y;
	}
	if (y != y)
	{
		return x;
	}
	if (x == y)
	{
		return (DoubleBits(x) >> 63) ? x : y;
	}
	return (x < y) ? x : y;
}


double fmax(double x, double y) noexcept
{
	if (x != x)
	{
		return y;
	}
	if (y != y)
	{
		return x;
	}
	if (x == y)
	{
		return (DoubleBits(x) >> 63) ? y : x;
	}
	return (x > y) ? x : y;
}


//A float is exact as a double, and the result is one of the arguments.
float fminf(float x, float y) noexcept						{ return (float)fmin((double)x, (double)y); }
float fmaxf(float x, float y) noexcept						{ return (float)fmax((double)x, (double)y); }
long double fminl(long double x, long double y) noexcept		{ return fmin(x, y); }
long double fmaxl(long double x, long double y) noexcept		{ return fmax(x, y); }


#if defined(__65C64__) || defined(__W65C816__)
//A host's math.h has its own (C99 macros or C++ overloads).  A NaN is not equal to itself.
bool isnan(double x) noexcept		{ return x != x; }
bool isnan(float x) noexcept			{ return x != x; }
bool isinf(double x) noexcept		{ return IsNaNOrInfinity(x) && (x == x); }
bool isinf(float x) noexcept			{ return isinf((double)x); }
bool isfinite(double x) noexcept		{ return !IsNaNOrInfinity(x); }
bool isfinite(float x) noexcept		{ return isfinite((double)x); }
#endif // __65C64__ || __W65C816__

