// CHECKS: trace-123 trace-143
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

  Settings() : earlier(mark(1, 7)) {}
  Settings(int replacement)
      : summary(mark(3, earlier + limit)), limit(mark(4, replacement)), earlier(mark(1, 7)) {}
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Settings omitted;
  checks.fail_if("trace-123", (trace != 123 || omitted.limit != 14 || omitted.summary != 21) ? true : false);
  trace = 0;
  Settings overridden(41);
  checks.fail_if("trace-143", (trace != 143 || overridden.limit != 41 || overridden.summary != 48) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
