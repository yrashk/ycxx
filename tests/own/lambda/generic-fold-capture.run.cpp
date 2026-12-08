// CHECKS: all-equal weighted
#include "../coverage-checks.h"
// [expr.prim.lambda.capture], [temp.variadic]: a generic lambda's fold over its own template
// parameter pack names the enclosing function's parameters, which a capture-default captures.
// The pack is bound only when the lambda is called, after the enclosing function's
// instantiation reads the fold, as std::tuple's `==` compares its elements.
// EXIT: 0
template <int... I> struct seq { int pad; };

template <class T>
bool all_equal(const T& t, const T& u) {
  return [&]<int... I>(seq<I...>) { return ((t[I] == u[I]) && ...); }(seq<0, 1, 2>{});
}
template <class T>
int weighted(const T& t, int w) {
  return [&]<int... I>(seq<I...>) { return (0 + ... + (t[I] * w)); }(seq<0, 1, 2>{});
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int a[3] = {1, 2, 3}, b[3] = {1, 2, 3}, c[3] = {1, 2, 4};
  checks.fail_if("all-equal", (!all_equal(a, b) || all_equal(a, c)) ? true : false);
  const int final_status = weighted(a, 2) == 12 ? 0 : 2;
  checks.check("weighted", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
