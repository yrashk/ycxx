// CHECKS: record-42 record-42-2 inferred-value named-value folded-value prvalue-return
// CHECKS: braced-return by-value-42 by-value-9 constant-context-value
#include "../../coverage-checks.h"
// [class.mem.general], [dcl.init.aggr]: defaults see the complete class in every destination.
constexpr int seed = 5;

struct Record {
  int value = seed;
  static constexpr int seed = 42;
};

constexpr Record folded{};

constexpr int constant_call() { return 13; }
struct FoldedCall { int value = constant_call(); };
constexpr FoldedCall constant_context{};

Record prvalue_return() { return Record{}; }
Record braced_return() { return {}; }
int by_value(Record record) { return record.value; }

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  auto inferred = Record{};
  Record named{};
  checks.fail_if("record-42", bool(Record{}.value != 42));
  checks.fail_if("record-42-2", bool(Record().value != 42));
  checks.fail_if("inferred-value", bool(inferred.value != 42));
  checks.fail_if("named-value", bool(named.value != 42));
  checks.fail_if("folded-value", bool(folded.value != 42));
  checks.fail_if("prvalue-return", bool(prvalue_return().value != 42));
  checks.fail_if("braced-return", bool(braced_return().value != 42));
  checks.fail_if("by-value-42", bool(by_value({}) != 42));
  checks.fail_if("by-value-9", bool(by_value({9}) != 9));
  checks.fail_if("constant-context-value", bool(constant_context.value != 13));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
