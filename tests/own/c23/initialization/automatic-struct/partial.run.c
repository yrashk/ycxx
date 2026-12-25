// N3220 6.7.11. The omitted integer and callback are initialized to zero and a null pointer.
// PEER: partial-observer.cpp
// EXIT: 0
#include "partial.h"

int reset(void) {
    struct Slot slot = {0};
    return verify(&slot);
}

int pair_case(void) {
    struct Pair pair = {41, 0xf1234567U};
    return inspect_pair(&pair);
}
