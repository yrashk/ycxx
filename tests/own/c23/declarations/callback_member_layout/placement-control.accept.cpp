// [dcl.ptr], [dcl.typedef] and [support.types.layout]. Check each pointer independently.
extern "C" {
#include "actions.h"
}

static_assert(__is_same(decltype(Actions::poll), Poll *const));
static_assert(__is_same(decltype(Actions::count), Count *volatile));
static_assert(__is_same(decltype(Actions::reset), Reset *const volatile));
static_assert(__is_same(decltype(Actions::stamp), Stamp *));
static_assert(sizeof(Actions) == 4 * sizeof(Poll *));
static_assert(alignof(Actions) == alignof(Count *));
static_assert(__builtin_offsetof(Actions, poll) == 0);
static_assert(__builtin_offsetof(Actions, count) == sizeof(Poll *));
static_assert(__builtin_offsetof(Actions, reset) == 2 * sizeof(Poll *));
static_assert(__builtin_offsetof(Actions, stamp) == 3 * sizeof(Poll *));
