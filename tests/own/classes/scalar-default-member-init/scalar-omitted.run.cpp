// CHECKS: limit-for-14 limit-for-negative-8 settings-earlier
#include "../../coverage-checks.h"
struct Settings {
  int earlier = 11;
  int limit = earlier * 2;
};

int limit_for(int seed) {
  Settings settings{seed};
  return settings.limit;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("limit-for-14", (limit_for(7) != 14) ? true : false);
  checks.fail_if("limit-for-negative-8", (limit_for(-4) != -8) ? true : false);
  Settings settings{};
  checks.fail_if("settings-earlier", (settings.earlier != 11 || settings.limit != 22) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
