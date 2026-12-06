// CHECKS: lvalue const-lvalue volatile-lvalue cv-lvalue rvalue const-rvalue volatile-rvalue
// CHECKS: cv-rvalue unqualified-fallback mixed-overload const-mixed-overload
#include "../coverage-checks.h"
// EXIT: 0
namespace fixture {
struct Box {
  int select() & { return 1; }
  int select() const & { return 2; }
  int select() volatile & { return 3; }
  int select() const volatile & { return 4; }
  int select() && { return 5; }
  int select() const && { return 6; }
  int select() volatile && { return 7; }
  int select() const volatile && { return 8; }

  int fallback() const & { return 9; }
  int mixed() { return 10; }
  int mixed() const & { return 11; }
};
}

using Coverage = ycxx_test::Checks<11>;

int exercise(Coverage& checks) {
  fixture::Box plain;
  const fixture::Box constant{};
  volatile fixture::Box changing;
  const volatile fixture::Box both{};
  checks.check("lvalue", !(plain.select() != 1));
  checks.check("const-lvalue", !(constant.select() != 2));
  checks.check("volatile-lvalue", !(changing.select() != 3));
  checks.check("cv-lvalue", !(both.select() != 4));
  checks.check("rvalue", !(static_cast<fixture::Box&&>(plain).select() != 5));
  checks.check("const-rvalue", !(static_cast<const fixture::Box&&>(constant).select() != 6));
  checks.check("volatile-rvalue", !(static_cast<volatile fixture::Box&&>(changing).select() != 7));
  checks.check("cv-rvalue", !(static_cast<const volatile fixture::Box&&>(both).select() != 8));
  checks.check("unqualified-fallback", !(fixture::Box{}.fallback() != 9));
  checks.check("mixed-overload", !(fixture::Box{}.mixed() != 10));
  checks.check("const-mixed-overload", !(constant.mixed() != 11));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
