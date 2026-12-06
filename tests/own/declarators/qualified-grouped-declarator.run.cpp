// CHECKS: f-result m-c x-value
#include "../coverage-checks.h"
// #1722: a qualified type before a parenthesized declarator, in a parameter and in a member
// declaration, declares as `int (x)` does ([dcl.ambig.res], [class.mem]). GCC 16.2 and Clang 23.1.5
// accept this program; libycxx's cmath_special.hpp writes `const N::B (&src)[K]`. Each member form
// is followed by another kind of member (AGENTS.md, the item splitter).
namespace N {
struct S { int v = 0; S() {} S(int i) : v(i) {} };
template <class> using V = int;
struct B { int v; };
inline constexpr B tab[3] = {{1}, {2}, {3}};
}

// Parameters: a qualified type before a parenthesized declarator.
int f(N::B (&s)[3]) { return s[2].v; }
int g(const N::B (&s)[3], N::S (x)) { return s[0].v + x.v; }
template <int K> constexpr int h(const N::B (&s)[K]) { return K + s[K - 1].v; }
static_assert(h(N::tab) == 6);
int fp(N::S (*p)(int), int i) { return p(i).v; }
N::S make(int i) { return N::S(i); }
// A parameter of function type N::S(int), adjusted to a pointer ([dcl.fct]).
int ft(N::S (int)) { return 0; }
static_assert(__is_same(decltype(ft), int(N::S (*)(int))));

// Members: each followed by another kind of member.
struct M {
  N::S(a);
  N::V<int>(b);
  N::V<int>(c) = 3;
  int d;
  N::S(e), (k);
  N::S(m)[2];
  // `N::S(n) {4};` waits on #2122: a grouped declarator before a brace initializer.
  N::V<int>(n) = 4;
  void f();
  N::S(o);
  static int s;
  N::S(p);
  using T = int;
  N::S(q);
  struct Inner { N::S(r); } in;
  N::S(t);
  M() {}
  N::S(u);
  template <class X> void tm(X) {}
  N::S(w);
  N::S (fn)(int);
  N::S(x);
};
N::S M::fn(int i) { return N::S(i); }

// Each member is the class's own: the item splitter must not take `N::S(r)` for a declaration of
// N::S's constructor, which made completing N::S analyse Outer while Outer was analysed.
struct Outer { N::S(r); } outer;
struct Next { N::S(y); N::V<int>(z); };

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  N::B a[3] = {{1}, {2}, {7}};
  checks.fail_if("f-result", (f(a) != 7 || g(a, N::S(4)) != 5 || fp(make, 9) != 9) ? true : false);
  int x = 0;
  struct L { N::S(y); N::V<int>(z); };
  L l;
  l.z = 0;
  M m;
  checks.fail_if("m-c", (m.c != 3 || m.n != 4 || m.a.v != 0 || m.fn(6).v != 6) ? true : false);
  Next next;
  const int final_status = x + l.z + l.y.v + outer.r.v + next.y.v;
  checks.check("x-value", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
