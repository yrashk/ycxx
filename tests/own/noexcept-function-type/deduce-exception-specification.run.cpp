// CHECKS: call-203 call-105 call-205
#include "../coverage-checks.h"
template<bool Nonthrowing>
int call(int (*callback)() noexcept(Nonthrowing)) {
  return callback() + (Nonthrowing ? 100 : 200);
}

int throwing() { return 3; }
int nonthrowing() noexcept { return 5; }

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("call-203", (call(throwing) != 203) ? true : false);
  checks.fail_if("call-105", (call(nonthrowing) != 105) ? true : false);
  checks.fail_if("call-205", (call<false>(nonthrowing) != 205) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
