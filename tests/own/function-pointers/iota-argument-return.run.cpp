// CHECKS: apply apply-long apply2 pick-long-7 pick-binary pick pick-null pick-long-2
#include "../coverage-checks.h"
// ι (#313): a parameter of pointer-to-function type and the return type of a function returning
// a pointer to function are targets of an overload set ([over.over], [expr.call], [stmt.return],
// [dcl.fct]).
// EXIT: 0
int f(int x) { return x + 1; }
int f(long x) { return static_cast<int>(x) + 2; }
int f(int x, int y) { return x - y; }

int apply(int (*fn)(int), int v) { return fn(v); }
int apply_long(int (*fn)(long), long v) { return fn(v); }
int apply2(int (*fn)(int, int), int a, int b) { return fn(a, b); }

// A function returning a pointer to function, written with the declarator ...
int (*pick_long())(long) { return f; }
// ... and with an alias.
using binary = int (*)(int, int);
binary pick_binary() { return &f; }

int (*pick(bool unary))(int) {
  if (unary) return f;
  return nullptr;
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  checks.fail_if("apply", (apply(f, 1) != 2) ? true : false);
  checks.fail_if("apply-long", (apply_long(f, 1) != 3) ? true : false);
  checks.fail_if("apply2", (apply2(&f, 7, 3) != 4) ? true : false);
  checks.fail_if("pick-long-7", (pick_long()(5) != 7) ? true : false);
  checks.fail_if("pick-binary", (pick_binary()(5, 1) != 4) ? true : false);
  checks.fail_if("pick", (pick(true)(9) != 10) ? true : false);
  checks.fail_if("pick-null", (pick(false) != nullptr) ? true : false);
  // The returned pointer can be called through `*` as well.
  checks.fail_if("pick-long-2", ((*pick_long())(0) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
