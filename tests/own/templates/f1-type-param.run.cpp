// CHECKS: larger-7 larger-negative-2 larger-z larger-100000-l larger-true clamp-to-10 clamp-to-0
// CHECKS: clamp-to-f clamp-to-4 same-3u same-x
#include "../coverage-checks.h"
// ζ f1 (#88): function templates at namespace scope with one type parameter, declared with
// `class` and with `typename`, deduced from a call and used with int, char, long and bool
// ([temp.pre], [temp.param], [temp.deduct.call]).
// EXIT: 0
template<class T>
T larger(T a, T b) {
  if (a < b) return b;
  return a;
}

template<typename T>
T clamp_to(T v, T lo, T hi) {
  T m = larger(lo, v);
  if (hi < m) return hi;
  return m;
}

template<class T>
bool same(T a, T b) { return a == b; }

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  checks.fail_if("larger-7", (larger(3, 7) != 7) ? true : false);
  checks.fail_if("larger-negative-2", (larger(-2, -9) != -2) ? true : false);
  checks.fail_if("larger-z", (larger('a', 'z') != 'z') ? true : false);
  checks.fail_if("larger-100000-l", (larger(100000L, 99999L) != 100000L) ? true : false);
  checks.fail_if("larger-true", (larger(false, true) != true) ? true : false);
  checks.fail_if("clamp-to-10", (clamp_to(15, 0, 10) != 10) ? true : false);
  checks.fail_if("clamp-to-0", (clamp_to(-5, 0, 10) != 0) ? true : false);
  checks.fail_if("clamp-to-f", (clamp_to('m', 'a', 'f') != 'f') ? true : false);
  checks.fail_if("clamp-to-4", (clamp_to(4, 0, 10) != 4) ? true : false);
  checks.fail_if("same-3u", (!same(3u, 3u)) ? true : false);
  checks.fail_if("same-x", (same('x', 'y')) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
