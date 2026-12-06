// CHECKS: sum-to-55 sum-to-0 grid-12 grid-0 machine-3 machine-0 machine-negative-1
#include "../coverage-checks.h"
// #337 (ι): loops made of goto alone ([stmt.goto]): a counting loop, a nested pair, and a
// state machine whose states are labels.
// EXIT: 0
int sum_to(int n) {
  int i = 1;
  int sum = 0;
loop:
  if (i > n) goto end;
  sum += i;
  ++i;
  goto loop;
end:
  return sum;
}

int grid(int rows, int cols) {
  int cells = 0;
  int r = 0;
outer:
  if (r == rows) return cells;
  {
    int c = 0;
  inner:
    if (c < cols) {
      ++cells;
      ++c;
      goto inner;
    }
  }
  ++r;
  goto outer;
}

// Counts the 'a's in a 0-terminated string, rejecting at the first 'x'.
int machine(const char* s) {
  int count = 0;
start:
  switch (*s) {
    case 0: goto accept;
    case 'x': goto reject;
    case 'a': ++count;
  }
  ++s;
  goto start;
accept:
  return count;
reject:
  return -1;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("sum-to-55", (sum_to(10) != 55) ? true : false);
  checks.fail_if("sum-to-0", (sum_to(0) != 0) ? true : false);
  checks.fail_if("grid-12", (grid(3, 4) != 12) ? true : false);
  checks.fail_if("grid-0", (grid(0, 4) != 0) ? true : false);
  checks.fail_if("machine-3", (machine("banana") != 3) ? true : false);
  checks.fail_if("machine-0", (machine("") != 0) ? true : false);
  checks.fail_if("machine-negative-1", (machine("aaxa") != -1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
