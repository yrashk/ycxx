// [expr.call], [class.copy.ctor] and [dcl.link].
// Compile both sides of the same call with one compiler.
// EXIT: 0
extern "C" {
#include "packed.h"
}
#include "packed-check.h"
#include "packed-caller.h"
