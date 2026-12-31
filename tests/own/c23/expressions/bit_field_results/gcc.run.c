// N3096 6.3.1.1, 6.5.1.1, 6.5.3.4 and 6.5.16.
// FLAGS: -fcompat=gcc -pedantic-errors
// XFAIL: clang #4817 Clang keeps the declared unsigned int result type.
// EXIT: 0
#define K3 5
#define B3 1
#define K8 1
#define B8 1
#define K10 5
#define B10 2
#define K16 2
#define B16 2
#define K17 5
#define POST 4
#include "results.h"
