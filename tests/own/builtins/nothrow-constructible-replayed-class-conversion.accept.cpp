// [meta.unary.prop]: the trait in a class template base, after pack replay.
struct Conversion {
    operator double() noexcept;
};
struct Throwing {
    operator double();
};

template<bool B>
struct Verdict { static constexpr bool value = B; };

template<class... Sources>
struct Derived : Verdict<__is_nothrow_constructible(double, Sources...)> {};

static_assert(Derived<Conversion>::value);
static_assert(!Derived<Throwing>::value);
