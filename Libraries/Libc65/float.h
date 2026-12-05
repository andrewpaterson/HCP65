//The floating point types' limits: float is IEEE 754 single, double and long double IEEE 754 double (long double is a
//type of its own, as wide as double), all in software, rounding to nearest.  C99's set, as C++14's <cfloat> has it:
//C11's FLT_TRUE_MIN, FLT_DECIMAL_DIG and FLT_HAS_SUBNORM wait for C++17 (CommonLibraries Cpp14CompliancePlan.txt D1 i).
#ifndef __LIBC65_FLOAT_H__
#define __LIBC65_FLOAT_H__


#define FLT_RADIX			2
#define FLT_ROUNDS			1		//To nearest.
#define FLT_EVAL_METHOD		0		//Each operation in its own type.
#define DECIMAL_DIG			17		//The digits that give any long double back.

#define FLT_MANT_DIG		24
#define FLT_DIG				6
#define FLT_MIN_EXP			(-125)
#define FLT_MIN_10_EXP		(-37)
#define FLT_MAX_EXP			128
#define FLT_MAX_10_EXP		38
#define FLT_MAX				3.40282347e+38F
#define FLT_EPSILON			1.19209290e-07F
#define FLT_MIN				1.17549435e-38F

#define DBL_MANT_DIG		53
#define DBL_DIG				15
#define DBL_MIN_EXP			(-1021)
#define DBL_MIN_10_EXP		(-307)
#define DBL_MAX_EXP			1024
#define DBL_MAX_10_EXP		308
#define DBL_MAX				1.7976931348623157e+308
#define DBL_EPSILON			2.2204460492503131e-16
#define DBL_MIN				2.2250738585072014e-308

#define LDBL_MANT_DIG		53
#define LDBL_DIG			15
#define LDBL_MIN_EXP		(-1021)
#define LDBL_MIN_10_EXP		(-307)
#define LDBL_MAX_EXP		1024
#define LDBL_MAX_10_EXP		308
#define LDBL_MAX			1.7976931348623157e+308L
#define LDBL_EPSILON		2.2204460492503131e-16L
#define LDBL_MIN			2.2250738585072014e-308L


#endif // __LIBC65_FLOAT_H__
