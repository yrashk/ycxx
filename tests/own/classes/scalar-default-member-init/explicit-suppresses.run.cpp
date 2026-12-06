// CHECKS: calls settings-earlier
#include "../../coverage-checks.h"
int calls;
int note() { return ++calls; }

struct Settings {
  int earlier;
  int limit = earlier * 2 + note();
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Settings settings{7, 41};
  checks.fail_if("calls", (calls != 0) ? true : false);
  checks.fail_if("settings-earlier", (settings.earlier != 7 || settings.limit != 41) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
