// CHECKS: first-definition second-definition dependent-aggregate wide-value initializer-count
#include "../coverage-checks.h"
// ι (#94), spec-only: ordered dynamic initialization: within one translation unit, namespace-scope
// variables are initialized in the order of their definitions ([basic.start.dynamic]); a later
// initializer reads the value an earlier one stored.
// STDOUT: abcdM
// EXIT: 0
extern "C" int putchar(int);

int step;

int mark(int c) {
  putchar(c);
  return ++step;
}

int first = mark('a');
int second = mark('b');
int sum = first + second + mark('c');
long wide = sum * 10 + mark('d');

using Coverage = ycxx_test::Checks<5>;

int exercise(Coverage& checks) {
  putchar('M');
  putchar('\n');
  if (checks.fail_if("first-definition", first != 1))
    return 1;
  if (checks.fail_if("second-definition", second != 2))
    return 2;
  if (checks.fail_if("dependent-aggregate", sum != 6))
    return 3;
  if (checks.fail_if("wide-value", wide != 64))
    return 4;
  if (checks.fail_if("initializer-count", step != 4))
    return 5;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
