// CHECKS: max-9 max-z max-negative-5-l same first max-1 i-value
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: in a template lambda `[]<class T>(T a, T b)` both arguments deduce the
// same T ([expr.prim.lambda.closure], [temp.deduct.call], [temp.deduct.type]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

struct Box { int v; };

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  auto max = []<class T>(T a, T b) { return a < b ? b : a; };
  checks.fail_if("max-9", (max(3, 9) != 9) ? true : false);
  checks.fail_if("max-z", (max('z', 'a') != 'z') ? true : false);
  checks.fail_if("max-negative-5-l", (max(-5L, -7L) != -5L) ? true : false);
  checks.fail_if("same", (!same<decltype(max('a', 'b')), char>::value) ? true : false);
  auto first = []<class T>(T a, T) { return a; };
  checks.fail_if("first", (first(Box{4}, Box{5}).v != 4) ? true : false);
  int i = 1, j = 2;
  checks.fail_if("max-1", (*max(&i, &i) != 1) ? true : false);
  auto swap = []<class T>(T& a, T& b) { T t = a; a = b; b = t; };
  swap(i, j);
  checks.fail_if("i-value", (i != 2 || j != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
