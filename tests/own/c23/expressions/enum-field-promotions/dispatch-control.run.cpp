// [conv.prom] and [stmt.switch]. Both small unscoped enums promote to int in C++.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "dispatch.h"
}
static_assert(__is_same(decltype(+Low), int));
static_assert(__is_same(decltype(+Down), int));
