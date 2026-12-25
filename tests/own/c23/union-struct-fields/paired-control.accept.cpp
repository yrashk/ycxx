// [class.union] and [dcl.typedef]. Both members have the same declared type.
#include "shape.h"
static_assert(__is_same(decltype(ByTag::slot), Slot));
static_assert(__is_same(decltype(ByAlias::slot), Slot));
static_assert(sizeof(ByTag) == sizeof(ByAlias));
static_assert(alignof(ByTag) == alignof(ByAlias));
static_assert(__builtin_offsetof(ByTag, slot) == 0);
static_assert(__builtin_offsetof(ByAlias, slot) == 0);
