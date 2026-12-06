// CHECKS: dispatch-9 dispatch-5
#include "../../coverage-checks.h"
using Signature = int (*)(int) noexcept;

int add_two(int value) noexcept {
    return value + 2;
}

int subtract_two(int value) noexcept {
    return value - 2;
}

template<class FunctionPointer, FunctionPointer Implementation>
int dispatch(int value) {
    return Implementation(value);
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    checks.fail_if("dispatch-9", (dispatch<Signature, add_two>(7) != 9) ? true : false);
    checks.fail_if("dispatch-5", (dispatch<Signature, &subtract_two>(7) != 5) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
