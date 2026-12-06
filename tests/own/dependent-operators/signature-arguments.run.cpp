// CHECKS: decltype-a inc decltype-ratio decltype twice
#include "../coverage-checks.h"
// #1748: a value-dependent expression other than a lone parameter as a template argument in a
// function template's signature. Deduction forms the expression again from the deduced arguments
// and evaluates it ([temp.deduct.general]/7); an invalid or non-constant result removes the
// candidate ([temp.deduct.general]/8). The forms are the ones std::constant_wrapper's operators
// use ([const.wrap.class]).
// EXIT: 0
template <int V> struct ci { static constexpr int value = V; };
// As libycxx's constant_wrapper declares it (GCC 16 gives the default the expression's own
// `decltype`, which removing cv undoes).
template <class T> struct uncv { using type = T; };
template <class T> struct uncv<const T> { using type = T; };
template <auto X, class = typename uncv<decltype(X)>::type> struct cw { static constexpr auto value = X; };

// The reductions on #1748.
template <class T> ci<T::value> a(T) { return {}; }
template <class T> auto b(T) -> ci<(+T::value)> { return {}; }
template <int N> ci<N + 1> c() { return {}; }

struct C { static constexpr int value = 3; };
struct D { static constexpr long value = 4; };
struct P { static constexpr const int* value = &C::value; };
struct Base {};
struct Z : Base { static constexpr int value = 0; };

static_assert(decltype(a(C{}))::value + decltype(b(C{}))::value + decltype(c<2>())::value == 9);

// Each operator, with a placeholder parameter whose type is the expression's.
template <class T> constexpr auto neg(T) -> cw<(-T::value)> { return {}; }
template <class T> constexpr auto lnot(T) -> cw<(!T::value)> { return {}; }
template <class T> constexpr auto compl_(T) -> cw<(~T::value)> { return {}; }
template <class T> constexpr auto addr(T) -> cw<(&T::value)> { return {}; }
template <class T> constexpr auto deref(T) -> cw<(*T::value)> { return {}; }
template <class L, class R> constexpr auto add(L, R) -> cw<(L::value + R::value)> { return {}; }
template <class L, class R> constexpr auto shl(L, R) -> cw<(L::value << R::value)> { return {}; }
template <class L, class R> constexpr auto less(L, R) -> cw<(L::value < R::value)> { return {}; }
template <class L, class R> constexpr auto both(L, R) -> cw<(L::value && R::value)> { return {}; }
template <class L, class R> constexpr auto either(L, R) -> cw<(L::value || R::value)> { return {}; }
template <int N> constexpr auto linear() -> cw<N * 2 + 1> { return {}; }

static_assert(__is_same(decltype(neg(C{})), cw<-3>));
static_assert(__is_same(decltype(lnot(Z{})), cw<true>));
static_assert(__is_same(decltype(compl_(C{})), cw<~3>));
static_assert(decltype(addr(C{}))::value == &C::value);
static_assert(__is_same(decltype(deref(P{})), cw<3>));
static_assert(__is_same(decltype(add(C{}, D{})), cw<7L>));
static_assert(__is_same(decltype(decltype(add(C{}, D{}))::value), const long));
static_assert(__is_same(decltype(shl(C{}, C{})), cw<24>));
static_assert(__is_same(decltype(less(C{}, D{})), cw<true>));
static_assert(__is_same(decltype(both(C{}, Z{})), cw<false>));
static_assert(__is_same(decltype(either(C{}, Z{})), cw<true>));
static_assert(__is_same(decltype(linear<5>()), cw<11>));

// A hidden friend found by argument-dependent lookup, as constant_wrapper's operators are.
struct ops {
  template <class T> friend constexpr auto operator+(T) noexcept -> cw<(+T::value)> { return {}; }
  template <class L, class R> friend constexpr auto operator-(L, R) noexcept -> cw<(L::value - R::value)> {
    return {};
  }
};
struct k : ops { static constexpr int value = 3; };
struct j : ops { static constexpr int value = 10; };
static_assert(__is_same(decltype(+k{}), cw<3>));
static_assert(__is_same(decltype(j{} - k{}), cw<7>));

// A member template of a class template: the class's arguments are substituted first, and the
// expression waits for the member's ([temp.inst]/11).
template <class U> struct outer {
  template <class T> static constexpr auto sum(T) -> ci<(T::value + U::value)> { return {}; }
};
static_assert(decltype(outer<D>::sum(C{}))::value == 7);

// A redeclaration: the same expression after renaming the parameters ([temp.over.link]/5).
template <class T> constexpr auto twice(T) -> ci<(T::value * 2)>;
template <class U> constexpr auto twice(U) -> ci<(U::value * 2)> { return {}; }
static_assert(decltype(twice(C{}))::value == 6);

// Substitution failure removes the candidate: `++` of a const object, and division by zero.
template <class T> constexpr auto inc(T) -> cw<(++T::value)> { return {}; }
template <class T> constexpr int inc(const T&, long = 0) { return 7; }
template <class T> constexpr auto ratio(T) -> cw<(12 / T::value)> { return {}; }
constexpr int ratio(const Base&) { return 9; }  // a worse conversion than the template's

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("decltype-a", (decltype(a(C{}))::value != 3 || decltype(c<2>())::value != 3) ? true : false);
  checks.fail_if("inc", (inc(C{}) != 7 || ratio(Z{}) != 9) ? true : false);
  checks.fail_if("decltype-ratio", (decltype(ratio(C{}))::value != 4) ? true : false);
  checks.fail_if("decltype", (decltype(+k{})::value != 3 || (j{} - k{}).value != 7) ? true : false);
  checks.fail_if("twice", (twice(D{}).value != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
