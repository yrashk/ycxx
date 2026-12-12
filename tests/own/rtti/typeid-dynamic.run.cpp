// CHECKS: reference pointer exact secondary-base evaluated-once null-pointer null-paren
// CHECKS: nonnull-no-throw static-type
#include "../coverage-checks.h"
// [expr.typeid]/3: typeid of a glvalue of polymorphic class type designates the type_info object
// of the most derived object, and the operand is evaluated. If the glvalue is `*p` and `p` is a
// null pointer value, the typeid expression throws std::bad_typeid.
#include <typeinfo>

struct Base { virtual ~Base() {} };
struct Derived : Base {};
struct Left { virtual int left() { return 1; } long l = 1; };
struct Both : Left, Base {};
struct Plain { int value; };

int calls;
Base* pick(Base* b) {
  ++calls;
  return b;
}

static bool throws_bad_typeid(Base* p, bool parenthesized) {
  try {
    if (parenthesized) (void)typeid((*p));
    else (void)typeid(*p);
  } catch (const std::bad_typeid&) {
    return true;
  }
  return false;
}

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  Derived derived;
  Base& object = derived;
  Base* pointer = &derived;
  Base base;
  Both both;
  Base& secondary = both;
  checks.check("reference", typeid(object) == typeid(Derived) && &typeid(object) == &typeid(Derived));
  checks.check("pointer", typeid(*pointer) == typeid(Derived) && typeid(*pointer) != typeid(Base));
  checks.check("exact", typeid(base) == typeid(Base) && typeid(base) != typeid(object));
  checks.check("secondary-base", typeid(secondary) == typeid(Both));
  checks.check("evaluated-once", typeid(*pick(&derived)) == typeid(Derived) && calls == 1);
  checks.check("null-pointer", throws_bad_typeid(nullptr, false));
  checks.check("null-paren", throws_bad_typeid(nullptr, true));
  checks.check("nonnull-no-throw", !throws_bad_typeid(&base, false));
  // A non-polymorphic glvalue gives its static type, unevaluated.
  Plain plain{};
  checks.check("static-type", typeid(*(++calls, &plain)) == typeid(Plain) && calls == 1);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
