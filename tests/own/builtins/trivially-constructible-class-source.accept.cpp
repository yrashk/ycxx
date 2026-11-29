// [meta.unary.prop]: a class without conversion functions does not initialize an int.
struct Source {};
struct Converts { operator int() const; };
static_assert(!__is_trivially_constructible(int, Source));
static_assert(!__is_constructible(int, Source));
static_assert(__is_constructible(int, Converts));
static_assert(!__is_trivially_constructible(int, Converts));
