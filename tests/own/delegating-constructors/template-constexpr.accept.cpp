// XFAIL: ycxx constant evaluation of a delegating constructor (#1110)
template <class T>
struct S {
    T v;
    constexpr S(T x) : v(x) {}
    constexpr S() : S(T(4)) {}
};
static_assert(S<int>().v == 4);
