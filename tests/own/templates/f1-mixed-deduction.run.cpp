// CHECKS: scale-297-l scale-2 scale-6 count-eq-3 count-eq-2 pick-4 pick-y
#include "../coverage-checks.h"
// ζ f1 (#88): a function parameter whose type has no template parameter takes part in no
// deduction and accepts implicit conversions; a template parameter that appears in several
// function parameters is deduced from each, consistently ([temp.deduct.call],
// [temp.arg.explicit]).
// EXIT: 0
template<class T>
T scale(T x, int k) { return x * k; }

template<class T>
int count_eq(const T* a, int n, T v) {
  int c = 0;
  for (int i = 0; i < n; ++i)
    if (a[i] == v) ++c;
  return c;
}

template<class T>
T pick(bool first, T a, T b) {
  if (first) return a;
  return b;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("scale-297-l", (scale(3L, 'c') != 297L) ? true : false);
  checks.fail_if("scale-2", (scale(2, true) != 2) ? true : false);
  checks.fail_if("scale-6", (scale('\2', 3L) != 6) ? true : false);
  int xs[5] = {1, 2, 1, 3, 1};
  checks.fail_if("count-eq-3", (count_eq(xs, 5L, 1) != 3) ? true : false);
  char cs[3] = {'a', 'b', 'a'};
  checks.fail_if("count-eq-2", (count_eq(cs, '\3', 'a') != 2) ? true : false);
  checks.fail_if("pick-4", (pick(1, 4, 5) != 4) ? true : false);
  checks.fail_if("pick-y", (pick(0, 'x', 'y') != 'y') ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
