// CHECKS: unary-plus-conversion function-pointer-parameter immediate-pointer-call
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: unary `+` on a captureless closure object applies the conversion to pointer
// to function ([expr.prim.lambda.closure], [expr.unary.op], [over.built]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  auto p = +[](int a) { return a + 1; };
  static_assert(same<decltype(p), int (*)(int)>::value);
  checks.fail_if("unary-plus-conversion", (p(41) != 42) ? true : false);
  auto l = [](char c) -> long { return c; };
  auto q = +l;
  static_assert(same<decltype(q), long (*)(char)>::value);
  checks.fail_if("function-pointer-parameter", (q('a') != 97) ? true : false);
  checks.fail_if("immediate-pointer-call", ((+[] { return 3; })() != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
