// [meta.unary.prop], [dcl.init.ref]: a reference binds to an lvalue of its type, not to a prvalue.
static_assert(__is_constructible(int&, int&));
static_assert(!__is_constructible(int&, int));
static_assert(!__is_constructible(int&, long&));
static_assert(__is_constructible(const int&, long&));
static_assert(!__is_constructible(int&, int&, int&));
