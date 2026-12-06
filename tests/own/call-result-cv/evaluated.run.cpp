// CHECKS: fare-117 fare-223
#include "../coverage-checks.h"
// #679 [expr.type], [dcl.init.ref], [over.ics.rank].
// EXIT: 0
struct Ticket { int number; };

Ticket ordinary_ticket() { return {17}; }
const Ticket reserved_ticket() { return {23}; }

int fare(Ticket&& ticket) { return ticket.number + 100; }
int fare(const Ticket& ticket) { return ticket.number + 200; }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("fare-117", (fare(ordinary_ticket()) != 117) ? true : false);
  checks.fail_if("fare-223", (fare(reserved_ticket()) != 223) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
