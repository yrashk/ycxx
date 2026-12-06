// CHECKS: a-value-b a-value-b-2 a-value-c a-value-c-2 a-value-nonnull nullptr-nonnull
// CHECKS: n-value-null n-value-0 n-value a-value a-value-2 live total n-value-a
#include "../coverage-checks.h"
// ι (#313): function pointers compare equal exactly when they point to the same function, compare
// with the null pointer, and convert to bool ([expr.eq], [conv.bool], [over.over]).
// EXIT: 0
int f(int) { return 1; }
int f(long) { return 2; }
int g(int) { return 3; }

using Coverage = ycxx_test::Checks<14>;

static int exercise(Coverage& checks) {
  int (*a)(int) = f;
  int (*b)(int) = &f;
  int (*c)(int) = g;
  int (*n)(int) = nullptr;
  checks.fail_if("a-value-b", (!(a == b)) ? true : false);
  checks.fail_if("a-value-b-2", (a != b) ? true : false);
  checks.fail_if("a-value-c", (a == c) ? true : false);
  checks.fail_if("a-value-c-2", (!(a != c)) ? true : false);
  checks.fail_if("a-value-nonnull", (a == nullptr) ? true : false);
  checks.fail_if("nullptr-nonnull", (nullptr == a) ? true : false);
  checks.fail_if("n-value-null", (n != nullptr) ? true : false);
  checks.fail_if("n-value-0", (n != 0) ? true : false);
  checks.fail_if("n-value", (n) ? true : false);
  checks.fail_if("a-value", (!a) ? true : false);
  checks.fail_if("a-value-2", (a == &g || c != &g) ? true : false);
  bool live = c;
  checks.fail_if("live", (!live) ? true : false);
  // Null checked before calling.
  int total = 0;
  int (*fns[3])(int) = {f, nullptr, g};
  for (int i = 0; i < 3; ++i)
    if (fns[i]) total += fns[i](0);
  checks.fail_if("total", (total != 4) ? true : false);
  n = a;
  checks.fail_if("n-value-a", (n != a || n(0) != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
