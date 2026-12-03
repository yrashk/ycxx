// [meta.unary.prop]: binding a reference does not throw.
static_assert(__is_nothrow_constructible(int&, int&));
static_assert(__is_nothrow_constructible(const int&, int));
static_assert(!__is_nothrow_constructible(int&, int));
