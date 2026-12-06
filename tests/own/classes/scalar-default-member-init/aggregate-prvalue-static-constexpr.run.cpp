// CHECKS: owner-copied-value owner-braced-value owner-inferred-value
#include "../../coverage-checks.h"
// [class.static.data], [dcl.constexpr]: these initializers require constant evaluation.
constexpr int compute() { return 9; }
struct Record { int value = compute(); };

struct Owner {
  static constexpr Record copied = Record{};
  static constexpr Record braced{};
  static constexpr auto inferred = Record{};
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("owner-copied-value", bool(Owner::copied.value != 9));
  checks.fail_if("owner-braced-value", bool(Owner::braced.value != 9));
  checks.fail_if("owner-inferred-value", bool(Owner::inferred.value != 9));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
