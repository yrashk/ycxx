// CHECKS: call-11 call-21
#include "../coverage-checks.h"
// [temp.dep], [over.ics.list] (#231)
// EXIT: 0
int choose(int value) { return 10 + value; }
int choose(long value) { return 20 + static_cast<int>(value); }

template<class T>
int call(T value) {
    return choose({value});
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    checks.fail_if("call-11", (call(1) != 11) ? true : false);
    checks.fail_if("call-21", (call(1L) != 21) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
