// N3096 6.3.1.1, 6.5.1.1, 6.5.3.4 and 6.5.16.
// FLAGS: -fcompat=spec -pedantic-errors
// XFAIL: gcc #4817 GCC sizes the assignment result by field width.
// XFAIL: clang #4818 Clang drops the field range after postfix update.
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
#define POST 4
#include "results.h"
