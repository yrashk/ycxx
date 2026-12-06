// CHECKS: int-list long-list prefer-first-exact prefer-second-exact single-evaluation
#include "../coverage-checks.h"
// [over.ics.list], [over.ics.rank], [dcl.init.list] (#231)
// EXIT: 0
int choose(int value) { return 10 + value; }
int choose(long value) { return 20 + static_cast<int>(value); }

int cross(int first, long second) { return 100 + first + static_cast<int>(second); }
int cross(long first, int second) { return 200 + static_cast<int>(first) + second; }

int next(int& calls) {
    ++calls;
    return 7;
}

using Coverage = ycxx_test::Checks<5>;

int exercise(Coverage& checks) {
    checks.check("int-list", !(choose({1}) != 11));
    checks.check("long-list", !(choose({1L}) != 21));

    checks.check("prefer-first-exact", !(cross({3}, {4L}) != 107));
    checks.check("prefer-second-exact", !(cross({3L}, {4}) != 207));

    int calls = 0;
    checks.check("single-evaluation", !(choose({next(calls)}) != 17 || calls != 1));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
