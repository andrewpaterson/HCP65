// int16_limits.h: <limits.h> with a 16 bit int's INT_MAX, INT_MIN and UINT_MAX, given to a native build by -include.
// Csmith's safe_math.h picks its branches by them (#if (INT16_MAX>=INT_MAX)), so the build prints what the
// W65C816's int width alone would make of the program.  triage.py puts a W65C816 "differs" in pile a when this
// build prints the W65C816's checksum; reduce.py keeps a smaller one only if it still prints the native checksum.
#include <limits.h>
#undef INT_MAX
#undef INT_MIN
#undef UINT_MAX
#define INT_MAX 32767
#define INT_MIN (-32767 - 1)
#define UINT_MAX 65535U
