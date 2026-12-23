// [class.mem], [dcl.array] and [expr.sizeof]. Native targets use four-byte int.
#include "records.h"
static_assert(sizeof(Pair) == 8 && __builtin_offsetof(Pair, right) == 4);
static_assert(sizeof(Policy) == 16 && alignof(Policy) == 4);
static_assert(__builtin_offsetof(Policy, probes) == 4 && __builtin_offsetof(Policy, tag) == 12);
static_assert(sizeof(List) == 28 && __builtin_offsetof(List, middle) == 8);
static_assert(__builtin_offsetof(List, right) == 12 && __builtin_offsetof(List, end) == 24);
