// CHECKS: a-chosen c-assign
#include "../../coverage-checks.h"
// #297: a pack-index-specifier whose index is a value-dependent expression other than a lone
// template parameter, in a declaration's type ([dcl.type.pack.index], [temp.dep.constexpr]):
// `Ts...[J::value]` and `Ts...[idx<J>]` in a return type, a default template argument and a
// noexcept-specifier. libycxx's `variant` converting constructor and assignment have these forms
// (`ycxx/core/variant.hpp`). ycxx reported "'template' is not supported yet" for each.
template <class A, class B> struct pair_of { using first = A; using second = B; };
template <unsigned long N> struct ic { static constexpr unsigned long value = N; };
template <class... T> struct list {};
template <class T> constexpr unsigned long idx = sizeof(T) == 1 ? 0 : 1;
template <bool B, class T = void> struct enable_if {};
template <class T> struct enable_if<true, T> { using type = T; };
// A class trait, as libycxx's `std::is_constructible`: a dependent `__is_constructible` directly in
// the default template argument is #2616.
template <bool B> struct bool_c { static constexpr bool value = B; };
template <class T, class U> struct accepts : bool_c<__is_constructible(T, U)> {};

// A namespace-scope function template: the index names a member of another parameter.
template <class J, class... Ts> pair_of<Ts...[J::value], J> by_member(J, list<Ts...>) { return {}; }
// ... or a variable template specialization.
template <class J, class... Ts> pair_of<Ts...[idx<J>], J> by_variable(J, list<Ts...>) { return {}; }

template <class... Ts> struct Var {
  int chosen = -1;
  Var() = default;
  // A default template argument, as `variant(T&&)`'s.
  template <class U, class J = ic<sizeof(U) == 1 ? 0 : 1>,
            class = typename enable_if<accepts<Ts...[J::value], U>::value>::type>
  Var(U&&) : chosen(int(J::value)) {}
  // A return type, by the member template's own parameter.
  template <class J> static pair_of<Ts...[J::value], int> pick() { return {}; }
  // A noexcept-specifier, as `variant::operator=(T&&)`'s.
  template <class U, class J = ic<0>>
  int assign(U&&) noexcept(__is_nothrow_assignable(Ts...[J::value]&, U)) { return int(J::value); }
};

struct Throwing {
  Throwing() = default;
  Throwing& operator=(int) { return *this; }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  static_assert(__is_same(decltype(by_member(ic<1>{}, list<char, long>{}))::first, long));
  static_assert(__is_same(decltype(by_member(ic<0>{}, list<char, long>{}))::first, char));
  static_assert(__is_same(decltype(by_variable('a', list<short, int>{}))::first, short));
  static_assert(__is_same(decltype(by_variable(1.0, list<short, int>{}))::first, int));
  static_assert(__is_same(decltype(Var<int, char>::pick<ic<1>>())::first, char));
  Var<char, long> a('x');
  Var<char, long> b(7L);
  checks.fail_if("a-chosen", (a.chosen != 0 || b.chosen != 1) ? true : false);
  Var<int, Throwing> c;
  static_assert(noexcept(c.assign(1)));
  static_assert(!noexcept(c.assign<int, ic<1>>(1)));
  checks.fail_if("c-assign", (c.assign(1) != 0) ? true : false);
  (void)by_member(ic<1>{}, list<char, long>{});
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
