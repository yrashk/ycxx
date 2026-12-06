// CHECKS: arithmetic-dispatch arithmetic-dispatch-nonnull dispatch-c
#include "../../coverage-checks.h"
namespace arithmetic {
int twice(int value) {
    return value * 2;
}

template<int (*Implementation)(int)>
int dispatch(int value) {
    if (Implementation == nullptr)
        return -1;
    return Implementation(value);
}
}

extern "C" int target(int value) {
    return value + 5;
}

using Signature = decltype(&target);

template<Signature Implementation>
int dispatch_c(int value) {
    return Implementation(value);
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    checks.fail_if("arithmetic-dispatch", (arithmetic::dispatch<arithmetic::twice>(3) != 6) ? true : false);
    checks.fail_if("arithmetic-dispatch-nonnull", (arithmetic::dispatch<nullptr>(3) != -1) ? true : false);
    checks.fail_if("dispatch-c", (dispatch_c<&target>(3) != 8) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
