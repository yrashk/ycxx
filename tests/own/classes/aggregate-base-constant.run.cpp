// CHECKS: plain check-0 check-0-2 check-0-3
#include "../coverage-checks.h"
// [dcl.init.aggr]/2: a constant of an aggregate class with bases holds the direct bases in
// declaration order, then the members. Static storage receives each at its own offset. The
// empty-base form is a niebloid: an inline constexpr function object deriving from its callable.
struct Fn {
  int operator()(int x) const { return x + 1; }
};

template<class F, int K>
struct Algo;
template<class F>
struct Algo<F, 1> : F {
  using F::operator();
};

struct Derived : Fn {
  using Fn::operator();
};

inline constexpr Fn plain{};
inline constexpr Derived derived{};
inline constexpr Algo<Fn, 1> algo{};

struct A {
  int a;
  short pad;
};
struct B {
  unsigned char b;
};
struct Both : A, B {
  long long c;
  int d[2];
};

inline constexpr Both both{{1, 2}, {3}, 4, {5, 6}};
constexpr Both local_both{{7, 8}, {9}, 10, {11, 12}};
Both mutable_both{{13, 14}, {15}, 16, {17, 18}};

int check(const Both& x, int first) {
  if (x.a != first || x.pad != first + 1 || x.b != first + 2 || x.c != first + 3) return 1;
  if (x.d[0] != first + 4 || x.d[1] != first + 5) return 2;
  return 0;
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("plain", (plain(1) != 2 || derived(2) != 3 || algo(3) != 4) ? true : false);
  checks.fail_if("check-0", (check(both, 1) != 0) ? true : false);
  checks.fail_if("check-0-2", (check(local_both, 7) != 0) ? true : false);
  checks.fail_if("check-0-3", (check(mutable_both, 13) != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
