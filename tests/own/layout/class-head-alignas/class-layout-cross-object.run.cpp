// CHECKS: int-global int-automatic
#include "../../coverage-checks.h"
// [basic.align], [expr.sizeof]
// PEER: layout-provider.cpp
struct alignas(16) Cell { char tag; };

struct Envelope {
  char lead;
  Cell cells[2];
  char tail;
};

extern "C" int inspect(const Envelope* value);
Envelope global;

void fill(Envelope& value) {
  value.lead = 3;
  value.cells[0].tag = 5;
  value.cells[1].tag = 7;
  value.tail = 9;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Envelope automatic;
  fill(global);
  fill(automatic);
  if (int error = inspect(&global)) {
    checks.check("int-global", false);
    return error;
  }
  checks.check("int-global", true);
  if (int error = inspect(&automatic)) {
    checks.check("int-automatic", false);
    return 10 + error;
  }
  checks.check("int-automatic", true);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
