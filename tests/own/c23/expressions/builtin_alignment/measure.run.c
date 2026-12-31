// N3096 6.4.1, 6.5.3.4 and 6.6. Both keywords accept qualified real types.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

unsigned long integer_alignment(void) {
    return _Alignof(const unsigned long long);
}

unsigned long float_alignment(void) {
    return alignof(volatile float);
}

unsigned long double_alignment(void) {
    return _Alignof(const volatile double);
}

unsigned long extended_alignment(void) {
    return alignof(long double);
}

unsigned long precedence(void) {
    return 3 + alignof(short) * 5;
}
