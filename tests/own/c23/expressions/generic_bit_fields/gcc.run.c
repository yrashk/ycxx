// N3096 6.3.1.1, 6.3.2.1, 6.5.1.1 and 6.7.2.1.
// FLAGS: -fcompat=gcc -pedantic-errors
// XFAIL: clang #4816 Clang selects the declared types of narrow bit-fields.
// EXIT: 0
#define S3 7
#define U3 7
#define S8 1
#define U8 2
#define S16 3
#define U16 4
#include "classify.h"
