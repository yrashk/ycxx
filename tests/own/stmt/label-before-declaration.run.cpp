// CHECKS: loop-to-declaration class-object constructed case-before-declaration-10
// CHECKS: case-before-declaration-6
#include "../coverage-checks.h"
// #337 (ι): since C++23 a label may precede a declaration ([stmt.label]/1, [stmt.block]/1,
// P2324): the labelled block item is a declaration, including a case label before one.
// EXIT: 0
int constructed = 0;
struct Thing {
  int v;
  Thing(int x) : v(x) { ++constructed; }
};

int loop_to_declaration() {
  int count = 0;
top:
  int value = count * 2;
  ++count;
  if (count < 3) goto top;
  return value;
}

int class_object() {
  constructed = 0;
  int round = 0;
again:
  Thing t(round);
  ++round;
  if (round < 4) goto again;
  return t.v;
}

int case_before_declaration(int v) {
  switch (v) {
    case 1: {
      return 10;
    }
    default:
      int x;
      x = v + 1;
      return x;
  }
}

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("loop-to-declaration", (loop_to_declaration() != 4) ? true : false);
  checks.fail_if("class-object", (class_object() != 3) ? true : false);
  checks.fail_if("constructed", (constructed != 4) ? true : false);
  checks.fail_if("case-before-declaration-10", (case_before_declaration(1) != 10) ? true : false);
  checks.fail_if("case-before-declaration-6", (case_before_declaration(5) != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
