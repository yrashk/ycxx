// [dcl.ptr], [dcl.array], [class.mem.general] and [support.types.layout].
// EXIT: 0
#include "rows.h"

static_assert(__is_same(decltype(Grid::row), int (*)[3]));
static_assert(__is_same(decltype(Grid::fixed), int (*const)[3]));
static_assert(__is_same(decltype(Grid::current), int (*volatile)[3]));
static_assert(__is_same(decltype(Grid::input), const int (*)[3]));
static_assert(__is_same(decltype(Grid::output), volatile int (*)[3]));
