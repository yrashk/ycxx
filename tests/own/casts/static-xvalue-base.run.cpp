// CHECKS: same-object base object-value
#include "../coverage-checks.h"
// [expr.static.cast], [dcl.init.ref], [basic.lval] (#199).
struct Base {
    int value;
};

struct Derived : Base {
    int other;
};

int category(Base&) { return 11; }
int category(Base&&) { return 12; }

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    Derived object{};
    object.value = 17;
    object.other = 19;

    Derived&& same_object = static_cast<Derived&&>(object);
    checks.fail_if("same-object", (&same_object != &object) ? true : false);

    Base* expected = &object;
    Base&& base = static_cast<Base&&>(object);
    checks.fail_if("base", (&base != expected || category(base) != 11 ||
        category(static_cast<Base&&>(object)) != 12) ? true : false);

    base.value = 23;
    same_object.other = 29;
    checks.fail_if("object-value", (object.value != 23 || object.other != 29) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
