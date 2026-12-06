// CHECKS: first-value-42 second-value first-value
#include "../coverage-checks.h"
// [dcl.stc], [class.static.data]. An out-of-class definition repeats
// thread_local. Access through an object names that same thread's member.
struct Counter {
  static thread_local int value;
};

thread_local int Counter::value = 41;

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Counter first;
  Counter second;
  checks.fail_if("first-value-42", bool(++first.value != 42));
  checks.fail_if("second-value", bool(second.value != 42));
  checks.fail_if("first-value", bool(&first.value != &Counter::value));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
