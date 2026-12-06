// CHECKS: settings-earlier settings-limit
#include "../../coverage-checks.h"
struct Settings {
  int earlier = 9;
  int limit = earlier * 2;
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Settings settings;
  checks.fail_if("settings-earlier", (settings.earlier != 9) ? true : false);
  checks.fail_if("settings-limit", (settings.limit != 18) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
