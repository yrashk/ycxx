// CHECKS: initial reading-value reading-offset
#include "../coverage-checks.h"
// [meta.reflection.define.aggregate]. Complete a class with ordered public members.
// FLAGS: -freflection
// XFAIL: clang Clang 23 does not implement C++26 reflection.
// XFAIL: ycxx does not implement reflection aggregate definition (#324).
#include <meta>

struct Reading;
consteval {
  std::meta::define_aggregate(^^Reading, {
      std::meta::data_member_spec(^^int, {.name = "value"}),
      std::meta::data_member_spec(^^int, {.name = "offset"}),
  });
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Reading reading{17, 4};
  const int initial = reading.value * 10 + reading.offset;
  ++reading.offset;
  checks.fail_if("initial", bool(initial != 174));
  checks.fail_if("reading-value", bool(reading.value != 17));
  checks.fail_if("reading-offset", bool(reading.offset != 5));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
