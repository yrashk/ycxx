// N3096 6.3.1.1, 6.3.2.1, 6.5.1.1 and 6.7.2.1.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4816 GCC selects by width for narrow bit-fields.
// EXIT: 0
#define S3 5
#define U3 6
#define S8 5
#define U8 6
#define S16 5
#define U16 6
#include "classify.h"
