// N3096 6.5.3.4, 6.7.2.1, 6.7.6.1 and 7.21. Native LP64 function pointer layout.
#include "actions.h"

static_assert(sizeof(struct Actions) == 32);
static_assert(alignof(struct Actions) == 8);
static_assert(__builtin_offsetof(struct Actions, poll) == 0);
static_assert(__builtin_offsetof(struct Actions, count) == 8);
static_assert(__builtin_offsetof(struct Actions, reset) == 16);
static_assert(__builtin_offsetof(struct Actions, stamp) == 24);
