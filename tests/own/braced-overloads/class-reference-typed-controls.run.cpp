// CHECKS: read-negative-22 read-0 read-negative-22-2 named-second
#include "../coverage-checks.h"
// #503: named objects and explicitly typed temporaries bind to the
// ordinary class const reference parameter. A single braced lvalue of the
// same type can bind to a mutable reference ([dcl.init.list], [dcl.init.ref]).
// EXIT: 0
struct Record {
  int first;
  int second;
};

int read(const Record& record) { return 10 * record.first + record.second; }
void edit(Record& record) { record.second += 3; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Record named{-3, 8};
  checks.fail_if("read-negative-22", (read(named) != -22) ? true : false);
  checks.fail_if("read-0", (read(Record{}) != 0) ? true : false);
  checks.fail_if("read-negative-22-2", (read(Record{-3, 8}) != -22) ? true : false);
  edit({named});
  const int final_status = named.second != 11;
  checks.check("named-second", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
