// CHECKS: next-row start-row check-explicit-destruction
#include "../../coverage-checks.h"
// #157 [class.dtor], [class.temporary]: the result and parameter have a trivial destructor.
// PEER: cross-object-peer.cpp
// EXIT: 0
#include "cross-object.hpp"

int receiver_calls;

Position* evaluate_receiver(Position* position) {
  ++receiver_calls;
  return position;
}

void destroy_position(Position* position) {
  evaluate_receiver(position)->~Position();
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Position start{30, 11};
  Position next = advance(start, 4);
  checks.fail_if("next-row", (next.row != 15 || next.column != 26) ? true : false);
  checks.fail_if("start-row", (start.row != 30 || start.column != 11) ? true : false);
  const int final_status = check_explicit_destruction();
  checks.check("check-explicit-destruction", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
