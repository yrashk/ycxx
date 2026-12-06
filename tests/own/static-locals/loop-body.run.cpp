// CHECKS: run-101 inits-1 run-104 inits-1-2 whiles-0 whiles-12
#include "../coverage-checks.h"
// ι (#291): a static block variable in a loop body is initialized once, on the first
// iteration, and keeps its value across iterations and across calls ([stmt.dcl]/3); an
// automatic one beside it is initialized on every iteration.
// EXIT: 0
int inits = 0;

int next(int start) {
  ++inits;
  return start;
}

int run(int times) {
  int sum = 0;
  for (int i = 0; i < times; i++) {
    static int s = next(100);
    int a = next(0);
    s += 1;
    a += 1;
    sum += s + a;
  }
  return sum;
}

int whiles() {
  int k = 0;
  int total = 0;
  while (k < 4) {
    static int seen = 0;
    seen += k;
    total = seen;
    ++k;
  }
  return total;
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  // s: 101, 102, 103; a: 1 each.
  checks.fail_if("run-101", (run(3) != 101 + 102 + 103 + 3) ? true : false);
  checks.fail_if("inits-1", (inits != 1 + 3) ? true : false);
  // The static carries over into the second call: 104, 105.
  checks.fail_if("run-104", (run(2) != 104 + 105 + 2) ? true : false);
  checks.fail_if("inits-1-2", (inits != 1 + 3 + 2) ? true : false);
  checks.fail_if("whiles-0", (whiles() != 0 + 1 + 2 + 3) ? true : false);
  checks.fail_if("whiles-12", (whiles() != 12) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
