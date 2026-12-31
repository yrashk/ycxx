// N3096 6.3.1.1, 6.5.1.1, 6.5.3.4 and 6.5.16.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4817 GCC sizes the assignment result by field width.
// EXIT: 0
#define K3 3
#define B3 4
#define K8 3
#define B8 4
#define K10 3
#define B10 4
#define K16 3
#define B16 4
#define K17 3
#define POST 3
#include "results.h"
