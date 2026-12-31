// [dcl.enum], [conv.integral], [conv.ptr] and [stmt.return].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "codes.h"

void *empty_pointer() {
    return nullptr;
}
}
