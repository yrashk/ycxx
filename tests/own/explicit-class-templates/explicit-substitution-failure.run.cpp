// CHECKS: s-int-tag s-int-copy-tag s-off-tag s-on-tag w-int-tag w-off-tag w-on-tag
#include "../coverage-checks.h"
// #715: the explicit-specifier is substituted during deduction; explicit(U::value) with U = int fails deduction and removes the candidate ([temp.deduct.general], [over.match.funcs.general])
// EXIT: 0
struct Off { static constexpr bool value = false; };
struct On { static constexpr bool value = true; };

struct S {
    int tag;
    template <class U> explicit(U::value) S(U) : tag(1) {}
    S(double) : tag(2) {}
};

template <class T> struct W {
    int tag;
    template <class U> explicit(U::value) W(U) : tag(1) {}
    W(double) : tag(2) {}
};

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
    S s_int(1);
    checks.fail_if("s-int-tag", (s_int.tag != 2) ? true : false);
    S s_int_copy = 1;
    checks.fail_if("s-int-copy-tag", (s_int_copy.tag != 2) ? true : false);
    S s_off = Off{};
    checks.fail_if("s-off-tag", (s_off.tag != 1) ? true : false);
    S s_on{On{}};
    checks.fail_if("s-on-tag", (s_on.tag != 1) ? true : false);
    W<int> w_int{1};
    checks.fail_if("w-int-tag", (w_int.tag != 2) ? true : false);
    W<int> w_off = Off{};
    checks.fail_if("w-off-tag", (w_off.tag != 1) ? true : false);
    W<int> w_on(On{});
    checks.fail_if("w-on-tag", (w_on.tag != 1) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
