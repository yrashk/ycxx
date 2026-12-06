// CHECKS: v-v b-v direct-p copied-p takes direct t-u t-hello
#include "../coverage-checks.h"
// #1724 item 4: in direct-initialization a constructor's argument converts through a user-defined
// conversion, a conversion function of the argument's class included ([over.match.ctor],
// [over.best.ics]/4). The copy constructor takes `view(s)` through `s.operator view()`, as libycxx's
// `basic_string_view<C, T>(str)` does; copy-initialization of a class template specialization uses
// the conversion function when no converting constructor initializes it ([over.match.copy]).
// EXIT: 0
template <class T>
struct type_identity {
  using type = T;
};
template <class T>
using type_identity_t = typename type_identity<T>::type;

// The class template shape: view<C>, a source with `operator view<C>()`, and an `==` whose second
// operand is non-deduced, as libycxx's basic_string_view and basic_string have.
template <class C>
struct view {
  const C* p;
  constexpr view() : p(nullptr) {}
  constexpr view(const view&) = default;
  constexpr view(const C* s) : p(s) {}
  template <class It>
    requires(sizeof(It) == 0)
  constexpr view(It, It) : p(nullptr) {}
};
template <class C>
constexpr bool operator==(view<C> a, type_identity_t<view<C>> b) {
  return a.p == b.p;
}
template <class C>
struct text {
  const C* p;
  constexpr operator view<C>() const noexcept { return view<C>(p); }
};
template <class C>
constexpr bool operator==(const text<C>& a, const text<C>& b) {
  return view<C>(a) == view<C>(b);
}
template <class C>
constexpr bool operator==(const text<C>& a, const C* b) {
  return view<C>(a) == view<C>(b);
}

// Plain classes.
struct V {
  int v;
  V(const V&) = default;
  explicit V(int x) : v(x) {}
};
struct S {
  int v;
  operator V() const { return V(v); }
};
struct I {
  operator int() const { return 2; }
};
struct B {
  int v;
  B(int x) : v(x) {}
};

const char hello[] = "hello";
const char other[] = "other";

bool takes(const view<char>& v) { return v.p == hello; }

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  S s{4};
  V v(s);
  checks.fail_if("v-v", (v.v != 4) ? true : false);
  I i;
  B b(i);
  checks.fail_if("b-v", (b.v != 2) ? true : false);
  text<char> t{hello};
  view<char> direct(t);
  checks.fail_if("direct-p", (direct.p != hello) ? true : false);
  view<char> copied = t;
  checks.fail_if("copied-p", (copied.p != hello) ? true : false);
  checks.fail_if("takes", (!takes(t)) ? true : false);
  checks.fail_if("direct", (!(direct == t)) ? true : false);
  text<char> u{hello}, w{other};
  checks.fail_if("t-u", (!(t == u) || t == w) ? true : false);
  checks.fail_if("t-hello", (!(t == hello) || t == other) ? true : false);
  static_assert(text<char>{hello} == text<char>{hello});
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
