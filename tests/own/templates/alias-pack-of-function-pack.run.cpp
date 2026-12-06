// CHECKS: deduced explicit-only
#include "../coverage-checks.h"
// #2518: an alias template whose pack takes a function template's pack, as in
// `std::format_string<Args...>`, expands its pattern over that pack's elements
// ([temp.alias]/2, [temp.variadic]/5): the class gets one argument for each, none for an empty
// pack, never a nested pack.
// EXIT: 0
template <class C, class... A> struct fs {
  static constexpr int n = sizeof...(A);
  consteval fs(const C*) {}
};
template <class T> struct ti { using type = T; };
template <class T> using ti_t = typename ti<T>::type;
template <class... A> using format_string = fs<char, ti_t<A>...>;
template <class... A> using with_int = fs<char, int, ti_t<A>..., long>;

template <class... A> constexpr int deduced(format_string<A...> s, A&&...) { return decltype(s)::n; }
template <class... A> constexpr int explicit_only(format_string<A...> s) { return decltype(s)::n; }
template <class... A> constexpr int mixed(with_int<A...> s, A&&...) { return decltype(s)::n; }
template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;
template <class... A> constexpr bool same_type() { return same<format_string<A...>, fs<char, A...>>; }

static_assert(deduced("") == 0);
static_assert(deduced("", 1) == 1);
static_assert(deduced("", 1, 2) == 2);
static_assert(deduced("", 1, 'c', 3.0) == 3);
static_assert(explicit_only<>("") == 0);
static_assert(explicit_only<int, int>("") == 2);
static_assert(mixed("") == 2);
static_assert(mixed("", 1, 2) == 4);
static_assert(same_type<int, char>());
static_assert(same_type<>());

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("deduced", bool(deduced("", 1, 2) == 2));
  checks.check("explicit-only", bool(explicit_only<>("") == 0));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
