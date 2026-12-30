// [expr.call], [class.copy.ctor] and [dcl.link]. Cross the C boundary in both directions.
// PEER: relay.c
// EXIT: 0
extern "C" {
#include "api.h"
}
#include "caller.h"
