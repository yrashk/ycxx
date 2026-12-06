// CHECKS: private-object-member private-member-type private-static-function private-static-constant
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a local class of a member function has the same access as the
// member function, so it can use private static members and private member types of the
// enclosing class ([class.access.general], [class.local]).
class Box {
  using Value = int;
  static int secret() { return 40; }
  static constexpr int bonus = 2;
  int held = 0;

public:
  void open(ycxx_test::Checks<4>& checks) {
    struct Key {
      Value v;
      void turn(Box& b, ycxx_test::Checks<4>& checks) const {
        checks.check("private-object-member", b.held == 1);
        checks.check("private-member-type", v == 3);
        checks.check("private-static-function", secret() == 40);
        checks.check("private-static-constant", bonus == 2);
      }
    };
    held = 1;
    Key k{3};
    k.turn(*this, checks);
  }
};

int main() {
  Box b;
  ycxx_test::Checks<4> checks;
  b.open(checks);
  checks.report();
  return checks.passed() ? 0 : 1;
}
