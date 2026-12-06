// CHECKS: choose-11 choose-21
#include "../coverage-checks.h"
// [over.ics.list], [over.ics.rank], [dcl.init.list] (#231)
// EXIT: 0
namespace keys {
struct Key;

int choose(int value, const Key*) { return 10 + value; }
}

int choose(long value, const keys::Key*) { return 20 + static_cast<int>(value); }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    const keys::Key* key = nullptr;
    checks.fail_if("choose-11", (choose({1}, key) != 11) ? true : false);
    checks.fail_if("choose-21", (choose({1L}, key) != 21) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
