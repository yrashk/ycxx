// CHECKS: x-value-2 x-value-2-2 calls a-value v-value base y-value
#include "../coverage-checks.h"
// #337 (ι): an if statement with an init-statement ([stmt.if]/4, C++17): a simple-declaration or
// an expression-statement runs once before the condition, and the declared names are in scope
// in the condition and both branches.
// EXIT: 0
int calls = 0;
void f() { ++calls; }
int value() { return 7; }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  if (int x = 2; x > 1) {
    checks.fail_if("x-value-2", (x != 2) ? true : false);
  } else {
    return 2;
  }

  if (int x = 2; x > 5) {
    return 3;
  } else {
    checks.fail_if("x-value-2-2", (x != 2) ? true : false);
  }

  if (f(); calls == 1) {
  } else {
    return 5;
  }
  checks.fail_if("calls", (calls != 1) ? true : false);

  if (int a = 1, b = 2; a + b == 3) {
    checks.fail_if("a-value", (a != 1 || b != 2) ? true : false);
  } else {
    return 8;
  }

  // An init-statement together with a condition that is itself a declaration.
  if (int base = 10; int v = value() - base + 3) {
    return 9;
  } else {
    checks.fail_if("v-value", (v != 0) ? true : false);
    checks.fail_if("base", (base != 10) ? true : false);
  }

  // An assignment as the expression-statement.
  int y = 0;
  if (y = 5; y) {
  } else {
    return 12;
  }
  checks.fail_if("y-value", (y != 5) ? true : false);

  // if constexpr with an init-statement.
  if constexpr (constexpr int n = 4; n > 3) {
  } else {
    return 14;
  }
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
