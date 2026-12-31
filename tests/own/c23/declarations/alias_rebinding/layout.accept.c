// N3096 6.7.2.1, 6.7.8 and 7.21. Both levels retain their original placement.
#include "layout.h"
static_assert(sizeof(Event) == 16);
static_assert(alignof(Entry) == 8);
static_assert(__builtin_offsetof(Event, state) == 8);
static_assert(__builtin_offsetof(struct Archive, item) == 8);
static_assert(__builtin_offsetof(struct Archive, trailer) == 24);
static_assert(sizeof(struct Archive) == 32);
