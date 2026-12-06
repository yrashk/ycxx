// CHECKS: dynamic-sum sees-later dynamic-const counter bumped arr-0 calls
#include "../coverage-checks.h"
// ι (#94), spec-only: constant initialization happens before any dynamic initialization
// ([basic.start.static]), so a dynamic initializer sees the value of a constant-initialized
// variable even when that variable is defined later in the translation unit; a `constexpr` variable
// and a `constinit` one feed dynamic initializers; a `const int` with a dynamic initializer is
// initialized at run time and read like any other variable ([basic.start.dynamic],
// [dcl.constexpr], [dcl.constinit], [expr.const]).
// EXIT: 0
int calls;

int f(int x) {
  ++calls;
  return x;
}

int read_later();

constexpr int base = 40;
int dynamic_sum = f(base) + 2;
int sees_later = read_later();
const int dynamic_const = f(dynamic_sum) * 2;
constinit int counter = base / 4;
int bumped = ++counter;
int constant_later = 6 * 7;
const int constant_const = 5;
int arr[constant_const] = {f(1), f(2)};

int read_later() { return constant_later; }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  static_assert(base == 40);
  static_assert(constant_const == 5);
  checks.fail_if("dynamic-sum", (dynamic_sum != 42) ? true : false);
  checks.fail_if("sees-later", (sees_later != 42) ? true : false);
  checks.fail_if("dynamic-const", (dynamic_const != 84) ? true : false);
  checks.fail_if("counter", (counter != 11) ? true : false);
  checks.fail_if("bumped", (bumped != 11) ? true : false);
  checks.fail_if("arr-0", (arr[0] != 1 || arr[1] != 2 || arr[4] != 0) ? true : false);
  checks.fail_if("calls", (calls != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
