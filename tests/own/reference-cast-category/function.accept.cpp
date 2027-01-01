// [expr.static.cast] and [expr.unary.op]. Even an rvalue reference to function yields an lvalue.
using Fn = int(int);
int echo(int n);
static_assert(__is_same(decltype(static_cast<Fn&&>(echo)), Fn&));
Fn *address() { return &(static_cast<Fn&&>(echo)); }
