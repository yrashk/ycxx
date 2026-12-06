// CHECKS: explicit-argument-override default-evaluated-per-call
#include "../coverage-checks.h"
// [dcl.fct.default], [expr.prim.lambda]: bind the closure in the complete class (#2236).
struct Defaults {
  constexpr int sum(int a = [] { return value; }(),
                    int b = [n = value] { return n + 1; }()) const {
    return a + b;
  }
  static constexpr int other(int n = [] { return value * 2; }()) { return n; }
  static constexpr int composed(int n = [] { return other(); }()) { return n; }
  static constexpr int generic(int n = [](auto a) { return a + 3; }(value)) { return n; }
  int through_pointer(int (*f)() = [] { return 19; }) const { return f(); }
  int next(int n = [] { return ++calls; }()) const { return n; }

  static constexpr int value = 8;
  inline static int calls;
};

static_assert(Defaults{}.sum() == 17);
static_assert(Defaults{}.sum(1) == 10);
static_assert(Defaults::composed() == 16);
static_assert(Defaults::generic() == 11);

using Coverage = ycxx_test::Checks<2>;

int exercise(Coverage& checks) {
  Defaults d;
  if (checks.fail_if("explicit-argument-override", d.next(17) != 17 || Defaults::calls != 0))
    return 1;
  if (checks.fail_if("default-evaluated-per-call", d.next() != 1 || d.next() != 2))
    return 2;
  return Defaults::generic() != 11 || d.through_pointer() != 19;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
