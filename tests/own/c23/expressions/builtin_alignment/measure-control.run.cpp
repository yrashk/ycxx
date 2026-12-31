// [expr.alignof], [expr.mul] and [expr.add].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

unsigned long integer_alignment(void) { return alignof(const unsigned long long); }
unsigned long float_alignment(void) { return alignof(volatile float); }
unsigned long double_alignment(void) { return alignof(const volatile double); }
unsigned long extended_alignment(void) { return alignof(long double); }
unsigned long precedence(void) { return 3 + alignof(short) * 5; }
}
