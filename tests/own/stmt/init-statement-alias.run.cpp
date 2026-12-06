// CHECKS: sum-0 sum-5 sum-8 c-value
#include "../coverage-checks.h"
// #337 (ι): since C++23 an alias-declaration may be the init-statement of an if, switch or for
// statement ([stmt.pre]/1, [stmt.if], [stmt.switch], [stmt.for], P2360); the alias is in scope
// in the rest of the statement.
// EXIT: 0
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int sum = 0;
  for (using T = int; T i = 0;) {
    sum = 100 + i;
    break;
  }
  checks.fail_if("sum-0", (sum != 0) ? true : false);

  for (using T = int; sum < 5;) {
    T step = 1;
    sum += step;
  }
  checks.fail_if("sum-5", (sum != 5) ? true : false);

  if (using T = int; T(1)) {
    T x = 3;
    sum += x;
  } else {
    return 3;
  }
  checks.fail_if("sum-8", (sum != 8) ? true : false);

  if (using T = long; sizeof(T) == sizeof(long)) {
  } else {
    return 5;
  }

  switch (using E = char; E('b')) {
    case 'a': return 6;
    case 'b': {
      E c = 'z';
      checks.fail_if("c-value", (c != 'z') ? true : false);
      break;
    }
    default: return 8;
  }
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
