// CHECKS: s-code b-id
#include "../../coverage-checks.h"
// #306 [class.nest], [class.virtual]: nested class of a polymorphic enclosing class, defined out of class with a base.
struct SomeBase {
    virtual int code() const { return 1; }
    virtual ~SomeBase() {}
};
class B {
public:
    class failure;
    virtual ~B();
    virtual int id() const { return 10; }
};
B::~B() {}
class B::failure : public SomeBase {
public:
    int code() const override { return 99; }
};
class D : public B {
public:
    int id() const override { return 11; }
};
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    B::failure f;
    const SomeBase& s = f;
    D d;
    B& b = d;
    checks.fail_if("s-code", (s.code() != 99) ? true : false);
    checks.fail_if("b-id", (b.id() != 11) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
