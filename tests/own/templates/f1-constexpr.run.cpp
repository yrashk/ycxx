// CHECKS: buf-8 k-value times square sum-to
#include "../coverage-checks.h"
// ζ f1 (#88): constexpr function templates evaluated in constant expressions: a static_assert,
// an array bound, a non-type template argument of another template, a constexpr variable
// ([dcl.constexpr], [expr.const], [temp.arg.nontype], [temp.inst]).
// EXIT: 0
template<class T>
constexpr T square(T x) { return x * x; }

template<class T, int N>
constexpr T sum_to(T start) {
  T s = 0;
  for (int i = 0; i < N; ++i) s += start + i;
  return s;
}

template<int N>
constexpr int times(int x) { return x * N; }

static_assert(square(7) == 49);
static_assert(square('\3') == 9);
static_assert(sum_to<long, 4>(1L) == 10L);
static_assert(times<square(3)>(2) == 18);

constexpr int k = square(4);

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  int buf[square(3)];
  for (int i = 0; i < square(3); ++i) buf[i] = i;
  checks.fail_if("buf-8", (buf[8] != 8) ? true : false);
  checks.fail_if("k-value", (k != 16) ? true : false);
  checks.fail_if("times", (times<k>(1) != 16) ? true : false);
  int n = 5;
  checks.fail_if("square", (square(n) != 25) ? true : false);
  checks.fail_if("sum-to", (sum_to<int, square(2)>(n) != 26) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
