// [expr.eq] and [expr.unary.op]. The same pointer comparisons yield bool in C++.
// EXIT: 0
#include "ring.run.c"
static_assert(__is_same(decltype(Node::prev == Node::next), bool));
