// CHECKS: scale-result settings-limit
#include "../../coverage-checks.h"
int scale(int number) { return number + 50; }

struct Settings {
  int earlier;
  int limit = scale(earlier);
  static int scale(int number) { return number * 2; }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Settings settings{7};
  checks.fail_if("scale-result", (::scale(7) != 57) ? true : false);
  checks.fail_if("settings-limit", (settings.limit != 14) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
