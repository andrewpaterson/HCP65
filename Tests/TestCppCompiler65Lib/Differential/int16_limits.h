// int16_limits.h: <limits.h> with a 16 bit int's INT_MAX, INT_MIN and UINT_MAX, given to a native build by -include.
// Csmith's safe_math.h picks its branches by them (#if (INT16_MAX>=INT_MAX)), so the build prints what the
// W65C816's int width alone would make of the program.  reduce.py keeps a smaller W65C816 "differs" only if this
// build still prints the native checksum.
#include <limits.h>
#undef INT_MAX
#undef INT_MIN
#undef UINT_MAX
#define INT_MAX 32767
#define INT_MIN (-32767 - 1)
#define UINT_MAX 65535U
