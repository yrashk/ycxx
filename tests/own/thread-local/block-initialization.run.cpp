// CHECKS: first-thread-local-initialization thread-local-retention single-initialization
#include "../coverage-checks.h"
// [dcl.stc], [stmt.dcl]. Block TLS implies static when no other specifier
// is named. Constant and dynamic initialization both persist across calls.
int calls;

int next() { return ++calls; }

int increment() {
  thread_local int implicit = 40;
  static thread_local int explicit_static = next();
  return ++implicit + explicit_static++;
}

using Coverage = ycxx_test::Checks<3>;

int exercise(Coverage& checks) {
  if (checks.fail_if("first-thread-local-initialization", calls != 0 || increment() != 42))
    return 1;
  if (checks.fail_if("thread-local-retention", calls != 1 || increment() != 44))
    return 2;
  const int final_status = calls != 1;
  checks.check("single-initialization", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
