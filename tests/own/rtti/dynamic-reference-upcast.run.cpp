// CHECKS: base-reference derived-reference const-reference rvalue-reference
#include "../coverage-checks.h"
// [expr.dynamic.cast] The result designates the base subobject and retains the requested
// qualification and reference category.
struct Prefix { long first; };
struct Base { int value; };
struct Derived : Prefix, Base {};

int qualify(Base&) { return 0; }
int qualify(const Base&) { return 1; }
int category(const Base&) { return 1; }
int category(const Base&&) { return 2; }

int main() {
    Derived object;
    object.value = 17;
    const Base& reference = dynamic_cast<const Base&>(object);
    ycxx_test::Checks<4> checks;
    checks.check("base-reference", &reference == static_cast<Base*>(&object) && reference.value == 17);
    checks.check("derived-reference", &dynamic_cast<Derived&>(object) == &object);
    checks.check("const-reference", qualify(dynamic_cast<const Base&>(object)) == 1);
    checks.check("rvalue-reference", category(dynamic_cast<const Base&&>(object)) == 2);
    checks.report();
    return checks.passed() ? 0 : 1;
}
