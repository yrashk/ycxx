// [basic.scope.block], [expr.cond] and [conv.ptr].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "choice.h"

unsigned char *empty() {
    unsigned char *selected = nullptr;
    return selected;
}
}
