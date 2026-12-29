// [expr.call], [class.copy.ctor] and [dcl.link]. Forward a copy across the C boundary.
// PEER: provider.c
// EXIT: 0
extern "C" {
#include "api.h"
}
#include "calls.h"
