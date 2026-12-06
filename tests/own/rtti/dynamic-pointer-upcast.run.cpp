// CHECKS: base static-cast-base base-value dynamic-cast-static-cast-nonnull
#include "../coverage-checks.h"
// [expr.dynamic.cast] An accessible base pointer is adjusted, and null stays null.
struct Prefix { long first; };
struct Base { int value; };
struct Derived : Prefix, Base {};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    Derived object;
    object.value = 17;
    Derived* pointer = &object;
    Base* base = dynamic_cast<Base*>(pointer);
    checks.check("base", bool(base == static_cast<Base*>(pointer)));
    checks.check("static-cast-base", bool(static_cast<void*>(base) != static_cast<void*>(pointer)));
    checks.check("base-value", bool(base->value == 17));
    checks.check("dynamic-cast-static-cast-nonnull", bool(dynamic_cast<Base*>(static_cast<Derived*>(nullptr)) == nullptr));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
