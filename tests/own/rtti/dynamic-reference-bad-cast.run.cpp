// CHECKS: lvalue-throws xvalue-throws discarded-throws cross-cast-throws found-no-throw what
#include "../coverage-checks.h"
// [expr.dynamic.cast]/9: a cast to a reference whose runtime check fails throws std::bad_cast,
// through `__cxa_bad_cast` (Itanium C++ ABI §3.4).
// REQUIRES: linux
// PARITY: #1930
#include <typeinfo>

struct Base { virtual ~Base() = default; };
struct Derived : Base {};
struct Other : Base {};
struct Unrelated { virtual ~Unrelated() = default; };

template <class F>
static bool throws_bad_cast(F f) {
  try {
    f();
  } catch (const std::bad_cast&) {
    return true;
  }
  return false;
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Other other;
  Base& base = other;
  checks.check("lvalue-throws", throws_bad_cast([&] { Derived& d = dynamic_cast<Derived&>(base); (void)d; }));
  checks.check("xvalue-throws", throws_bad_cast([&] { (void)static_cast<const Derived&&>(dynamic_cast<const Derived&&>(base)); }));
  checks.check("discarded-throws", throws_bad_cast([&] { (void)dynamic_cast<Derived&>(base); }));
  checks.check("cross-cast-throws", throws_bad_cast([&] { (void)dynamic_cast<Unrelated&>(base); }));
  checks.check("found-no-throw", !throws_bad_cast([&] { (void)dynamic_cast<Other&>(base); }));
  bool what = false;
  try {
    (void)dynamic_cast<Derived&>(base);
  } catch (const std::exception& e) {
    what = e.what() != nullptr;
  }
  checks.check("what", what);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
