// [expr.call], [class.copy.ctor] and [dcl.link].
// XFAIL: gcc@darwin-arm64 GCC and Clang disagree on stack placement after nine ints (#4656).
// PEER: packed-caller.run.c
// EXIT: 0
extern "C" {
#include "packed.h"
}
#include "packed-check.h"
