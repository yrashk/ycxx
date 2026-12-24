// [dcl.enum] and [class.mem.general]. Preserve the nominal type at each offset.
#include "phase.h"
static_assert(__is_same(decltype(Record::phase), Phase));
static_assert(__is_same(decltype(Record::initial), const Phase));
static_assert(__is_same(decltype(Record::observed), volatile Phase));
static_assert(__builtin_offsetof(Record, phase) == 4);
static_assert(__builtin_offsetof(Record, initial) == 8);
static_assert(__builtin_offsetof(Record, observed) == 12);
static_assert(__builtin_offsetof(Record, stamp) == 16);
static_assert(sizeof(Record) == 24 && alignof(Record) == 8);
