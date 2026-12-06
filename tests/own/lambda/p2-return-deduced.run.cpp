// CHECKS: sign c-value l-value y-value
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: without a trailing-return-type the return type is deduced from the return
// statements as for `auto`; several returns of one type ([expr.prim.lambda.closure],
// [dcl.spec.auto.general], [dcl.type.auto.deduct]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  auto sign = [](int v) {
    if (v < 0) return -1;
    if (v == 0) return 0;
    return 1;
  };
  checks.fail_if("sign", (sign(-4) != -1 || sign(0) != 0 || sign(8) != 1) ? true : false);
  auto first = [](char a, char b, bool f) {
    if (f) return a;
    return b;
  };
  auto c = first('x', 'y', false);
  static_assert(same<decltype(c), char>::value);
  checks.fail_if("c-value", (c != 'y') ? true : false);
  auto big = [](long a) { return a + 1; };
  auto l = big(4);
  static_assert(same<decltype(l), long>::value);
  checks.fail_if("l-value", (l != 5) ? true : false);
  int x = 6;
  auto copy = [](int& r) { return r; };
  auto y = copy(x);
  static_assert(same<decltype(y), int>::value);
  const int final_status = y == 6 ? 0 : 4;
  checks.check("y-value", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
