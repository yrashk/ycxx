// CHECKS: i-value l-value c-value addr-i same-k addr-k same-l first
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: an `auto&` parameter of a generic lambda is a reference to an invented
// template parameter; it binds to the argument lvalue (modifications are seen by the caller) and deduces
// a const-qualified type for a const lvalue ([expr.prim.lambda.closure], [dcl.fct],
// [temp.deduct.call]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  auto bump = [](auto& x) { x += 1; };
  int i = 1;
  long l = 10;
  char c = 'a';
  bump(i);
  bump(l);
  bump(c);
  checks.fail_if("i-value", (i != 2) ? true : false);
  checks.fail_if("l-value", (l != 11) ? true : false);
  checks.fail_if("c-value", (c != 'b') ? true : false);
  auto addr = [](auto& x) { return &x; };
  checks.fail_if("addr-i", (addr(i) != &i) ? true : false);
  const int k = 5;
  checks.fail_if("same-k", (!same<decltype(addr(k)), const int*>::value) ? true : false);
  checks.fail_if("addr-k", (addr(k) != &k) ? true : false);
  checks.fail_if("same-l", (!same<decltype(addr(l)), long*>::value) ? true : false);
  int a[3] = {1, 2, 3};
  auto first = [](auto& arr) { return arr[0] + sizeof(arr) / sizeof(arr[0]); };
  checks.fail_if("first", (first(a) != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
