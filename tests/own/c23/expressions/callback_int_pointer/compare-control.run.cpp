// [conv.qual], [conv.ptr], [expr.call] and [dcl.link]. Call C callbacks from C++.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "provider.h"
}
