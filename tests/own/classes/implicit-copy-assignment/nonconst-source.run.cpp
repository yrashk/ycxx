// CHECKS: assigned destination-member-value source-member-value
#include "../../coverage-checks.h"
#include "nonconst-member.hpp"

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    Whole source{{37}};
    Whole destination{{7}};
    Whole& assigned = (destination = source);
    checks.check("assigned", bool(&assigned == &destination));
    checks.check("destination-member-value", bool(destination.member.value == 38));
    checks.check("source-member-value", bool(source.member.value == 39));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
