// CHECKS: a-result b-result c-result d e g-result h-result f-result
#include "../coverage-checks.h"
// ι (#313): a pointer to function initialized from an overload set picks the member whose type
// is the target's, with or without `&` and redundant parentheses ([over.over], [conv.func],
// [expr.unary.op]).
// EXIT: 0
int f(int) { return 1; }
int f(long) { return 2; }
int f(const char*) { return 3; }
int f(int, int) { return 4; }

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  int (*a)(long) = f;
  int (*b)(int) = &f;
  int (*c)(const char*) = (f);
  int (*d)(int, int) = (&f);
  int (*const e)(long) = &(f);
  int (*g)(int){f};
  int (*h)(long) = {&f};
  checks.fail_if("a-result", (a(0) != 2) ? true : false);
  checks.fail_if("b-result", (b(0) != 1) ? true : false);
  checks.fail_if("c-result", (c("x") != 3) ? true : false);
  checks.fail_if("d", (d(1, 2) != 4) ? true : false);
  checks.fail_if("e", (e(7) != 2) ? true : false);
  checks.fail_if("g-result", (g(7) != 1) ? true : false);
  checks.fail_if("h-result", (h(7) != 2) ? true : false);
  // Ordinary calls still resolve by the arguments.
  checks.fail_if("f-result", (f(1) != 1 || f(1L) != 2 || f("") != 3 || f(1, 1) != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
