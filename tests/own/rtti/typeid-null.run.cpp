// CHECKS: null-pointer null-paren nonnull-no-throw
#include "../coverage-checks.h"
// [expr.typeid]/3: if the polymorphic glvalue is `*p` and `p` is a null pointer value, the typeid
// expression throws std::bad_typeid (Itanium C++ ABI §3.4: `__cxa_bad_typeid`).
// REQUIRES: linux
// PARITY: #1930
#include <typeinfo>

struct Base { virtual ~Base() {} };

static bool throws_bad_typeid(Base* p, bool parenthesized) {
  try {
    if (parenthesized) (void)typeid((*p));
    else (void)typeid(*p);
  } catch (const std::bad_typeid&) {
    return true;
  }
  return false;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Base base;
  checks.check("null-pointer", throws_bad_typeid(nullptr, false));
  checks.check("null-paren", throws_bad_typeid(nullptr, true));
  checks.check("nonnull-no-throw", !throws_bad_typeid(&base, false));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
