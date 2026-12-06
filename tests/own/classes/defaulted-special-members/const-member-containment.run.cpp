// CHECKS: containing-size peer-last
#include "../../coverage-checks.h"
// #157 [class.prop]: ycxx and Clang agree on the layout of classes that contain or derive from a class
// with a const class member, and on one whose member's class has a const-callable assignment.
// PEER: const-member-layout-peer.cpp
// EXIT: 0
#include "const-member-layout.hpp"

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  for (int i = 0; i < containing; ++i)
    checks.fail_if("containing-size", (containing_size(i) != peer_containing_size(i)) ? true : false);
  After<Contains> a{{{{1, 2}, 3}, 4}, 5};
  const int final_status = peer_last(&a) == 5 ? 0 : 20;
  checks.check("peer-last", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
