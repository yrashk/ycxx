// CHECKS: a-level b-level c-limit d-level d-retries
#include "../coverage-checks.h"
// δ s1 (#86): default member initializers, used when an aggregate initializer omits the member
// and for default-initialized objects; one may use an earlier member ([class.mem.general],
// [dcl.init.aggr], [class.base.init]).
// EXIT: 0
struct Settings {
  int level = 5;
  int retries;
  int limit = level * 2;
  bool on = true;
};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  Settings a = {1, 2};
  checks.fail_if("a-level", (a.level != 1 || a.retries != 2 || a.limit != 2 || !a.on) ? true : false);
  Settings b{};
  checks.fail_if("b-level", (b.level != 5 || b.retries != 0 || b.limit != 10 || !b.on) ? true : false);
  Settings c = {7, 1, 3, false};
  checks.fail_if("c-limit", (c.limit != 3 || c.on) ? true : false);
  Settings d;  // default-initialized: the default member initializers still apply
  checks.fail_if("d-level", (d.level != 5 || d.limit != 10 || !d.on) ? true : false);
  d.retries = 4;
  checks.fail_if("d-retries", (d.retries != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
