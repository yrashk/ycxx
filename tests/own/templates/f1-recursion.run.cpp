// CHECKS: fact-120 fact-479001600-l fact-120-2 fact-720u fact-1 gcd-6 gcd-21-l tri-10 tri-0
// CHECKS: tri-55
#include "../coverage-checks.h"
// ζ f1 (#88): recursive function templates: fact<T> calling itself for several T (fact<char>
// calls fact<int>, since n - 1 promotes), gcd<T>, and tri<N> instantiating tri<N - 1> down to
// tri<0>, which names itself; a constexpr one evaluated in a static_assert ([temp.inst],
// [temp.deduct.call], [dcl.constexpr]).
// EXIT: 0
template<class T>
constexpr T fact(T n) {
  if (n <= 1) return 1;
  return n * fact(n - 1);
}

template<class T>
T gcd(T a, T b) {
  if (b == 0) return a;
  return gcd(b, a % b);
}

template<int N>
int tri() {
  if (N <= 0) return 0;
  return N + tri<(N > 0 ? N - 1 : 0)>();
}

static_assert(fact(5) == 120);
static_assert(fact(10L) == 3628800L);

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  checks.fail_if("fact-120", (fact(5) != 120) ? true : false);
  checks.fail_if("fact-479001600-l", (fact(12L) != 479001600L) ? true : false);
  checks.fail_if("fact-120-2", (fact('\5') != 120) ? true : false);
  checks.fail_if("fact-720u", (fact(6u) != 720u) ? true : false);
  checks.fail_if("fact-1", (fact(0) != 1) ? true : false);
  checks.fail_if("gcd-6", (gcd(48, 18) != 6) ? true : false);
  checks.fail_if("gcd-21-l", (gcd(1071L, 462L) != 21L) ? true : false);
  checks.fail_if("tri-10", (tri<4>() != 10) ? true : false);
  checks.fail_if("tri-0", (tri<0>() != 0) ? true : false);
  checks.fail_if("tri-55", (tri<10>() != 55) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
