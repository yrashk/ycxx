// CHECKS: w-value mixed x-value n-value
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a trailing-return-type gives the lambda's return type, converting the
// operands of the return statements ([expr.prim.lambda.general], [expr.prim.lambda.closure],
// [dcl.fct], [stmt.return]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  auto widen = [](int a) -> long { return a; };
  auto w = widen(7);
  static_assert(same<decltype(w), long>::value);
  checks.fail_if("w-value", (w != 7) ? true : false);
  auto mixed = [](bool b) -> long {
    if (b) return 1;
    return 'a';
  };
  checks.fail_if("mixed", (mixed(true) != 1 || mixed(false) != 97) ? true : false);
  int x = 3;
  auto ref = [](int& r) -> int& { return r; };
  ref(x) = 30;
  checks.fail_if("x-value", (x != 30) ? true : false);
  auto narrow = [](int v) -> char { return v; };
  auto n = narrow(65);
  static_assert(same<decltype(n), char>::value);
  checks.fail_if("n-value", (n != 'A') ? true : false);
  auto empty = []() -> void {};
  empty();
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
