// CHECKS: returned-object-equality returned-object-inequality nonnull-comparison
// CHECKS: converted-call-result
#include "../coverage-checks.h"
using N = decltype(nullptr);

namespace {
int left_calls;
int right_calls;

N left_null() {
  ++left_calls;
  return nullptr;
}

N right_null() {
  ++right_calls;
  return N{};
}
}

using Coverage = ycxx_test::Checks<4>;

int exercise(Coverage& checks) {
  const bool equal = left_null() == right_null();
  checks.check("returned-object-equality", !(!equal || left_calls != 1 || right_calls != 1));

  const bool unequal = right_null() != left_null();
  checks.check("returned-object-inequality", !(unequal || left_calls != 2 || right_calls != 2));

  int object = 0;
  int* pointer = &object;
  const bool pointer_equal = pointer == left_null();
  checks.check("nonnull-comparison", !(pointer_equal || left_calls != 3 || right_calls != 2));

  int* initialized = right_null();
  checks.check("converted-call-result", !(initialized != nullptr || left_calls != 3 || right_calls != 3));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
