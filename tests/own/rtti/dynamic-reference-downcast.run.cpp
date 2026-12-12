// CHECKS: lvalue const-xvalue secondary-source cross-cast sibling-pointer discarded
#include "../coverage-checks.h"
// [expr.dynamic.cast]/9: a cast to a reference designates the object of the target type that the
// runtime check finds (Itanium C++ ABI §2.9.7, `__dynamic_cast`), with the requested qualifiers
// and lvalue or xvalue category. The classes have no key function, so this unit owns their
// descriptors as it owns their tables.
struct Base { virtual ~Base() = default; };
struct Derived : Base { int value = 7; };
struct Left { virtual ~Left() = default; long padding = 0; };
struct Joined : Left, Base { int value = 9; };

static int category(const Derived&) { return 1; }
static int category(const Derived&&) { return 2; }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Derived derived;
  Base& base = derived;
  Derived& found = dynamic_cast<Derived&>(base);
  checks.check("lvalue", &found == &derived && found.value == 7);
  checks.check("const-xvalue", category(dynamic_cast<const Derived&&>(base)) == 2 &&
                               &dynamic_cast<const Derived&>(base) == &derived);
  Joined joined;
  Base& second = joined;  // a secondary subobject, not at offset zero
  checks.check("secondary-source", &dynamic_cast<Joined&>(second) == &joined &&
                                   dynamic_cast<Joined&>(second).value == 9);
  // A cross-cast to a sibling base of the most derived object (/8.2).
  checks.check("cross-cast", &dynamic_cast<Left&>(second) == static_cast<Left*>(&joined));
  checks.check("sibling-pointer", dynamic_cast<Left*>(&base) == nullptr);
  (void)dynamic_cast<Derived&>(base);
  (void)dynamic_cast<Base&>(dynamic_cast<Left&>(second));
  checks.check("discarded", true);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
