// CHECKS: same-i same-c same-l same-b same-i-2 id-7 id-a id-40000-l id-b id-7-2 same-c-2 same-l-2
// CHECKS: twice
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a generic lambda's function call operator is a template with one invented
// type parameter per `auto` parameter; each call with a different argument type uses its own
// specialization, whose deduced return type follows the argument ([expr.prim.lambda.closure],
// [dcl.fct], [temp.deduct.call], [dcl.spec.auto.general]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<13>;

static int exercise(Coverage& checks) {
  auto id = [](auto x) { return x; };
  int i = 7;
  char c = 'a';
  long l = 40000L;
  bool b = true;
  checks.fail_if("same-i", (!same<decltype(id(i)), int>::value) ? true : false);
  checks.fail_if("same-c", (!same<decltype(id(c)), char>::value) ? true : false);
  checks.fail_if("same-l", (!same<decltype(id(l)), long>::value) ? true : false);
  checks.fail_if("same-b", (!same<decltype(id(b)), bool>::value) ? true : false);
  checks.fail_if("same-i-2", (!same<decltype(id(&i)), int*>::value) ? true : false);
  checks.fail_if("id-7", (id(i) != 7) ? true : false);
  checks.fail_if("id-a", (id(c) != 'a') ? true : false);
  checks.fail_if("id-40000-l", (id(l) != 40000L) ? true : false);
  checks.fail_if("id-b", (!id(b)) ? true : false);
  checks.fail_if("id-7-2", (*id(&i) != 7) ? true : false);
  auto twice = [](auto x) { return x + x; };
  checks.fail_if("same-c-2", (!same<decltype(twice(c)), int>::value) ? true : false);
  checks.fail_if("same-l-2", (!same<decltype(twice(l)), long>::value) ? true : false);
  checks.fail_if("twice", (twice(3) != 6 || twice(l) != 80000L) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
