// [expr.call], [expr.ref] and [expr.unary.op]. Preserve the selected slot across recursion.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "calls.h"
}
