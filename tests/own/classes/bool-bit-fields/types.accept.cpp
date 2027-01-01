// [class.bit], [conv.prom], [dcl.init.aggr]. Unnamed fields take no initializers.
#include "flags.h"

static_assert(__is_same(decltype(Flags::active), bool));
static_assert(__is_same(decltype(+Flags::active), int));
static_assert(sizeof(Flags) == 2 && alignof(Flags) == 1);
constexpr Flags initial{true, false, true, false, true};
static_assert(initial.guard && !initial.active && initial.ready);
static_assert(!initial.armed && initial.sticky);

constexpr bool changed(int n) {
    Flags bits{};
    bits.active = n;
    return bits.active;
}
static_assert(changed(2) && changed(-8) && !changed(0));
