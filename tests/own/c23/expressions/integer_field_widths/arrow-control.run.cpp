// [expr.ref], [expr.ass] and [expr.arith.conv]. Exercise the same wide stores through C linkage.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "write.h"
}
