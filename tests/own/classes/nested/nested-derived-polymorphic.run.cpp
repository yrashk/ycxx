// CHECKS: b-f p-f
#include "../../coverage-checks.h"
// #306 [class.nest]/3, [class.virtual]: out-of-class definition of a nested class derived from a polymorphic base.
struct Base {
    virtual int f() const { return 1; }
    virtual ~Base() {}
};
class O {
public:
    class I;
};
class O::I : public Base {
public:
    int f() const override { return 2; }
    ~I() override {}
};
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    O::I i;
    const Base& b = i;
    const Base* p = &i;
    checks.check("b-f", bool(b.f() == 2));
    checks.check("p-f", bool(p->f() == 2));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
