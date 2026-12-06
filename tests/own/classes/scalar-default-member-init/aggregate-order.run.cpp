// CHECKS: trace settings-earlier
#include "../../coverage-checks.h"
int trace;
int mark(int event, int value) {
  trace = trace * 10 + event;
  return value;
}

struct Settings {
  int earlier;
  int limit = mark(2, earlier * 2);
  int summary = mark(3, earlier + limit);
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Settings settings{mark(1, 7)};
  checks.fail_if("trace", (trace != 123) ? true : false);
  checks.fail_if("settings-earlier", (settings.earlier != 7 || settings.limit != 14 || settings.summary != 21) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
