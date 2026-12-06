// CHECKS: literals matrix c-check
#include "../../coverage-checks.h"
// [dcl.constexpr], [expr.const], [dcl.init.aggr]: a block-scope constexpr array of scalars has a
// constant initializer and is usable in later constant expressions of its function, including
// passed by reference or pointer and from a pack expansion in a template (#1860).
// EXIT: 0
constexpr int k(int x) { return x; }
template <class T> consteval int kind() { return int(sizeof(T)); }
template <unsigned N> constexpr int sum(const int (&a)[N]) {
  int s = 0;
  for (unsigned i = 0; i < N; ++i) s += a[i];
  return s;
}
constexpr int both(const int* a) { return a[0] + a[1]; }

int literals() { constexpr int ks[] = {4, 1}; return ks[0] + ks[1]; }
int calls() { constexpr int ks[] = {k(4), 1}; static_assert(ks[0] == 4 && ks[1] == 1); return ks[0]; }
int padded() { constexpr int ks[3] = {k(4)}; static_assert(ks[2] == 0); return ks[0] + ks[1] + ks[2]; }
int by_reference() { constexpr int ks[] = {1, 2}; static_assert(sum(ks) == 3 && both(ks) == 3); return sum(ks); }
int matrix() { constexpr int m[2][2] = {{1, 2}, {3}}; static_assert(m[0][1] == 2 && m[1][1] == 0); return m[1][0]; }
int indexed(int i) { constexpr long ks[] = {10, 20, 30}; return int(ks[i]); }
int statics() { static constexpr int ks[] = {k(4), 1}; static_assert(ks[0] == 4); return ks[0]; }
constexpr int in_constexpr() { constexpr int ks[] = {k(4), 1}; return ks[0] + ks[1]; }
static_assert(in_constexpr() == 5);

// The libycxx format_base.hpp shape: a constexpr array of a pack's kinds, checked by a static
// assertion in a member template that is never instantiated, and in one that is.
enum class K : unsigned char { a, b, c };
template <class T> consteval K kind_of() { return sizeof(T) == 1 ? K::a : sizeof(T) == 2 ? K::b : K::c; }
template <unsigned N> consteval bool unique(const K (&ks)[N]) {
  for (unsigned i = 0; i != N; ++i)
    for (unsigned j = i + 1; j != N; ++j)
      if (ks[i] == ks[j]) return false;
  return true;
}
template <class C> struct Context {
  template <class... Ts> constexpr int check() {
    constexpr K kinds[] = {kind_of<Ts>()...};
    static_assert(unique(kinds), "kinds must be unique");
    return int(sizeof...(Ts));
  }
  template <class... Ts> constexpr void unused() {
    constexpr K kinds[] = {kind_of<Ts>()...};
    static_assert(unique(kinds));
  }
};
template <class... Ts> int pack() {
  constexpr int ks[] = {kind<Ts>()...};
  return ks[0];
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Context<char> c;
  checks.fail_if("literals", (literals() != 5 || calls() != 4 || padded() != 4 || by_reference() != 3) ? true : false);
  checks.fail_if("matrix", (matrix() != 3 || indexed(2) != 30 || statics() != 4) ? true : false);
  checks.fail_if("c-check", (c.check<char, short, int>() != 3 || pack<int, char>() != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
