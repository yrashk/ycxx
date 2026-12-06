// CHECKS: two-element-aggregate one-element-aggregate empty-aggregate list-before-ellipsis
// CHECKS: exact-before-ellipsis
#include "../coverage-checks.h"
// [over.ics.list], [over.ics.rank], [dcl.init.list] (#231)
// EXIT: 0
struct P {
    int first;
    int second;
};

int choose(P value) { return 10 * value.first + value.second; }
int choose(long value) { return 100 + static_cast<int>(value); }

int with_ellipsis(P value) { return 300 + 10 * value.first + value.second; }
int with_ellipsis(...) { return 400; }

using Coverage = ycxx_test::Checks<5>;

int exercise(Coverage& checks) {
    checks.check("two-element-aggregate", !(choose({1, 2}) != 12));
    checks.check("one-element-aggregate", !(choose({1}) != 101));
    checks.check("empty-aggregate", !(choose({}) != 100));
    checks.check("list-before-ellipsis", !(with_ellipsis({3, 4}) != 334));
    checks.check("exact-before-ellipsis", !(with_ellipsis(5) != 400));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
