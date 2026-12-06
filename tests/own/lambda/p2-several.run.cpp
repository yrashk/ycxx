// CHECKS: a-result d
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: each lambda-expression has its own unique closure type, even when two are
// written alike; several lambdas live side by side in one function ([expr.prim.lambda.closure]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  auto a = [](int x) { return x + 1; };
  auto b = [](int x) { return x + 1; };
  auto c = a;
  static_assert(!same<decltype(a), decltype(b)>::value);
  static_assert(same<decltype(a), decltype(c)>::value);
  int v = 2;
  auto d = [v] { return v; };
  auto e = [&v] { return v * 2; };
  v = 5;
  checks.fail_if("a-result", (a(1) != 2 || b(2) != 3 || c(3) != 4) ? true : false);
  checks.fail_if("d", (d() != 2 || e() != 10) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
