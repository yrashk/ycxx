// CHECKS: pass-0 pass-238
#include "../coverage-checks.h"
template<class... Ts> struct Sink {
    static int call(Ts&&... xs) {
        int value = 0;
        ((value = value * 10 + xs), ...);
        return value;
    }
};

template<class F, class... Ts> using Inv = Sink<Ts...>;

template<class F, class... Ts>
int pass(F&&, Ts&&... xs) {
    return Inv<F, Ts...>::call(static_cast<decltype(xs)&&>(xs)...);
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    checks.fail_if("pass-0", (pass('x') != 0) ? true : false);
    int first = 2;
    checks.fail_if("pass-238", (pass(17L, first, 3, 8) != 238) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
