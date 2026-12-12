// #1707: the aggregate deduction candidate ([over.match.class.deduct]/1) of a class template
// without deduction-guides whose definition is an aggregate: braced and parenthesized
// initializers, brace elision into non-dependent subaggregates and arrays, string literals for
// array elements, designated initializers, a trailing pack of bases (the overload-set idiom), a
// pack already deduced from an earlier element, and its interactions with the copy deduction
// candidate, default template arguments, class constraints and function templates.
template <class A, class B> struct same { static constexpr bool value = false; };
template <class A> struct same<A, A> { static constexpr bool value = true; };

template <class T> struct Agg { T v; };
template <class T, class U> struct Two { T a; U b; };
template <class T> struct Arr { T a[2]; };
template <class T> struct S { T x; T y; };
template <class T> struct Nested { S<int> s; T t; };
template <class T, unsigned N> struct H { T array[N]; };
template <class T, unsigned N> struct I { volatile T array[N]; };
struct Base { int b; };
template <class T> struct Derived : Base { T t; };
template <class T> struct Dmi { T v; int k = 3; };
template <class T, class U = int> struct Def { T t; U u; };
template <class T> union Un { T a; int b; };
template <class T> concept integral_like = same<T, int>::value || same<T, long>::value;
template <integral_like T> struct Int { T v; };
template <class T> concept deducible = requires(T t) { Int{t}; };

template <class... Ts> struct overloaded : Ts... { using Ts::operator()...; };
template <class... T> struct Types {};
template <class... T> struct F : Types<T...>, T... {};
template <class... T> struct G : T..., Types<T...> {};
struct X { int x = 1; };
struct Y { int y = 2; };

int twice(int x) { return 2 * x; }

template <class T> int in_template(T t) {
    auto o = overloaded{[](int) { return 1; }, [](double) { return 2; }};
    Agg a{t};
    static_assert(same<decltype(a), Agg<T>>::value);
    if constexpr (sizeof(T) == 1) {
        Agg discarded{t, t};
    }
    return o(t) + int(a.v);
}

int main() {
    Agg a{4};
    static_assert(same<decltype(a), Agg<int>>::value);
    Agg paren(5L);
    static_assert(same<decltype(paren), Agg<long>>::value);
    Agg copy_list = {'c'};
    static_assert(same<decltype(copy_list), Agg<char>>::value);
    Agg copied{a};  // the copy deduction candidate is better
    static_assert(same<decltype(copied), Agg<int>>::value);
    auto cast = Agg(2.5);
    static_assert(same<decltype(cast), Agg<double>>::value);
    auto* fresh = new Agg{6u};
    static_assert(same<decltype(fresh), Agg<unsigned>*>::value);
    Agg pointer{&twice};
    static_assert(same<decltype(pointer), Agg<int (*)(int)>>::value);
    Agg text = {"abc"};
    static_assert(same<decltype(text), Agg<const char*>>::value);
    Agg designated{.v = 7};
    static_assert(same<decltype(designated), Agg<int>>::value);

    Two two{1, 2.5};
    static_assert(same<decltype(two), Two<int, double>>::value);
    Two two_paren(1, 'x');
    static_assert(same<decltype(two_paren), Two<int, char>>::value);
    Arr arr{1, 2};  // brace elision into an array with a non-dependent bound
    static_assert(same<decltype(arr), Arr<int>>::value);
    Nested nested{1, 2, 3};  // brace elision into a non-dependent subaggregate
    static_assert(same<decltype(nested), Nested<int>>::value);
    Nested nested_braced{{1, 2}, 3L};
    static_assert(same<decltype(nested_braced), Nested<long>>::value);
    H h = {"abc"};
    static_assert(same<decltype(h), H<char, 4>>::value);
    I i = {"de"};
    static_assert(same<decltype(i), I<char, 3>>::value);
    Derived derived{{1}, 2.5};
    static_assert(same<decltype(derived), Derived<double>>::value);
    Derived derived_elided{1, 2.5f};
    static_assert(same<decltype(derived_elided), Derived<float>>::value);
    Dmi dmi{1.5f};
    static_assert(same<decltype(dmi), Dmi<float>>::value);
    Def def{1.5};
    static_assert(same<decltype(def), Def<double, int>>::value);
    Def def_both{1.5, 'c'};
    static_assert(same<decltype(def_both), Def<double, char>>::value);
    Un un{1.5};
    static_assert(same<decltype(un), Un<double>>::value);
    Int constrained{1L};
    static_assert(same<decltype(constrained), Int<long>>::value);
    static_assert(deducible<int> && !deducible<double>);

    auto o = overloaded{[](int) { return 10; }, [](double) { return 20; }, [](const char*) { return 30; }};
    static_assert(sizeof(o) >= 1);
    F f_list{Types<X, Y>{}, {}, {}};
    static_assert(same<decltype(f_list), F<X, Y>>::value);
    F f_short{Types<X, Y>{}, {}};  // the pack's length comes from Types<X, Y>
    static_assert(same<decltype(f_short), F<X, Y>>::value);
    F f_typed{Types<X, Y>{}, X{}, Y{}};
    static_assert(same<decltype(f_typed), F<X, Y>>::value);
    F f_none{Types<X>{}};
    static_assert(same<decltype(f_none), F<X>>::value);
    G g_empty{Types<>{}};  // a pack that is not trailing corresponds to no initializer
    static_assert(same<decltype(g_empty), G<>>::value);

    int result = 0;
    if (a.v != 4 || paren.v != 5 || copy_list.v != 'c' || copied.v != 4 || cast.v != 2.5) result |= 1;
    if (fresh->v != 6 || pointer.v(3) != 6 || text.v[1] != 'b' || designated.v != 7) result |= 2;
    if (two.b != 2.5 || two_paren.b != 'x' || arr.a[1] != 2 || nested.s.y != 2 || nested.t != 3) result |= 4;
    if (nested_braced.s.x != 1 || h.array[2] != 'c' || h.array[3] != 0 || i.array[1] != 'e') result |= 8;
    if (derived.b != 1 || derived.t != 2.5 || derived_elided.b != 1 || dmi.k != 3 || def.u != 0) result |= 16;
    if (def_both.u != 'c' || un.a != 1.5 || constrained.v != 1) result |= 32;
    if (o(1) != 10 || o(1.0) != 20 || o("") != 30) result |= 64;
    if (f_short.x != 1 || f_short.y != 2 || f_typed.y != 2 || f_none.x != 1) result |= 128;
    if (in_template(5) != 6 || in_template(2.0) != 4) result |= 256;
    delete fresh;
    return result;
}
