// CHECKS: first-10 first-100 first-11 middle-1 middle-100 middle-1000 middle-110 last-1 last-2
// CHECKS: last-3 none-5 none-2 only-default empty-body
#include "../coverage-checks.h"
// #337 (ι): the default label may appear anywhere in the switch body; it is taken only when no
// case matches, and control then flows on from its position ([stmt.switch]/5). With no match and
// no default, none of the body is executed.
// EXIT: 0
int first(int v) {
  int r = 0;
  switch (v) {
    default: r += 1;
    case 1: r += 10;
      break;
    case 2: r += 100;
  }
  return r;
}

int middle(int v) {
  int r = 0;
  switch (v) {
    case 1: r += 1;
      break;
    default: r += 10;
    case 2: r += 100;
      break;
    case 3: r += 1000;
  }
  return r;
}

int last(int v) {
  int r = 0;
  switch (v) {
    case 1: r = 1; break;
    case 2: r = 2; break;
    default: r = 3;
  }
  return r;
}

int none(int v) {
  int r = 5;
  switch (v) {
    case 1: r = 1; break;
    case 2: r = 2; break;
  }
  return r;
}

int only_default(int v) {
  int r = 0;
  switch (v) {
    default: r = v * 2;
  }
  return r;
}

int empty_body(int v) {
  switch (v) {}
  return v;
}

using Coverage = ycxx_test::Checks<14>;

static int exercise(Coverage& checks) {
  checks.fail_if("first-10", (first(1) != 10) ? true : false);
  checks.fail_if("first-100", (first(2) != 100) ? true : false);
  checks.fail_if("first-11", (first(9) != 11) ? true : false);
  checks.fail_if("middle-1", (middle(1) != 1) ? true : false);
  checks.fail_if("middle-100", (middle(2) != 100) ? true : false);
  checks.fail_if("middle-1000", (middle(3) != 1000) ? true : false);
  checks.fail_if("middle-110", (middle(9) != 110) ? true : false);
  checks.fail_if("last-1", (last(1) != 1) ? true : false);
  checks.fail_if("last-2", (last(2) != 2) ? true : false);
  checks.fail_if("last-3", (last(0) != 3) ? true : false);
  checks.fail_if("none-5", (none(3) != 5) ? true : false);
  checks.fail_if("none-2", (none(2) != 2) ? true : false);
  checks.fail_if("only-default", (only_default(21) != 42) ? true : false);
  checks.fail_if("empty-body", (empty_body(4) != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
