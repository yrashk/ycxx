// [class.union], [expr.sizeof] and [dcl.type.cv]. Both structures retain their nominal types.
#include "value.h"
#include "padded.accept.c"
static_assert(__is_same(decltype(Value::pair), Pair));
static_assert(__is_same(decltype(Value::frozen), const Pair));
static_assert(__is_same(decltype(Slot::location), volatile Point));
static_assert(__is_same(decltype(Slot::origin), const Point));
static_assert(__builtin_offsetof(Value, scalar) == 0);
static_assert(__builtin_offsetof(Value, pair) == 0 && __builtin_offsetof(Value, frozen) == 0);
static_assert(__builtin_offsetof(Slot, word) == 0);
static_assert(__builtin_offsetof(Slot, location) == 0 && __builtin_offsetof(Slot, origin) == 0);
static_assert(sizeof(Pair) == 16 && sizeof(Value) == 16 && alignof(Value) == 8);
static_assert(sizeof(Point) == 12 && sizeof(Slot) == 16 && alignof(Slot) == 8);
