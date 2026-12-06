// CHECKS: early later
#include "../coverage-checks.h"
// [basic.lookup.argdep] (#165)
// EXIT: 0
namespace keys {
struct Key {};

int inspect(Key, int first, int second = 8);
}

int early(keys::Key key) {
    return inspect(key, 2);
}

namespace keys {
int inspect(Key, int first = 7, int second);
}

int later(keys::Key key) {
    return inspect(key);
}

namespace keys {
int inspect(Key, int first, int second) { return 10 * first + second; }
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    checks.fail_if("early", (early(keys::Key{}) != 28) ? true : false);
    checks.fail_if("later", (later(keys::Key{}) != 78) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
