// N3096 6.3.2.1 and 6.5.1.1. A byte-width match must preserve association qualifiers.
// FLAGS: -fcompat=gcc -pedantic-errors
// XFAIL: clang #4816 Clang keeps the declared unsigned int type.
// PEER: observer.cpp
// EXIT: 0
#define BYTE_MATCH 1
#include "classify.h"
