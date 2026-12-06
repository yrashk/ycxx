// CHECKS: outer-numbers-operator operator-result-42 operator-52 operator-negative-40
// CHECKS: operator-result-46
#include "../coverage-checks.h"
// [over.oper], [expr.call], [basic.lookup.argdep]: an explicit operator-function name is
// resolved like an ordinary function name.
// EXIT: 0
namespace Outer::Numbers {
struct Number { int value; };
int operator+(const Number& n, int increment) { return n.value + increment; }
int operator+(const Number& n, long increment) { return n.value + static_cast<int>(increment) + 10; }
int operator-(const Number& n) { return -n.value; }
}

struct Global { int value; };
int operator-(const Global& n, int decrement) { return n.value - decrement; }
int operator,(const Global& n, int increment) { return n.value + increment; }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  Outer::Numbers::Number a{40};
  Global b{44};
  checks.fail_if("outer-numbers-operator", (Outer::Numbers::operator+(a, 2) != 42) ? true : false);
  checks.fail_if("operator-result-42", (::operator-(b, 2) != 42) ? true : false);
  checks.fail_if("operator-52", (operator+(a, 2L) != 52) ? true : false);
  checks.fail_if("operator-negative-40", (operator-(a) != -40 || operator-(b, 2) != 42) ? true : false);
  checks.fail_if("operator-result-46", (::operator,(b, 2) != 46) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
