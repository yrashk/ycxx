// CHECKS: skip-rest-0 skip-rest-10 in-loop several-0 several-0-2 several-3
#include "../coverage-checks.h"
// #337 (ι): since C++23 a label may end a compound statement, with no statement after it
// ([stmt.label]/1, [stmt.block], P2324), and several labels may end one.
// A case or default label ending a switch body is left out: GCC 16 rejects it (#337 report).
// EXIT: 0
int skip_rest(int v) {
  int r = 0;
  {
    if (v) goto end;
    r = 10;
  end:
  }
  return r;
}

int in_loop() {
  int odd = 0;
  for (int i = 0; i < 10; ++i) {
    if (i % 2 == 0) goto next;
    ++odd;
  next:
  }
  return odd;
}

int several(int v) {
  int r = 0;
  {
    if (v == 1) goto one;
    if (v == 2) goto two;
    r = 3;
  one:
  two:
  }
  return r;
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  checks.fail_if("skip-rest-0", (skip_rest(1) != 0) ? true : false);
  checks.fail_if("skip-rest-10", (skip_rest(0) != 10) ? true : false);
  checks.fail_if("in-loop", (in_loop() != 5) ? true : false);
  checks.fail_if("several-0", (several(1) != 0) ? true : false);
  checks.fail_if("several-0-2", (several(2) != 0) ? true : false);
  checks.fail_if("several-3", (several(3) != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
