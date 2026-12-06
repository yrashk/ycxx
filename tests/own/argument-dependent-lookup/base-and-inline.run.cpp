// CHECKS: via-base from-outer from-inline
#include "../coverage-checks.h"
// [basic.lookup.argdep] (#165)
// EXIT: 0
namespace root {
struct Base {};

int via_base(const Base&) { return 81; }
}

namespace derived {
struct Type : root::Base {};
}

namespace api {
struct Outer {};

inline namespace v1 {
struct Inner {};

int from_outer(Outer) { return 82; }
}

int from_inline(v1::Inner) { return 83; }
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    checks.fail_if("via-base", (via_base(derived::Type{}) != 81) ? true : false);
    checks.fail_if("from-outer", (from_outer(api::Outer{}) != 82) ? true : false);
    checks.fail_if("from-inline", (from_inline(api::v1::Inner{}) != 83) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
