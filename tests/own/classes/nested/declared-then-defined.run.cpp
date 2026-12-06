// CHECKS: out-of-class-override out-of-class-member in-class-member enclosing-member
#include "../../coverage-checks.h"
// #306 [class.nest]/3, [class.pre]/3: a member class declared in its class and defined later,
// in the class or at namespace scope with a qualified class-head-name.
struct Base {
  virtual ~Base() {}
  virtual int what() const { return 1; }
};

class O {
public:
  class I;
  class J;
  class J { public: int j = 2; };
  int v = 3;
};

class O::I : public Base {
public:
  int what() const override { return 7; }
  int k = 4;
};

int main() {
  O::I i;
  Base& b = i;
  O::J j;
  ycxx_test::Checks<4> checks;
  checks.check("out-of-class-override", b.what() == 7);
  checks.check("out-of-class-member", i.k == 4);
  checks.check("in-class-member", j.j == 2);
  checks.check("enclosing-member", O{}.v == 3);
  checks.report();
  return checks.passed() ? 0 : 1;
}
