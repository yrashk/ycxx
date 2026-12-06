// CHECKS: constructor-receiver default-member-receiver default-initializer-reads-member
#include "../../coverage-checks.h"

using Coverage = ycxx_test::Checks<3>;

struct X {
  int supplied;
  int a = 5;
  int twice = this->a * 2;
};

struct Enclosing {
  int a;

  void check(Coverage& checks) {
    X x{this->a};
    checks.check("constructor-receiver", x.supplied == 17);
    checks.check("default-member-receiver", x.a == 5);
    checks.check("default-initializer-reads-member", x.twice == 10);
  }
};

int main() {
  Enclosing enclosing{17};
  Coverage checks;
  enclosing.check(checks);
  checks.report();
  return checks.passed() ? 0 : 1;
}
