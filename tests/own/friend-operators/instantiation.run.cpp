// CHECKS: inv-later set-3u inv-negative-6 set-13 inc b-value
#include "../coverage-checks.h"
// #1178: dependent operands find hidden friends at instantiation ([temp.dep.candidate]).
// EXIT: 0
template <class T> constexpr T inv(T x) { return ~x; }
template <class T> constexpr T& set(T& x, T y) { return x |= y; }
template <class T> constexpr T& inc(T& x) { return ++x; }
template <class T, class U> concept can_or = requires(T& t, U u) { t |= u; };
struct Later {
  enum E : unsigned { a = 1, b = 2 };
  friend constexpr E operator~(E x) { return E(~unsigned(x) & 3u); }
  friend constexpr E& operator|=(E& x, E y) { return x = E(unsigned(x) | unsigned(y)); }
};
template <class T> struct Box {
  T v;
  friend constexpr Box operator~(const Box& b) { return {T(~b.v)}; }
  friend constexpr Box& operator|=(Box& b, const Box& o) { b.v |= o.v; return b; }
  friend constexpr Box& operator++(Box& b) { ++b.v; return b; }
  template <class U> friend constexpr Box& operator+=(Box& b, U u) { b.v += u; return b; }
};
static_assert(can_or<Later::E, Later::E> && !can_or<Later::E, int> && !can_or<Later, int>);
using Coverage = ycxx_test::Checks<6>;

constexpr int run(Coverage* checks = nullptr) {
  if (Coverage::fail_if(checks, "inv-later", bool(inv(Later::a) != Later::b)) && !checks) return 1;
  Later::E e = Later::a;
  if (Coverage::fail_if(checks, "set-3u", bool(set(e, Later::b) != 3u)) && !checks) return 2;
  Box<int> b{5};
  if (Coverage::fail_if(checks, "inv-negative-6", bool(inv(b).v != -6)) && !checks) return 3;
  if (Coverage::fail_if(checks, "set-13", bool(set(b, Box<int>{8}).v != 13)) && !checks) return 4;
  if (Coverage::fail_if(checks, "inc", bool(inc(b).v != 14)) && !checks) return 5;
  if (Coverage::fail_if(checks, "b-value", bool((b += 2).v != 16)) && !checks) return 6;
  return 0;
}
static_assert(run() == 0);
int main() {
  Coverage checks;
  const int status = run(&checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
