// [expr.call], [class.copy.ctor] and [dcl.link]. Cross the C boundary in both directions.
// PEER: caller.c
// EXIT: 0
extern "C" {
#include "api.h"
}
#include "relay.h"
