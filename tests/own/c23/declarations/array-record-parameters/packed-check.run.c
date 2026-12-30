// N3096 6.5.2.2, 6.7.2.1, 6.7.6.3 and 6.9.1.
// XFAIL: gcc@darwin-arm64 GCC and Clang disagree on stack placement after nine ints (#4656).
// PEER: packed-caller-control.run.cpp
// EXIT: 0
#include "packed.h"
#include "packed-check.h"
