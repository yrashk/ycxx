// N3096 6.3.2.1 and 6.5.1.1. A byte-width match must preserve association qualifiers.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4816 GCC selects the unqualified unsigned char association by width.
// PEER: observer.cpp
// EXIT: 0
#define BYTE_MATCH 0
#include "classify.h"
