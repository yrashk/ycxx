// CHECKS: constant color size called global-5 global-9 global-expr-19 global-expr-negative-1
// CHECKS: counted-1 counted-100 calls counted-3
#include "../coverage-checks.h"
// ι (#300): what a default argument can be: a constant expression, an enumerator, a call to
// another function, a global variable. A default argument is evaluated each time the function is
// called without that argument, so it reads the global's current value, and a call that
// supplies the argument does not evaluate the default ([dcl.fct.default]/1, /9, [expr.call]/5).
// EXIT: 0
enum Color { red = 1, green = 2, blue = 4 };
enum class Size { small = 10, large = 20 };

int base = 5;
int calls = 0;
int next() { return ++calls; }
int twice(int x) { return 2 * x; }

int constant(int x = 3 * 4 + 1) { return x; }
int color(Color c = green) { return c; }
int size(Size s = Size::large) { return static_cast<int>(s); }
int called(int x = twice(21)) { return x; }
int global(int x = base) { return x; }
int global_expr(int x = base * 2 + 1) { return x; }
int counted(int x = next()) { return x; }

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  checks.fail_if("constant", (constant() != 13) ? true : false);
  checks.fail_if("color", (color() != 2 || color(blue) != 4) ? true : false);
  checks.fail_if("size", (size() != 20 || size(Size::small) != 10) ? true : false);
  checks.fail_if("called", (called() != 42) ? true : false);
  checks.fail_if("global-5", (global() != 5) ? true : false);
  base = 9;
  checks.fail_if("global-9", (global() != 9) ? true : false);            // read at the call, not at the declaration
  checks.fail_if("global-expr-19", (global_expr() != 19) ? true : false);
  base = -1;
  checks.fail_if("global-expr-negative-1", (global_expr() != -1) ? true : false);
  checks.fail_if("counted-1", (counted() != 1 || counted() != 2) ? true : false);
  checks.fail_if("counted-100", (counted(100) != 100) ? true : false);     // a supplied argument: the default is not evaluated
  checks.fail_if("calls", (calls != 2) ? true : false);
  checks.fail_if("counted-3", (counted() != 3 || calls != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
