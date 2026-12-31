// [dcl.typedef], [class.mem] and [support.types.layout]. Repeated synonyms preserve identity.
#include "layout.h"
static_assert(__is_same(Progress, Snapshot));
static_assert(__is_same(Journal, Event));
static_assert(__is_same(Entry, Event));
static_assert(sizeof(Event) == 16 && alignof(Entry) == 8);
static_assert(__builtin_offsetof(Event, state) == 8);
static_assert(__builtin_offsetof(Archive, item) == 8);
static_assert(__builtin_offsetof(Archive, trailer) == 24);
static_assert(sizeof(Archive) == 32);
