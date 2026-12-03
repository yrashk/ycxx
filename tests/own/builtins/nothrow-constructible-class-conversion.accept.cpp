// [meta.unary.prop], [over.match.conv]: direct-initialization through a conversion function
// is nothrow exactly when that function is.
struct Conversion {
    operator double() noexcept;
};
struct Throwing {
    operator double();
};
struct Explicit {
    explicit operator double() noexcept;
};
static_assert(__is_nothrow_constructible(double, Conversion));
static_assert(__is_constructible(double, Throwing));
static_assert(!__is_nothrow_constructible(double, Throwing));
static_assert(__is_constructible(double, Explicit));
static_assert(!__is_convertible(Explicit, double));
// Direct-initialization also considers the explicit conversion function.
struct Both { explicit operator int() noexcept; operator long(); };
static_assert(__is_constructible(int, Both));
