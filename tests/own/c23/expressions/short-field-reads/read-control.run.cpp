// [conv.prom], [conv.integral] and [expr.ref]. The arithmetic result has type int.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "reads.h"
}
static_assert(__is_same(decltype(Sample::delta), short));
static_assert(__is_same(decltype(Sample::key), unsigned short));
static_assert(__is_same(decltype(Sample::key - Sample::delta), int));
