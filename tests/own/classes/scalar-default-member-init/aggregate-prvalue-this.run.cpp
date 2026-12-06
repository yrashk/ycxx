// CHECKS: record by-value-6 outer by-value-9 member-call
#include "../../coverage-checks.h"
int evaluations;
int transform(int value) noexcept { ++evaluations; return value + 1; }

struct Record {
  int first;
  int value = transform(first);
};

struct Outer { Record record; };
int by_value(Record record) { return record.value; }

struct MemberCall {
  int first;
  int transformed() const noexcept { return first + 2; }
  int value = transformed();
};

static_assert(noexcept(MemberCall{40}));

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("record", (Record{41}.value != 42 || evaluations != 1) ? true : false);
  checks.fail_if("by-value-6", (by_value({5}) != 6 || evaluations != 2) ? true : false);
  checks.fail_if("outer", (Outer{{7}}.record.value != 8 || evaluations != 3) ? true : false);
  checks.fail_if("by-value-9", (by_value({0, 9}) != 9 || evaluations != 3) ? true : false);
  const int final_status = MemberCall{40}.value != 42;
  checks.check("member-call", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
