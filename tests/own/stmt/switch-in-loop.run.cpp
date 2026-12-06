// CHECKS: sum iterations n-value seen odd k-value
#include "../coverage-checks.h"
// #337 (ι): break inside a switch inside a loop leaves only the switch ([stmt.break]); continue
// inside a switch inside a loop continues the loop ([stmt.cont]); a break after the switch
// leaves the loop.
// EXIT: 0
using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int sum = 0;
  int iterations = 0;
  for (int i = 0; i < 6; ++i) {
    ++iterations;
    switch (i) {
      case 1: sum += 1; break;
      case 2: continue;
      case 3: sum += 3;
      case 4: sum += 4; break;
      default: sum += 100;
    }
    sum += 1000;
  }
  // i=0: 100+1000, 1: 1+1000, 2: skip, 3: 3+4+1000, 4: 4+1000, 5: 100+1000
  checks.fail_if("sum", (sum != 5212) ? true : false);
  checks.fail_if("iterations", (iterations != 6) ? true : false);

  int n = 0;
  int seen = 0;
  while (true) {
    switch (n) {
      case 5: break;
      default: ++n; ++seen; continue;
    }
    break;
  }
  checks.fail_if("n-value", (n != 5) ? true : false);
  checks.fail_if("seen", (seen != 5) ? true : false);

  // continue in a do statement goes to the loop condition.
  int k = 0;
  int odd = 0;
  do {
    switch (k % 2) {
      case 0: ++k; continue;
      case 1: ++odd; break;
    }
    ++k;
  } while (k < 10);
  checks.fail_if("odd", (odd != 5) ? true : false);
  checks.fail_if("k-value", (k != 10) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
