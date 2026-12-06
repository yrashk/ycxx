// CHECKS: typeid-typeid typeid-typeid-2
#include "../coverage-checks.h"
// [expr.typeid] The type of a polymorphic glvalue comes from the object.
#include <typeinfo>

struct Base { virtual ~Base() {} };
struct Derived : Base {};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    Base base;
    Derived derived;
    Base& object = derived;
    checks.check("typeid-typeid", bool(typeid(object) == typeid(Derived)));
    checks.check("typeid-typeid-2", bool(typeid(object) != typeid(base)));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
