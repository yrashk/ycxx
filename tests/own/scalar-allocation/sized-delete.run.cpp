// CHECKS: allocated-value delete-operand-evaluation sized-and-null-deallocation
#include "../coverage-checks.h"
// [expr.delete]: sized global deallocation receives the original address and object size.
// PEER: sized-delete-allocation.cpp
// PEER: sized-delete-provider.cpp
int* allocate_answer();
int allocation_provider_status();
static int evaluations;
static int* observed(int* p) {
  ++evaluations;
  return p;
}
using Coverage = ycxx_test::Checks<3>;

int exercise(Coverage& checks) {
  int* p = allocate_answer();
  if (checks.fail_if("allocated-value", *p != 42))
    return 5;
  delete observed(p);
  int* empty = nullptr;
  delete observed(empty);
  if (checks.fail_if("delete-operand-evaluation", evaluations != 2))
    return 6;
  const int final_status = allocation_provider_status();
  checks.check("sized-and-null-deallocation", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
