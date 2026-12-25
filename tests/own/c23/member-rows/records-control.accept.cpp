// [dcl.array] and [expr.sizeof]. Equal byte sizes can conceal reversed bounds.
#include "records.h"
static_assert(__is_same(decltype(GridAlias::cells), unsigned short[3][5]));
static_assert(__is_same(decltype(GridLiteral::cells), GridCell[3][5]));
static_assert(__is_same(decltype(GridTranspose::cells), GridCell[5][3]));
static_assert(__builtin_offsetof(GridAlias, cells) == 2);
static_assert(__builtin_offsetof(GridAlias, trailer) == 32);
static_assert(sizeof(GridAlias) == 36 && alignof(GridAlias) == 4);
