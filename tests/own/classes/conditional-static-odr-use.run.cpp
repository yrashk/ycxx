// CHECKS: select-null select select-reference
#include "../coverage-checks.h"
// The conditional's value operand does not require a definition of Constant::value.
// The reference passed to observe uses the defined object.
struct Constant {
  static const int value = 17;
};

struct Referenced {
  static const int value = 29;
};

const int Referenced::value;
const int alternative = 31;

const int* observed;
int evaluations;

const int& observe(const int& value) {
  observed = &value;
  return value;
}

int select(bool read_constant) {
  return read_constant ? (++evaluations, Constant::value) : observe(Referenced::value);
}

const int& select_reference(bool read_member) {
  return read_member ? Referenced::value : alternative;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("select-null", (select(true) != 17 || observed != nullptr || evaluations != 1) ? true : false);
  checks.fail_if("select", (select(false) != 29 || observed != &Referenced::value || evaluations != 1) ? true : false);
  checks.fail_if("select-reference", (&select_reference(true) != &Referenced::value || &select_reference(false) != &alternative) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
