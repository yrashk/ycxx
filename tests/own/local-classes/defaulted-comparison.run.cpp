// CHECKS: a-value-b a-value-c a-value-c-2 s-value s-result
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a local class may declare defaulted equality as a member, and
// overload operators with member functions defined in the class ([class.compare.default],
// [over.oper], [class.local]).
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  struct P {
    int x;
    int y;
    bool operator==(const P&) const = default;
    P operator+(const P& o) const { return {x + o.x, y + o.y}; }
    int operator()(int k) const { return x * k + y; }
  };
  P a{1, 2}, b{1, 2}, c{3, 4};
  checks.fail_if("a-value-b", (!(a == b)) ? true : false);
  checks.fail_if("a-value-c", (a == c) ? true : false);
  checks.fail_if("a-value-c-2", (!(a != c)) ? true : false);
  P s = a + c;
  checks.fail_if("s-value", (!(s == P{4, 6})) ? true : false);
  checks.fail_if("s-result", (s(10) != 46) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
