// [meta.unary.prop]: binding a reference is trivial.
static_assert(__is_trivially_constructible(int&, int&));
static_assert(__is_trivially_constructible(const int&, int));
static_assert(!__is_trivially_constructible(int&, int));
