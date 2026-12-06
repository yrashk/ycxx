// CHECKS: f-result-3 f-result-30 g-result-9 g-result-0 h-result-7 h-result-0 g-dmi-18 g-dmi-5
// CHECKS: box-fn-0 box-fn-11 auto-fn static-fn ref-cap-fn gv-3 gv-30
#include "../coverage-checks.h"
// EXIT: 0
// #1596: [dcl.init.general], [temp.variadic]:
// Runtime verification of pack expansions in declaration parenthesized initializers.

struct V {
  int a, b;
  constexpr V() : a(10), b(20) {}
  constexpr V(int x, int y) : a(x), b(y) {}
};

struct Agg {
  int a, b;
};

struct AggDmi {
  int a = 7, b = 11;
};

template <class T = int, class U = int>
struct Box {
  T first{};
  U second{};
  constexpr Box() = default;
  constexpr Box(T x, U y) : first(x), second(y) {}
};

template <class... A>
int f(A... args) {
  V v(args...);
  return v.a + v.b;
}

template <class... A>
int g(A... args) {
  Agg a(args...);
  return a.a + a.b;
}

template <class... A>
int g_dmi(A... args) {
  AggDmi a(args...);
  return a.a + a.b;
}

template <class... A>
int h(A... args) {
  int x(args...);
  return x;
}

template <class... A>
int box_fn(A... args) {
  Box b(args...);
  return b.first + b.second;
}

template <class... A>
int auto_fn(A... args) {
  auto x(args...);
  return x;
}

template <class... A>
int static_fn(A... args) {
  static V v(args...);
  return v.a + v.b;
}

template <class... A>
int ref_cap_fn(A&... args) {
  auto lam = [&r(args...)]() { return r; };
  return lam();
}

template <int... Ns>
constexpr V gv((Ns + 0)...);

using Coverage = ycxx_test::Checks<15>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result-3", (f(1, 2) != 3) ? true : false);
  checks.fail_if("f-result-30", (f() != 30) ? true : false);
  checks.fail_if("g-result-9", (g(4, 5) != 9) ? true : false);
  checks.fail_if("g-result-0", (g() != 0) ? true : false);
  checks.fail_if("h-result-7", (h(7) != 7) ? true : false);
  checks.fail_if("h-result-0", (h() != 0) ? true : false);
  checks.fail_if("g-dmi-18", (g_dmi() != 18) ? true : false);
  checks.fail_if("g-dmi-5", (g_dmi(2, 3) != 5) ? true : false);
  checks.fail_if("box-fn-0", (box_fn() != 0) ? true : false);
  checks.fail_if("box-fn-11", (box_fn(3, 8) != 11) ? true : false);
  checks.fail_if("auto-fn", (auto_fn(12) != 12) ? true : false);
  checks.fail_if("static-fn", (static_fn(5, 6) != 11) ? true : false);
  int k = 15;
  checks.fail_if("ref-cap-fn", (ref_cap_fn(k) != 15) ? true : false);
  checks.fail_if("gv-3", (gv<1, 2>.a + gv<1, 2>.b != 3) ? true : false);
  checks.fail_if("gv-30", (gv<>.a + gv<>.b != 30) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
