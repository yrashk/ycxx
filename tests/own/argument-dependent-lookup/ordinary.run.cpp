// CHECKS: discover rank-21 rank-22 ignore-directive call-before-new-overload declared-before
// CHECKS: ordinary-directive via-declaration accept
#include "../coverage-checks.h"
// [basic.lookup.argdep], [over.call.func] (#165)
// EXIT: 0
namespace keys {
struct Key {};

int discover(Key) { return 11; }
int rank(Key, int) { return 21; }
int ignore_directive(Key, long) { return 31; }
int declared_before(Key, long) { return 41; }
int ordinary_directive(Key, long) { return 52; }
}

namespace other {
int ignore_directive(keys::Key, int) { return 39; }
int ordinary_directive(keys::Key, int) { return 51; }
int via_declaration(keys::Key) { return 61; }
}

namespace keys {
using namespace other;
using other::via_declaration;
}

int rank(keys::Key, long) { return 22; }

int call_before_new_overload(keys::Key key) {
    return declared_before(key, 0);
}

namespace keys {
int declared_before(Key, int) { return 49; }
}

namespace values {
struct Value {};

int accept(keys::Key, Value) { return 71; }
}

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
    keys::Key key{};
    checks.fail_if("discover", (discover(key) != 11) ? true : false);
    checks.fail_if("rank-21", (rank(key, 0) != 21) ? true : false);
    checks.fail_if("rank-22", (rank(key, 0L) != 22) ? true : false);
    checks.fail_if("ignore-directive", (ignore_directive(key, 0) != 31) ? true : false);
    checks.fail_if("call-before-new-overload", (call_before_new_overload(key) != 41) ? true : false);
    checks.fail_if("declared-before", (declared_before(key, 0) != 49) ? true : false);
    {
        using namespace other;
        checks.fail_if("ordinary-directive", (ordinary_directive(key, 0) != 51) ? true : false);
    }
    checks.fail_if("via-declaration", (via_declaration(key) != 61) ? true : false);
    checks.fail_if("accept", (accept(key, values::Value{}) != 71) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
