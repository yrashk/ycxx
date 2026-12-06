// CHECKS: addr-i same-i addr-p same-p value-42 value-z same-z value-5 sum
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a `const auto&` parameter of a generic lambda binds to lvalues without a
// copy and to rvalues of any type; the invented template parameter is deduced without the const
// ([expr.prim.lambda.closure], [dcl.fct], [temp.deduct.call], [dcl.init.ref]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

struct Pair { int a; int b; };

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  auto addr = [](const auto& x) { return &x; };
  int i = 3;
  checks.fail_if("addr-i", (addr(i) != &i) ? true : false);
  checks.fail_if("same-i", (!same<decltype(addr(i)), const int*>::value) ? true : false);
  Pair p{1, 2};
  checks.fail_if("addr-p", (addr(p) != &p) ? true : false);
  checks.fail_if("same-p", (!same<decltype(addr(p)), const Pair*>::value) ? true : false);
  auto value = [](const auto& x) { return x; };
  checks.fail_if("value-42", (value(42) != 42) ? true : false);
  checks.fail_if("value-z", (value('z') != 'z') ? true : false);
  checks.fail_if("same-z", (!same<decltype(value('z')), char>::value) ? true : false);
  checks.fail_if("value-5", (value(Pair{4, 5}).b != 5) ? true : false);
  auto sum = [](const auto& q) { return q.a + q.b; };
  checks.fail_if("sum", (sum(p) != 3 || sum(Pair{10, 20}) != 30) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
