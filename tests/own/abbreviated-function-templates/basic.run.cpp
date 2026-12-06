// CHECKS: scalar-deduction constrained-parameter parameter-pack mixed-explicit-and-auto
// CHECKS: declaration-matching member-functions member-of-class-template
#include "../coverage-checks.h"
// Abbreviated function templates ([dcl.fct]/22, #286): each placeholder parameter invents a type
// template parameter, appended to the template-head, so the function is a template.
template <class T> concept Small = sizeof(T) <= 4;

int twice(auto x) { return x + x; }
// A type-constraint constrains the invented parameter ([temp.param]/4); the constrained
// overload is more specialized ([temp.func.order]).
int small(Small auto) { return 1; }
int small(auto) { return 2; }
// A placeholder after `...` invents a template parameter pack ([dcl.fct]/23).
int sum(auto... xs) { return (0 + ... + xs); }
int count(const auto&... xs) { return int(sizeof...(xs)); }
// Invented parameters follow the written ones, and can be given explicitly.
template <class T> T first(T t, auto) { return t; }
long widen(auto x) { return x; }
auto same(auto x) -> decltype(x) { return x; }

// Declared, then defined ([dcl.fct]/22).
int later(auto x);
int later(auto x) { return x * 10; }

struct S {
  int f(auto x) const { return int(x) * 3; }
  static int g(auto&& x) { return x; }
  template <class T> T h(T t, auto u) { return t + T(u); }
  int d(auto x, int y = 2) const { return int(x) + y; }
  int out(auto x);
};
int S::out(auto x) { return int(x) - 1; }

template <class C> struct W {
  C c;
  C add(auto x) const { return c + C(x); }
};

// libycxx's std::ignore: a constexpr const assignment from anything.
struct ignore_type {
  constexpr const ignore_type& operator=(const auto&) const noexcept { return *this; }
};
inline constexpr ignore_type ignore;
constexpr bool assigns() {
  ignore = 1;
  ignore = 2.5;
  return true;
}
static_assert(assigns());
static_assert(noexcept(ignore = 1));

using Coverage = ycxx_test::Checks<7>;

int exercise(Coverage& checks) {
  checks.check("scalar-deduction", !(twice(3) != 6 || twice(1.5) != 3));
  checks.check("constrained-parameter", !(small(1) != 1 || small(1.0) != 2));
  checks.check("parameter-pack", !(sum(1, 2, 3) != 6 || sum() != 0 || count(1, 'a', 2.0) != 3));
  checks.check("mixed-explicit-and-auto", !(first(5, "x") != 5 || widen<char>('a') != 97 || same(4) != 4));
  checks.check("declaration-matching", !(later(2) != 20));
  S s;
  checks.check("member-functions", !(s.f(2.0) != 6 || S::g(7) != 7 || s.h(1, 2.0) != 3 || s.d(1) != 3 || s.out(5) != 4));
  W<int> w{4};
  checks.check("member-of-class-template", !(w.add(1.0) != 5));
  ignore = s;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
// EXIT: 0
