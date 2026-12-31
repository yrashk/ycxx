// [expr.ref], [expr.unary.op] and [dcl.type.decltype]. C++ keeps the exact enum pointer types.
enum Mode { first, last };
struct Entry { Mode mode; const Mode frozen; volatile Mode live; };
static_assert(__is_same(decltype(&((Entry *)0)->mode), Mode *));
static_assert(__is_same(decltype(&((Entry *)0)->frozen), const Mode *));
static_assert(__is_same(decltype(&((Entry *)0)->live), volatile Mode *));
static_assert(!__is_same(decltype(&((Entry *)0)->mode), unsigned int *));
