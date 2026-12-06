// CHECKS: record-integer record-boolean
#include "../coverage-checks.h"
// [stmt.expand]/6. The expanded references modify the original members.
// XFAIL: ycxx expansion statements are unsupported (#325).
struct Record { int integer; bool boolean; };
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Record record{41, false};
  template for (auto& member : record) {
    if constexpr (__is_same(decltype(member), int&)) ++member;
    else member = true;
  }
  checks.fail_if("record-integer", bool(record.integer != 42));
  checks.fail_if("record-boolean", bool(!record.boolean));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
